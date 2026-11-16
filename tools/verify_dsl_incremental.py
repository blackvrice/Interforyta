"""Verify repeated incremental DSL builds in an out-only source snapshot; never edit the user's sources."""
import argparse
import csv
import hashlib
import json
from pathlib import Path
import re
import statistics
import sys
import uuid

import authoring_prototypes as contract
import run_experiment as runner

ROOT = Path(__file__).resolve().parents[1]
PROTOCOL = ROOT / 'fixtures/dsl-incremental.json'


def load_protocol():
    data = json.loads(PROTOCOL.read_text(encoding='utf-8'))
    expected = dict(schema_version=1, case_id='p2-dsl-incremental-v1', rounds=3, modes=['ast', 'aot'],
                    cases=['no-op', 'comment', 'comment-no-op', 'text', 'syntax-error', 'recovery'],
                    order='reverse-modes-each-round', mutated_source='prototypes/declarative-dsl/settings.gui',
                    expected_successful_recordings=32, expected_build_processes=38, ranking_allowed=False)
    contract.require(contract.same_typed(data, expected), 'Incremental protocol differs')
    return data


def manifest_digest(data):
    return hashlib.sha256(json.dumps(data, sort_keys=True, separators=(',', ':')).encode('utf-8')).hexdigest()


def file_state(path):
    return dict(sha256=runner.sha256(path), mtime_ns=path.stat().st_mtime_ns, bytes=path.stat().st_size) if path.is_file() else None


def artifact_state(build, mode):
    target = 'gui_authoring_declarative_dsl' if mode == 'ast' else 'gui_authoring_dsl_aot'
    directory = build / 'prototypes/declarative-dsl'
    return {name: file_state(path) for name, path in dict(
        object=directory / f'{target}.dir/Release/main.obj', executable=directory / f'Release/{target}.exe',
        generator=directory / 'Release/gui_dsl_codegen.exe',
        generator_object=directory / 'gui_dsl_codegen.dir/Release/codegen.obj',
        embedded_source=directory / 'generated/authoring_source.hpp',
        generated_header=directory / 'generated/generated_renderers.hpp',
        generation_stamp=directory / 'generated/renderers.stamp').items()}


def touched(before, after, name):
    return before[name] != after[name]


def verify(output, workspace):
    spec = load_protocol()
    output.mkdir(parents=True, exist_ok=False)
    workspace.mkdir(parents=True, exist_ok=False)
    snapshot = workspace / 'source'; snapshot.mkdir()
    parent_manifest = runner.source_manifest(ROOT)
    parent_commit = runner.git(ROOT, 'rev-parse', 'HEAD')
    for relative, digest in parent_manifest.items():
        path = snapshot / relative
        contract.require(path.resolve().is_relative_to(snapshot.resolve()), 'Snapshot path escapes workspace')
        path.parent.mkdir(parents=True, exist_ok=True)
        data = (ROOT / relative).read_bytes()
        contract.require(hashlib.sha256(data).hexdigest() == digest, 'Original source changed during snapshot')
        path.write_bytes(data)
    contract.require(runner.source_manifest(snapshot) == parent_manifest, 'Source snapshot differs')
    builds = {mode: workspace / ('build-' + mode) for mode in ('ast', 'aot')}
    target_names = dict(ast='gui_authoring_declarative_dsl', aot='gui_authoring_dsl_aot')
    rows = []

    def execute(command, path, experiment):
        runner.main(['--id', experiment, '--framework', 'graphics-ui', '--workload', 'p2-dsl-incremental-v1',
                     '--configuration', 'Release', '--timeout', '90', '--output', str(path), '--', *command], workspace=snapshot)
        record = json.loads(path.read_text(encoding='utf-8'))
        contract.require(record['source_changed_during_run'] is False and record['executable_changed_during_run'] is False,
                         'Snapshot inputs or command executable changed during process')
        contract.require(record['failure'] is None, 'Incremental command timed out or failed to start')
        return record

    def build_and_check(round_id, case, title, mode):
        build = builds[mode]
        directory = output / f'round-{round_id}' / case / mode; directory.mkdir(parents=True)
        before = artifact_state(build, mode)
        record = execute(['cmake', '--build', str(build), '--config', 'Release', '--target', target_names[mode], '--parallel', '2'],
                         directory / 'build.json', f'p2-incremental-{round_id}-{case}-{mode}')
        after = artifact_state(build, mode)
        bad_build = case == 'syntax-error' and mode == 'aot'
        contract.require(record['status'] == ('failed' if bad_build else 'passed'), 'Unexpected incremental build outcome')
        contract.require((record['exit_code'] != 0) == bad_build, 'Unexpected compiler exit code')
        if bad_build:
            contract.require(re.search(r'settings\.gui:\d+:\d+: E_PARSE:', record['stdout'] + record['stderr']), 'AOT did not report DSL syntax error')
            for key in ('executable', 'object', 'generated_header'):
                contract.require(before[key] == after[key], 'Failed generation changed previous valid native artifacts')
        else:
            binary = build / 'prototypes/declarative-dsl/Release' / (target_names[mode] + '.exe')
            run = execute([str(binary)], directory / 'execution.json', f'p2-incremental-run-{round_id}-{case}-{mode}')
            if case == 'syntax-error':
                contract.require(mode == 'ast' and run['status'] == 'failed' and run['exit_code'] != 0, 'AST syntax fault was not rejected at runtime')
                contract.require(re.search(r'settings\.gui:\d+:\d+: E_PARSE:', run['stderr']), 'AST runtime syntax diagnostic differs')
            else:
                contract.require(run['status'] == 'passed' and run['exit_code'] == 0, 'Incremental executable failed')
                data = json.loads(run['stdout'])
                expected = contract.reference(); expected.update(artifact_kind='candidate-recording', candidate='declarative-dsl')
                for frame in expected['frames']:
                    if frame['workload'] == 'settings':
                        for node in frame['nodes']:
                            if node['id'] == 'settings.title': node['text'] = title
                        for paint in frame['paint']:
                            if paint['node'] == 'settings.title' and paint['op'] == 'text': paint['text'] = title
                contract.require(contract.same_typed(data, expected), 'Stale or incorrect incremental executable recording')
                counters = json.loads(run['stderr'])['dsl_execution']
                contract.require(counters == dict(mode='cpp-aot' if mode == 'aot' else 'ast-interpreter', frontend_calls=0 if mode == 'aot' else 2,
                                                  interpreted_frames=0 if mode == 'aot' else 17, compiled_frames=17 if mode == 'aot' else 0), 'Incremental execution path differs')
                contract.write_json(directory / 'recording.json', data)
        if case in ('no-op', 'comment-no-op'):
            for key in ('object', 'executable', 'generator_object', 'generated_header', 'generation_stamp'):
                contract.require(before[key] == after[key], f'No-op rebuilt {key}')
        if mode == 'aot':
            contract.require(after['embedded_source'] is None, 'AOT unnecessarily generated embedded DSL source')
            if case != 'bootstrap':
                contract.require(before['generator_object'] == after['generator_object'] and before['generator'] == after['generator'], 'DSL-only edit recompiled the frontend tool')
            if case == 'comment':
                contract.require(before['object'] == after['object'] and before['executable'] == after['executable']
                                 and before['generated_header'] == after['generated_header'], 'Trailing comment recompiled native render functions')
            if not bad_build:
                generated = build / 'prototypes/declarative-dsl/generated'
                for name in ('generated_renderers.hpp', 'generated_renderers.hpp.map.json'):
                    (directory / name).write_bytes((generated / name).read_bytes())
                for name in ('settings.gui', 'dashboard.gui'):
                    (directory / name).write_bytes((snapshot / 'prototypes/declarative-dsl' / name).read_bytes())
        if case in ('text', 'recovery'):
            contract.require(touched(before, after, 'object'), 'Text edit/recovery did not rebuild the native host')
        result = dict(round=round_id, case=case, mode=mode, build_status=record['status'], build_wall_ms=record['process_wall_ms'],
                      expected_title=title, source_sha256=runner.sha256(snapshot / 'prototypes/declarative-dsl/settings.gui'),
                      snapshot_manifest_sha256=manifest_digest(record['source_sha256']), before=before, after=after,
                      receipt_sha256=runner.sha256(directory / 'build.json'), failed_aot_binary_executed=False,
                      verified_frames=17 if case != 'syntax-error' else 0)
        contract.write_json(directory / 'evidence.json', result)
        rows.append(result)

    source_path = snapshot / 'prototypes/declarative-dsl/settings.gui'
    baseline = source_path.read_text(encoding='utf-8')
    contract.require(baseline.count('text: "Settings";') == 1, 'Incremental mutation anchor differs')
    for mode, build in builds.items():
        args = ['cmake', '-S', str(snapshot), '-B', str(build), '-G', 'Visual Studio 17 2022', '-A', 'x64', '-DBUILD_TESTING=OFF',
                '-DGUI_BUILD_DECLARATIVE_DSL=ON', f'-DGUI_BUILD_DSL_AOT={"ON" if mode == "aot" else "OFF"}']
        configured = execute(args, output / f'configure-{mode}.json', 'p2-incremental-configure-' + mode)
        contract.require(configured['status'] == 'passed', 'Incremental configure failed')
        build_and_check(0, 'bootstrap', 'Settings', mode)
    for round_id in range(1, 4):
        title = f'Settings incremental {round_id}'
        comment = baseline + f'\n// trailing incremental comment {round_id}\n'
        changed = comment.replace('text: "Settings";', f'text: "{title}";')
        stages = [('no-op', baseline, 'Settings'), ('comment', comment, 'Settings'), ('comment-no-op', comment, 'Settings'),
                  ('text', changed, title), ('syntax-error', changed.replace(f'text: "{title}";', f'text: "{title}" + ;'), title),
                  ('recovery', baseline, 'Settings')]
        for case, contents, expected_title in stages:
            if source_path.read_text(encoding='utf-8') != contents:
                source_path.write_text(contents, encoding='utf-8', newline='\n')
            for mode in (('ast', 'aot') if round_id % 2 else ('aot', 'ast')):
                build_and_check(round_id, case, expected_title, mode)
            print(json.dumps(dict(round=round_id, case=case, status='passed')), flush=True)
    contract.require(runner.source_manifest(ROOT) == parent_manifest, 'User source changed during incremental experiment')
    contract.require(len(rows) == spec['expected_build_processes'] and sum(row['verified_frames'] == 17 for row in rows) == spec['expected_successful_recordings'],
                     'Incremental scenario coverage differs')
    stats = []
    for case in ('no-op', 'comment', 'comment-no-op', 'text', 'syntax-error', 'recovery'):
        for mode in ('ast', 'aot'):
            values = [row['build_wall_ms'] for row in rows if row['case'] == case and row['mode'] == mode]
            stats.append(dict(case=case, mode=mode, n=3, values_ms=values, min_ms=min(values), median_ms=statistics.median(values), max_ms=max(values)))
    with (output / 'builds.csv').open('x', encoding='utf-8', newline='') as stream:
        fields = ['round', 'case', 'mode', 'build_status', 'build_wall_ms', 'expected_title', 'source_sha256', 'snapshot_manifest_sha256', 'verified_frames']
        writer = csv.DictWriter(stream, fieldnames=fields); writer.writeheader(); writer.writerows({key: row[key] for key in fields} for row in rows)
    summary = dict(schema_version=1, artifact_kind='dsl-isolated-incremental-builds', status='passed', parent_source_commit=parent_commit,
                   protocol_sha256=runner.sha256(PROTOCOL), ranking_allowed=False,
                   parent_source_manifest_sha256=manifest_digest(parent_manifest), builds=len(rows), rounds=3,
                   expected_aot_build_failures=3, expected_ast_runtime_failures=3, successful_recordings=32,
                   original_source_unchanged=True, snapshot_source=str(snapshot), jobs=rows, statistics=stats,
                   limitations=['Only fixed title/comment/syntax mutations; timings are build process wall time under uncontrolled PC load.',
                                'Snapshot receipts inherit the parent repository commit; their source manifests hash the actual mutated snapshot.',
                                'Expected native build failures retain old binaries, which are never executed after the failed build.'])
    contract.write_json(output / 'summary.json', summary)
    return summary


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--workspace', type=Path)
    args = parser.parse_args(argv)
    workspace = (args.workspace or ROOT / 'out/dsl-incremental' / uuid.uuid4().hex).resolve()
    output = args.output.resolve()
    existed = output.exists()
    try:
        contract.require(workspace.is_relative_to((ROOT / 'out').resolve()), 'Incremental workspace must stay in GraphicsUI/out')
        verify(output, workspace)
    except (ValueError, KeyError, TypeError, OSError) as error:
        if not existed and output.is_dir() and not (output / 'summary.json').exists():
            contract.write_json(output / 'summary.json', dict(schema_version=1, artifact_kind='dsl-isolated-incremental-builds',
                status='failed', failure=str(error), snapshot_workspace=str(workspace), ranking_allowed=False))
        print(f'DSL incremental verification failed: {error}', file=sys.stderr)
        return 1
    return 0


if __name__ == '__main__': main_result = main(); raise SystemExit(main_result)

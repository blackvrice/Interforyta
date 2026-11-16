"""Check AOT metadata dependencies and failed-generation recovery in an isolated source snapshot."""
import argparse
import datetime
import hashlib
import json
from pathlib import Path
import re
import sys
import uuid

import authoring_prototypes as contract
import dsl_source_map as mapping
import run_experiment as runner
import verify_dsl_aot_binding as binding
from verify_dsl_incremental import file_state, manifest_digest

ROOT = contract.ROOT
PROTOCOL = ROOT / 'fixtures/dsl-aot-regeneration.json'
DOMAIN = 'prototypes/declarative-dsl/empty_schema.hpp'
DSL = 'prototypes/declarative-dsl/empty_schema.gui'
TARGET = 'gui_aot_regeneration_probe'
STAGES = ['bootstrap', 'no-op', 'schema-type', 'schema-no-op', 'schema-add', 'action-type-error', 'action-recovery', 'action-no-op',
          'action-missing-error', 'action-missing-retry', 'action-rename', 'syntax-error', 'restore', 'restore-no-op']
FAILURES = {'action-type-error': ('E_TYPE', 'control/action argument mismatch'),
            'action-missing-error': ('E_NAME', 'unknown action'), 'action-missing-retry': ('E_NAME', 'unknown action'),
            'syntax-error': ('E_PARSE', None)}
NO_OPS = {'no-op', 'schema-no-op', 'action-no-op', 'restore-no-op'}


def load_protocol():
    data = json.loads(PROTOCOL.read_text(encoding='utf-8'))
    expected = dict(schema_version=1, case_id='p2-dsl-aot-regeneration-v1', stages=STAGES, expected_builds=14, expected_failed_builds=4,
                    expected_successful_recordings=10, frames_per_recording=3, mutated_sources=[DOMAIN, DSL],
                    failed_build_binary_executed=False, ranking_allowed=False)
    contract.require(contract.same_typed(data, expected), 'AOT regeneration protocol differs')
    return data


def replace_once(text, before, after):
    contract.require(text.count(before) == 1, 'Regeneration mutation anchor differs: ' + before)
    return text.replace(before, after)


def mutations(domain, source):
    typed = replace_once(domain, '{"tags", {{"id", Type::string}, {"title", Type::string}}}',
                         '{"tags", {{"id", Type::string}, {"title", Type::boolean}}}')
    expanded = replace_once(typed, '{"tags", {{"id", Type::string}, {"title", Type::boolean}}}',
                            '{"tags", {{"id", Type::string}, {"title", Type::boolean}, {"priority", Type::integer}}}')
    null_action = replace_once(expanded, 'actions["increment_entry"] = {Type::string,', 'actions["increment_entry"] = {Type::null_value,')
    null_action = replace_once(null_action, 'return row.at("id") == value;', 'return row.at("id") == pc::Value{std::string("alpha")};')
    typed_source = replace_once(source, 'text: tag.title;', 'text: string(tag.title);')
    null_source = replace_once(typed_source, 'argument: key;', '')
    renamed = replace_once(null_action, 'actions["increment_entry"]', 'actions["retired_increment_entry"]')
    renamed_source = replace_once(null_source, 'on: "increment_entry";', 'on: "retired_increment_entry";')
    broken = replace_once(renamed_source, 'layout: fill();', 'layout: fill()')
    return [dict(name=name, domain=header, source=text, schema=schema, action=action) for name, header, text, schema, action in [
        ('bootstrap', domain, source, 'baseline', 'string'), ('no-op', domain, source, 'baseline', 'string'),
        ('schema-type', typed, typed_source, 'typed', 'string'), ('schema-no-op', typed, typed_source, 'typed', 'string'),
        ('schema-add', expanded, typed_source, 'expanded', 'string'), ('action-type-error', null_action, typed_source, 'expanded', 'null'),
        ('action-recovery', null_action, null_source, 'expanded', 'null'), ('action-no-op', null_action, null_source, 'expanded', 'null'),
        ('action-missing-error', renamed, null_source, 'expanded', 'renamed'), ('action-missing-retry', renamed, null_source, 'expanded', 'renamed'),
        ('action-rename', renamed, renamed_source, 'expanded', 'renamed'), ('syntax-error', renamed, broken, 'expanded', 'renamed'),
        ('restore', domain, source, 'baseline', 'string'), ('restore-no-op', domain, source, 'baseline', 'string')]]


def expected_record(schema='baseline', action='string', policy='shared-environment'):
    spec = load_protocol()
    contract.require(schema in ('baseline', 'typed', 'expanded') and action in ('string', 'null', 'renamed')
                     and policy in ('copy-environment', 'shared-environment'), 'Regeneration expectation differs')
    tokens = json.loads((ROOT / 'fixtures/tokens.json').read_text(encoding='utf-8'))
    values = dict(dark='bool', width='int', height='int')
    for theme in ('dark', 'light'):
        values.update({theme + '.' + key: 'string' for key in tokens[theme]})
    tags = dict(id='string', title='string' if schema == 'baseline' else 'bool')
    if schema == 'expanded': tags['priority'] = 'int'
    metadata = dict(version=1, file='empty_schema.gui', workload='empty_schema', values=values,
                    collections=dict(entries=dict(id='string', title='string', value='int'), tags=tags),
                    actions={('retired_increment_entry' if action == 'renamed' else 'increment_entry'): 'string' if action == 'string' else 'null'})
    return dict(schema_version=1, case_id=spec['case_id'], protocol_sha256=runner.sha256(PROTOCOL), policy=policy, metadata=metadata,
                frames=binding.expected_record('default')['frames'][:3], frontend_calls=0, compiled_frames=3, interpreted_frames=0,
                teardown_handle_rejected=True)


def validate_record(data, schema='baseline', action='string', policy='shared-environment'):
    contract.require(contract.same_typed(data, expected_record(schema, action, policy)), 'Regenerated metadata/action/output differs')
    return dict(verified_frames=3, schema=schema, action=action, native_metadata_verified=True, ranking_allowed=False)


def artifact_state(build):
    directory = build / 'prototypes/declarative-dsl'
    paths = dict(object=directory / f'{TARGET}.dir/Release/dsl_aot_regeneration.obj', executable=directory / f'Release/{TARGET}.exe',
                 generator=directory / 'Release/gui_dsl_codegen.exe', generator_object=directory / 'gui_dsl_codegen.dir/Release/codegen.obj',
                 domain_input=directory / 'generated/authoring_input.hpp', generated_header=directory / 'generated/generated_renderers.hpp',
                 source_map=directory / 'generated/generated_renderers.hpp.map.json', generation_stamp=directory / 'generated/renderers.stamp',
                 embedded_source=directory / 'generated/authoring_source.hpp')
    return {name: file_state(path) for name, path in paths.items()}


def validate_transition(name, before, after, receipt):
    failed = name in FAILURES
    contract.require(receipt['status'] == ('failed' if failed else 'passed') and (receipt['exit_code'] != 0) == failed,
                     'Unexpected regeneration build outcome: ' + name)
    contract.require(after['embedded_source'] is None, 'AOT probe generated unnecessary embedded DSL source')
    if failed:
        code, message = FAILURES[name]
        log = receipt['stdout'] + receipt['stderr']
        contract.require(re.search(r'empty_schema\.gui:\d+:\d+: ' + code + ':', log), 'Missing original DSL diagnostic: ' + name)
        contract.require(message is None or message in log, 'Unexpected action diagnostic: ' + name)
        for key in ('generated_header', 'source_map', 'object', 'executable'):
            contract.require(before[key] is not None and before[key] == after[key], 'Failed generation replaced last valid ' + key)
    elif name in NO_OPS:
        contract.require(before == after, 'No-op changed native or generated artifacts: ' + name)
    else:
        for key in ('generated_header', 'source_map', 'object', 'executable', 'generation_stamp'):
            contract.require(after[key] is not None and before[key] != after[key], 'Metadata change did not regenerate ' + key + ': ' + name)
        if name != 'bootstrap':
            contract.require(before['generated_header']['sha256'] != after['generated_header']['sha256'], 'Metadata bytes stayed stale: ' + name)
    if name in ('action-recovery', 'action-rename', 'syntax-error', 'action-missing-retry'):
        for key in ('generator', 'generator_object'):
            contract.require(before[key] == after[key], 'DSL-only edit rebuilt frontend: ' + name)
    if name in ('schema-type', 'schema-add', 'action-type-error', 'action-missing-error', 'restore'):
        for key in ('generator', 'generator_object'):
            contract.require(before[key] != after[key], 'Domain definition edit failed to rebuild frontend: ' + name)


def execute(command, receipt, workspace, configuration='Release'):
    runner.main(['--id', 'aot-regeneration-' + receipt.parent.name + '-' + receipt.stem, '--framework', 'graphics-ui',
        '--workload', load_protocol()['case_id'], '--configuration', configuration, '--compiler', 'MSVC 19.44', '--timeout', '180',
        '--output', str(receipt), '--', *map(str, command)], workspace=workspace)
    result = json.loads(receipt.read_text(encoding='utf-8'))
    contract.require(result['failure'] is None and result['source_changed_during_run'] is False
                     and result['executable_changed_during_run'] is False, 'Unstable/unfinished regeneration process')
    contract.require(result['source_sha256'] == runner.source_manifest(workspace), 'Process snapshot manifest differs')
    return result


def record_probe(build, output, workspace, schema='baseline', action='string', policy='shared-environment', configuration='Release'):
    executable = build / 'prototypes/declarative-dsl' / configuration / (TARGET + '.exe')
    process = execute([executable], output / 'process.json', workspace, configuration)
    contract.require(process['status'] == 'passed' and process['exit_code'] == 0, 'Regenerated native probe failed')
    contract.require(process['executable']['sha256'] == runner.sha256(executable), 'Probe executable changed after run')
    validation = validate_record(json.loads(process['stdout']), schema, action, policy)
    with (output / 'recording.json').open('x', encoding='utf-8', newline='\n') as stream: stream.write(process['stdout'])
    contract.write_json(output / 'validation.json', validation)
    return dict(**validation, executable_sha256=process['executable']['sha256'],
                receipt_sha256=runner.sha256(output / 'process.json'), recording_sha256=runner.sha256(output / 'recording.json'),
                validation_sha256=runner.sha256(output / 'validation.json'))


def verify(output, workspace):
    spec = load_protocol(); output.mkdir(parents=True, exist_ok=False); workspace.mkdir(parents=True, exist_ok=False)
    snapshot = workspace / 'source'; snapshot.mkdir(); build = workspace / 'build'
    parent = runner.source_manifest(ROOT); commit = runner.git(ROOT, 'rev-parse', 'HEAD')
    for relative, digest in parent.items():
        path = snapshot / relative
        contract.require(path.resolve().is_relative_to(snapshot.resolve()), 'Snapshot path escapes workspace')
        content = (ROOT / relative).read_bytes()
        contract.require(hashlib.sha256(content).hexdigest() == digest, 'Source changed while copying snapshot')
        path.parent.mkdir(parents=True, exist_ok=True); path.write_bytes(content)
    contract.require(runner.source_manifest(snapshot) == parent, 'Source snapshot differs')
    configure = execute(['cmake', '-S', snapshot, '-B', build, '-G', 'Visual Studio 17 2022', '-A', 'x64', '-DBUILD_TESTING=ON',
                         '-DGUI_BUILD_DECLARATIVE_DSL=ON', '-DGUI_BUILD_DSL_AOT=ON'], output / 'configure.json', snapshot)
    contract.require(configure['status'] == 'passed', 'Snapshot configuration failed')
    stages = mutations((snapshot / DOMAIN).read_text(encoding='utf-8'), (snapshot / DSL).read_text(encoding='utf-8'))
    contract.require([stage['name'] for stage in stages] == spec['stages'], 'Mutation sequence differs')
    jobs = []
    for index, stage in enumerate(stages):
        name = stage['name']; folder = output / f'{index:02d}-{name}'; folder.mkdir()
        for relative, text in ((DOMAIN, stage['domain']), (DSL, stage['source'])):
            path = snapshot / relative
            if path.read_text(encoding='utf-8') != text: path.write_text(text, encoding='utf-8', newline='\n')
        before = artifact_state(build)
        receipt = execute(['cmake', '--build', build, '--config', 'Release', '--target', TARGET, '--parallel', '2'], folder / 'build.json', snapshot)
        after = artifact_state(build); validate_transition(name, before, after, receipt)
        # Preserve exact inputs even for failed builds; the last valid outputs are archived only on success.
        for relative in spec['mutated_sources']: (folder / Path(relative).name).write_bytes((snapshot / relative).read_bytes())
        job = dict(stage=name, build_status=receipt['status'], before=before, after=after, build_receipt_sha256=runner.sha256(folder / 'build.json'),
                   snapshot_manifest_sha256=manifest_digest(receipt['source_sha256']), source_sha256={path: runner.sha256(snapshot / path) for path in spec['mutated_sources']},
                   failed_build_binary_executed=False, verified_frames=0)
        if name not in FAILURES:
            job.update(record_probe(build, folder, snapshot, stage['schema'], stage['action']))
            generated = build / 'prototypes/declarative-dsl/generated'
            for filename in ('generated_renderers.hpp', 'generated_renderers.hpp.map.json'):
                (folder / filename).write_bytes((generated / filename).read_bytes())
            source_map = json.loads((generated / 'generated_renderers.hpp.map.json').read_text(encoding='utf-8'))
            for filename, source in source_map['sources'].items(): (folder / filename).write_bytes(Path(source['path']).read_bytes())
            mapping.load_verified(folder / 'generated_renderers.hpp.map.json', folder / 'generated_renderers.hpp')
        contract.write_json(folder / 'evidence.json', job); jobs.append(job)
        print(json.dumps(dict(stage=name, status='passed', expected_build_failure=name in FAILURES)), flush=True)
    # byte-for-byte restoration, including the untouched snapshot files
    contract.require(runner.source_manifest(snapshot) == parent, 'Final snapshot was not restored exactly')
    contract.require(runner.source_manifest(ROOT) == parent, 'User source changed during isolated builds')
    contract.require(len(jobs) == spec['expected_builds'] and sum(job['verified_frames'] == 3 for job in jobs) == spec['expected_successful_recordings'],
                     'Regeneration coverage differs')
    artifacts = {path.relative_to(output).as_posix(): runner.sha256(path) for path in sorted(output.rglob('*')) if path.is_file()}
    summary = dict(schema_version=1, artifact_kind='dsl-aot-isolated-regeneration', status='passed', parent_source_commit=commit,
                   parent_source_manifest_sha256=manifest_digest(parent), protocol_sha256=runner.sha256(PROTOCOL), builds=len(jobs),
                   expected_failed_builds=len(FAILURES), no_op_builds=len(NO_OPS), successful_recordings=10, verified_frames=30,
                   original_source_unchanged=True, snapshot_restored=True, failed_build_binary_executed=False, snapshot_source=str(snapshot),
                   jobs=jobs, artifact_sha256=artifacts, ranking_allowed=False, architecture_selected=False, gpu_verified=False,
                   limitations=['Single fixed MSVC/Release transition sequence; not a build performance comparison.',
                                'Checks frontend parse/type/name failures before publication; not OS crash, disk failure or concurrent writer atomicity.',
                                'Receipts hash actual snapshot inputs; repository commit identifies the parent source, not a commit of each mutation.',
                                'Metadata is trusted generated C++; callback implementation correctness and stale same-schema UI require separate checks.'])
    contract.write_json(output / 'summary.json', summary)
    return summary


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__); parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--workspace', type=Path); parser.add_argument('--check', action='store_true'); parser.add_argument('--build', type=Path)
    parser.add_argument('--configuration', default='Release'); parser.add_argument('--unique-run', action='store_true')
    parser.add_argument('--expected-default', choices=['shared-environment', 'copy-environment'], default='shared-environment')
    args = parser.parse_args(argv); output = args.output.resolve(); created = False
    if args.unique_run: output /= datetime.datetime.now(datetime.timezone.utc).strftime('%Y%m%dT%H%M%S-') + uuid.uuid4().hex[:12]
    try:
        if args.check:
            contract.require(args.build is not None, '--check requires --build')
            output.mkdir(parents=True, exist_ok=False); created = True
            result = record_probe(args.build.resolve(), output, ROOT, policy=args.expected_default, configuration=args.configuration)
            summary = dict(schema_version=1, artifact_kind='dsl-aot-regeneration-probe', status='passed', **result)
            contract.write_json(output / 'summary.json', summary)
        else:
            workspace = (args.workspace or ROOT / 'out/aot-regeneration' / uuid.uuid4().hex).resolve()
            contract.require(workspace.is_relative_to((ROOT / 'out').resolve()), 'Regeneration workspace must stay in GraphicsUI/out')
            contract.require(not output.is_relative_to(workspace) and not workspace.is_relative_to(output), 'Evidence and mutable workspace must be separate')
            created = not output.exists(); summary = verify(output, workspace)
    except (ValueError, KeyError, TypeError, OSError) as error:
        if created and output.is_dir() and not (output / 'summary.json').exists():
            contract.write_json(output / 'summary.json', dict(schema_version=1, artifact_kind='dsl-aot-isolated-regeneration', status='failed', failure=str(error), ranking_allowed=False))
        print(f'AOT regeneration failed: {error}', file=sys.stderr); return 1
    print(json.dumps(dict(status=summary['status'], summary=str(output / 'summary.json')))); return 0


if __name__ == '__main__': raise SystemExit(main())

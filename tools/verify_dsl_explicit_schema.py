"""Verify initially empty declared collections and transactional data-shape diagnostics."""
import argparse
import datetime
import json
from pathlib import Path
import sys
import uuid

import authoring_prototypes as contract
import run_experiment as runner
from verify_authoring_candidate import validate_process

ROOT = contract.ROOT
PROTOCOL = ROOT / 'fixtures/dsl-explicit-schema.json'
SOURCE = ROOT / 'prototypes/declarative-dsl/empty_schema.gui'
EVENTS = ['initial', 'load_entries', 'load_tags', 'increment_alpha', 'bad_record_type', 'post_reject_click', 'missing_field', 'extra_field',
          'missing_collection', 'extra_collection', 'wrong_scalar', 'extra_scalar', 'missing_scalar', 'clear_entries', 'stale_alpha',
          'reload_entries', 'increment_gamma', 'clear_all', 'empty_again', 'teardown']
ERRORS = dict(bad_record_type='collections.entries[0].value: expected int', missing_field='collections.entries[0].title: missing field',
              extra_field='collections.entries[0].note: undeclared field', missing_collection='collections.tags: missing collection',
              extra_collection='collections.rogue: undeclared collection', wrong_scalar='values.width: expected int',
              extra_scalar='values.rogue: undeclared binding', missing_scalar='values.width: missing binding')


def load_protocol():
    data = json.loads(PROTOCOL.read_text(encoding='utf-8'))
    expected = dict(schema_version=1, case_id='p2-dsl-explicit-schema-v1', events=EVENTS, frames=11, rejected_updates=8,
                    policies=['copy-environment', 'shared-environment'], modes=['ast-interpreter', 'cpp-aot'],
                    inference_only_initial_empty='rejected', explicit_initial_empty='supported', ranking_allowed=False)
    contract.require(contract.same_typed(data, expected), 'Explicit schema protocol differs')
    return data


def expected_steps():
    load_protocol(); tokens = json.loads((ROOT / 'fixtures/tokens.json').read_text(encoding='utf-8'))
    entries = []; tags = []; steps = []; sequence = 0
    for event in EVENTS:
        if event in ERRORS:
            steps.append(dict(event=event, status='rejected-update', diagnostic=dict(file=SOURCE.name, code='E_TYPE', line=1, column=1,
                message='schema mismatch at ' + ERRORS[event]), model_preserved=True, snapshot_preserved=True)); continue
        if event == 'teardown':
            steps.append(dict(event=event, status='rejected', handle_rejected=True, retained_frame_preserved=True)); continue
        if event == 'load_entries': entries = [('alpha', 'Alpha', 1), ('beta', 'Beta', 2)]
        elif event == 'load_tags': tags = [('hot', 'Hot')]
        elif event in ('increment_alpha', 'post_reject_click'): entries[0] = ('alpha', 'Alpha', 2 if event == 'increment_alpha' else 3)
        elif event == 'clear_entries': entries.clear()
        elif event == 'reload_entries': entries = [('gamma', 'Gamma', 9)]
        elif event == 'increment_gamma': entries[0] = ('gamma', 'Gamma', 10)
        elif event == 'clear_all': entries.clear(); tags.clear()
        nodes = [contract.node('empty.root', 'canvas', [0, 0, 1440, 900])]
        for index, (key, title, value) in enumerate(entries):
            nodes.extend([contract.node('empty.card.' + key, 'metric', [24, 100 + index * 100, 600, 56], title + ': ' + str(value), value),
                          contract.node('empty.increment.' + key, 'button', [660, 100 + index * 100, 140, 32], 'Increment')])
        for index, (key, title) in enumerate(tags): nodes.append(contract.node('empty.tag.' + key, 'label', [24, 420 + index * 40, 800, 32], title))
        steps.append(dict(event=event, status='frame', handle_rejected=event == 'stale_alpha',
                          frame=contract.frame('empty_schema', sequence, event, 1440, 900, True, nodes, tokens))); sequence += 1
    return steps


def expected_record(mode, selector, expected_default='shared-environment'):
    load_protocol()
    contract.require(mode in ('ast-interpreter', 'cpp-aot') and selector in ('copy', 'shared', 'default')
                     and expected_default in ('copy-environment', 'shared-environment'), 'Schema identity differs')
    return dict(schema_version=1, case_id='p2-dsl-explicit-schema-v1', protocol_sha256=runner.sha256(PROTOCOL), source_sha256=runner.sha256(SOURCE),
        selector=selector, policy=expected_default if selector == 'default' else selector + '-environment', mode=mode,
        initially_empty=True, declaration_owned=True, steps=expected_steps(), execution_counters=dict(frontend_calls=1 if mode == 'ast-interpreter' else 0,
            interpreted_frames=11 if mode == 'ast-interpreter' else 0, compiled_frames=11 if mode == 'cpp-aot' else 0))


def validate_record(data, mode, selector, expected_default='shared-environment'):
    contract.require(contract.same_typed(data, expected_record(mode, selector, expected_default)), 'Explicit schema output/rollback/diagnostic differs')
    return dict(verified_frames=11, verified_steps=20, rejected_updates=8, initially_empty_verified=True, declaration_owned=True,
                ranking_allowed=False, architecture_selected=False, gpu_verified=False)


def collect(build, output, configuration='Release', expected_default='shared-environment'):
    source = runner.source_manifest(ROOT); jobs = []
    for short, mode in (('ast', 'ast-interpreter'), ('aot', 'cpp-aot')):
        for selector in ('copy', 'shared', 'default'):
            folder = output / f'{short}-{selector}'; folder.mkdir()
            executable = (build / configuration / f'gui_explicit_schema_{short}_{selector}.exe').resolve(strict=True)
            receipt = folder / 'process.json'
            code = runner.main(['--id', f'explicit-schema-{short}-{selector}', '--framework', 'graphics-ui', '--workload', 'p2-dsl-explicit-schema-v1',
                '--configuration', configuration, '--timeout', '20', '--output', str(receipt), '--', str(executable)])
            contract.require(code == 0, 'Explicit schema native process failed; see receipt')
            process = json.loads(receipt.read_text(encoding='utf-8')); validate_process(process, executable, source)
            data = json.loads(process['stdout']); validation = validate_record(data, mode, selector, expected_default)
            with (folder / 'recording.json').open('x', encoding='utf-8', newline='\n') as stream: stream.write(process['stdout'])
            contract.write_json(folder / 'validation.json', validation)
            jobs.append(dict(mode=mode, selector=selector, policy=data['policy'], **validation, executable_sha256=process['executable']['sha256'],
                receipt=receipt.relative_to(output).as_posix(), receipt_sha256=runner.sha256(receipt), recording_sha256=runner.sha256(folder / 'recording.json'),
                validation_sha256=runner.sha256(folder / 'validation.json')))
    contract.require(runner.source_manifest(ROOT) == source, 'Explicit schema source changed during collection')
    return dict(schema_version=1, artifact_kind='dsl-explicit-schema-validation', status='passed', source_commit=runner.git(ROOT, 'rev-parse', 'HEAD'),
        expected_default=expected_default, process_count=6, verified_frames=66, verified_steps=120, rejected_updates=48, jobs=jobs,
        ranking_allowed=False, architecture_selected=False, gpu_verified=False,
        limitations=['Synchronous typed collections; no nullable/union fields, schema migration or async loading API.',
                     'Caller-provided native renderer must match its declaration; this fixture shares authored metadata with codegen.'])


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__); parser.add_argument('--build', type=Path, required=True); parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--configuration', default='Release'); parser.add_argument('--expected-default', choices=['shared-environment', 'copy-environment'], default='shared-environment')
    parser.add_argument('--unique-run', action='store_true'); args = parser.parse_args(argv); output = args.output.resolve()
    if args.unique_run: output /= datetime.datetime.now(datetime.timezone.utc).strftime('%Y%m%dT%H%M%S-') + uuid.uuid4().hex[:12]
    created = False
    try:
        output.mkdir(parents=True, exist_ok=False); created = True; summary = collect(args.build.resolve(), output, args.configuration, args.expected_default)
    except (ValueError, KeyError, TypeError, OSError) as error:
        if not created: print(f'Schema output unavailable: {error}', file=sys.stderr); return 1
        summary = dict(schema_version=1, artifact_kind='dsl-explicit-schema-validation', status='failed', failure=str(error), ranking_allowed=False, architecture_selected=False)
    contract.write_json(output / 'summary.json', summary); print(json.dumps(dict(status=summary['status'], summary=str(output / 'summary.json'))))
    return 0 if summary['status'] == 'passed' else 1


if __name__ == '__main__': raise SystemExit(main())

"""Validate generated AOT declarations/action signatures before any renderer invocation."""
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
PROTOCOL = ROOT / 'fixtures/dsl-aot-contract.json'
DECLARATIONS = dict(field_type='collections.entries.value: expected int', missing_field='collections.entries.title: missing binding',
    extra_field='collections.entries.note: undeclared binding', missing_collection='collections.tags: missing collection',
    extra_collection='collections.rogue: undeclared collection', scalar_type='values.width: expected int',
    missing_scalar='values.width: missing binding', extra_scalar='values.rogue: undeclared binding')
CONTRACTS = dict(missing_action='actions.increment_entry: missing action', action_type='actions.increment_entry: expected string',
    empty_callback='actions.increment_entry: missing callback', metadata_version='metadata.version: expected 1', empty_file='metadata.file: missing name',
    empty_workload='metadata.workload: missing name', empty_renderer='metadata.renderer: missing callback')


def load_protocol():
    data = json.loads(PROTOCOL.read_text(encoding='utf-8'))
    expected = dict(schema_version=1, case_id='p2-dsl-aot-contract-v1', selectors=['copy', 'shared', 'default'],
        success_events=['initial', 'load_entries', 'increment_alpha', 'clear_all'], contract_rejections=[*DECLARATIONS, *CONTRACTS],
        data_rejection='invalid_initial_record', frames=4, ranking_allowed=False)
    contract.require(contract.same_typed(data, expected), 'AOT binding protocol differs')
    return data


def expected_record(selector, expected_default='shared-environment'):
    spec = load_protocol(); contract.require(selector in spec['selectors'] and expected_default in ('copy-environment', 'shared-environment'), 'Binding selector differs')
    rejections = []
    for name, suffix in {**DECLARATIONS, **CONTRACTS}.items():
        prefix = 'compiled declaration mismatch at ' if name in DECLARATIONS else 'compiled contract mismatch at '
        rejections.append(dict(case=name, code='E_CONTRACT', file='' if name == 'empty_file' else 'empty_schema.gui', line=1, column=1,
                               message=prefix + suffix, renderer_calls=0))
    rejections.append(dict(case='invalid_initial_record', code='E_TYPE', file='empty_schema.gui', line=1, column=1,
                          message='schema mismatch at collections.entries[0].value: expected int', renderer_calls=0))
    frames = []; tokens = json.loads((ROOT / 'fixtures/tokens.json').read_text(encoding='utf-8'))
    for sequence, event in enumerate(spec['success_events']):
        nodes = [contract.node('empty.root', 'canvas', [0, 0, 1440, 900])]
        if event in ('load_entries', 'increment_alpha'):
            for index, (key, title, value) in enumerate((('alpha', 'Alpha', 2 if event == 'increment_alpha' else 1), ('beta', 'Beta', 2))):
                nodes.extend([contract.node('empty.card.' + key, 'metric', [24, 100 + index * 100, 600, 56], f'{title}: {value}', value),
                              contract.node('empty.increment.' + key, 'button', [660, 100 + index * 100, 140, 32], 'Increment')])
        frames.append(contract.frame('empty_schema', sequence, event, 1440, 900, True, nodes, tokens))
    return dict(schema_version=1, case_id=spec['case_id'], protocol_sha256=runner.sha256(PROTOCOL), selector=selector,
        policy=expected_default if selector == 'default' else selector + '-environment', metadata_version=1, rejections=rejections, frames=frames,
        renderer_calls=4, frontend_calls=0, compiled_frames=4, declaration_owned=True, unused_actions_allowed=True, teardown_handle_rejected=True)


def validate_record(data, selector, expected_default='shared-environment'):
    contract.require(contract.same_typed(data, expected_record(selector, expected_default)), 'AOT binding metadata/rejections/output differs')
    return dict(verified_frames=4, contract_rejections=15, data_rejections=1, renderer_calls_on_rejection=0,
                ranking_allowed=False, architecture_selected=False, gpu_verified=False)


def collect(build, output, configuration='Release', expected_default='shared-environment'):
    source = runner.source_manifest(ROOT); jobs = []
    for selector in load_protocol()['selectors']:
        directory = output / selector; directory.mkdir(); executable = (build / configuration / f'gui_aot_binding_{selector}.exe').resolve(strict=True)
        receipt = directory / 'process.json'
        code = runner.main(['--id', 'aot-binding-' + selector, '--framework', 'graphics-ui', '--workload', 'p2-dsl-aot-contract-v1',
            '--configuration', configuration, '--timeout', '20', '--output', str(receipt), '--', str(executable)])
        contract.require(code == 0, 'Binding native process failed; see receipt')
        process = json.loads(receipt.read_text(encoding='utf-8')); validate_process(process, executable, source)
        data = json.loads(process['stdout']); validation = validate_record(data, selector, expected_default)
        with (directory / 'recording.json').open('x', encoding='utf-8', newline='\n') as stream: stream.write(process['stdout'])
        contract.write_json(directory / 'validation.json', validation)
        jobs.append(dict(selector=selector, policy=data['policy'], **validation, executable_sha256=process['executable']['sha256'],
            receipt=receipt.relative_to(output).as_posix(), receipt_sha256=runner.sha256(receipt), recording_sha256=runner.sha256(directory / 'recording.json'),
            validation_sha256=runner.sha256(directory / 'validation.json')))
    contract.require(runner.source_manifest(ROOT) == source, 'Binding source changed during collection')
    return dict(schema_version=1, artifact_kind='dsl-aot-binding-validation', status='passed', source_commit=runner.git(ROOT, 'rev-parse', 'HEAD'),
        expected_default=expected_default, process_count=3, verified_frames=12, contract_rejections=45, data_rejections=3, renderer_calls_on_rejection=0, jobs=jobs,
        ranking_allowed=False, architecture_selected=False, gpu_verified=False,
        limitations=['Generated metadata is trusted code, not cryptographic proof against forged C++ descriptors or callbacks.',
                     'Legacy raw-renderer constructors retain the caller responsibility to match schema and native function.'])


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__); parser.add_argument('--build', type=Path, required=True); parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--configuration', default='Release'); parser.add_argument('--expected-default', choices=['shared-environment', 'copy-environment'], default='shared-environment')
    parser.add_argument('--unique-run', action='store_true'); args = parser.parse_args(argv); output = args.output.resolve()
    if args.unique_run: output /= datetime.datetime.now(datetime.timezone.utc).strftime('%Y%m%dT%H%M%S-') + uuid.uuid4().hex[:12]
    created = False
    try:
        output.mkdir(parents=True, exist_ok=False); created = True; summary = collect(args.build.resolve(), output, args.configuration, args.expected_default)
    except (ValueError, KeyError, TypeError, OSError) as error:
        if not created: print(f'Binding output unavailable: {error}', file=sys.stderr); return 1
        summary = dict(schema_version=1, artifact_kind='dsl-aot-binding-validation', status='failed', failure=str(error), ranking_allowed=False, architecture_selected=False)
    contract.write_json(output / 'summary.json', summary); print(json.dumps(dict(status=summary['status'], summary=str(output / 'summary.json'))))
    return 0 if summary['status'] == 'passed' else 1


if __name__ == '__main__': raise SystemExit(main())

"""Verify nested/multi-collection failure recovery and default DSL scope selection."""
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
PROTOCOL = ROOT / 'fixtures/dsl-scope-boundary.json'
SOURCE = ROOT / 'prototypes/declarative-dsl/scope_boundary.gui'
EVENTS = ['initial', 'increment', 'reverse', 'empty_items', 'refill_items', 'stale_after_refill', 'empty_groups', 'refill_groups',
          'abort_action', 'post_abort_click', 'overflow', 'repair_overflow', 'duplicate', 'repair_duplicate', 'bad_viewport', 'repair_viewport', 'teardown']


def load_protocol():
    data = json.loads(PROTOCOL.read_text(encoding='utf-8'))
    expected = dict(schema_version=1, case_id='p2-dsl-scope-boundaries-v1', events=EVENTS, frames=12,
        render_errors=['E_RANGE', 'E_ID', 'E_LAYOUT'], policies=['copy-environment', 'shared-environment'], modes=['ast-interpreter', 'cpp-aot'],
        initial_empty_collection='requires-explicit-schema-not-supported', ranking_allowed=False)
    contract.require(contract.same_typed(data, expected), 'Scope boundary protocol differs')
    return data


def location(fragment, token):
    matches = [(number, line) for number, line in enumerate(SOURCE.read_text(encoding='utf-8').splitlines(), 1) if fragment in line]
    contract.require(len(matches) == 1, 'Boundary source anchor is ambiguous')
    number, line = matches[0]
    return dict(line=number, column=len(line[:line.index(token)].encode('utf-8')) + 1)


def diagnostic(event):
    if event == 'bad_viewport': return dict(file=SOURCE.name, code='E_LAYOUT', line=1, column=1, calls=[])
    at = location('9223372036854775807 + amount', '+') if event == 'overflow' else location('metric "boundary.card."', 'metric')
    return dict(file=SOURCE.name, code='E_RANGE' if event == 'overflow' else 'E_ID', **at,
                calls=[dict(name='Group', **location('use Group(', 'Group')), dict(name='Cell', **location('use Cell(', 'Cell'))])


def expected_steps():
    load_protocol(); tokens = json.loads((ROOT / 'fixtures/tokens.json').read_text(encoding='utf-8'))
    groups = [('alpha', 'Alpha', 10), ('beta', 'Beta', 20)]; items = [('one', 'One', 1), ('two', 'Two', 2)]
    steps = []; sequence = 0
    for event in EVENTS:
        if event == 'abort_action':
            steps.append(dict(event=event, status='rolled-back', snapshot_preserved=True, model_preserved=True)); continue
        if event == 'teardown':
            steps.append(dict(event=event, status='rejected', handle_rejected=True, retained_frame_preserved=True)); continue
        if event in ('overflow', 'duplicate', 'bad_viewport'):
            steps.append(dict(event=event, status='error', diagnostic=diagnostic(event), stale_snapshot_rejected=True,
                              handle_rejected=True, retained_frame_preserved=True)); continue
        if event == 'increment': items[0] = ('one', 'One', 2)
        elif event == 'reverse': groups.reverse(); items.reverse()
        elif event == 'empty_items': items.clear()
        elif event in ('refill_items', 'repair_duplicate'): items = [('three', 'Three', 3 if event == 'refill_items' else 4), ('four', 'Four', 4)]
        elif event == 'empty_groups': groups.clear()
        elif event == 'refill_groups': groups = [('gamma', 'Gamma', 30)]
        elif event == 'post_abort_click': items[0] = ('three', 'Three', 4)
        nodes = [contract.node('boundary.root', 'canvas', [0, 0, 1440, 900])]
        for group_index, (group_id, group_title, base) in enumerate(groups):
            for item_index, (item_id, item_title, amount) in enumerate(items):
                top = 100 + (group_index * 2 + item_index) * 40
                nodes.extend([contract.node(f'boundary.card.{group_id}.{item_id}', 'metric', [24, top, 600, 32], f'{group_title} / {item_title}: {base + amount}', base + amount),
                              contract.node(f'boundary.increment.{group_id}.{item_id}', 'button', [660, top, 140, 32], 'Increment')])
        steps.append(dict(event=event, status='frame', handle_rejected=event == 'stale_after_refill',
                          frame=contract.frame('scope_boundary', sequence, event, 1440, 900, True, nodes, tokens)))
        sequence += 1
    return steps


def expected_record(mode, selector, expected_default='shared-environment'):
    load_protocol()
    contract.require(mode in ('ast-interpreter', 'cpp-aot') and selector in ('copy', 'shared', 'default')
                     and expected_default in ('copy-environment', 'shared-environment'), 'Boundary identity differs')
    policy = expected_default if selector == 'default' else selector + '-environment'
    return dict(schema_version=1, case_id='p2-dsl-scope-boundaries-v1', protocol_sha256=runner.sha256(PROTOCOL), source_sha256=runner.sha256(SOURCE),
                selector=selector, policy=policy, mode=mode, initial_empty_rejected=True, steps=expected_steps(),
                execution_counters=dict(frontend_calls=1 if mode == 'ast-interpreter' else 0,
                                        interpreted_frames=12 if mode == 'ast-interpreter' else 0, compiled_frames=12 if mode == 'cpp-aot' else 0))


def validate_record(data, mode, selector, expected_default='shared-environment'):
    contract.require(contract.same_typed(data, expected_record(mode, selector, expected_default)), 'Scope boundary output/diagnostics/default policy differs')
    return dict(verified_frames=12, verified_steps=17, verified_render_errors=3, action_rollback_verified=True,
                initial_empty_supported=False, ranking_allowed=False, architecture_selected=False, gpu_verified=False)


def collect(build, output, configuration='Release', expected_default='shared-environment', default_only=False):
    source = runner.source_manifest(ROOT); jobs = []; selectors = ['default'] if default_only else ['copy', 'shared', 'default']
    for short, mode in (('ast', 'ast-interpreter'), ('aot', 'cpp-aot')):
        for selector in selectors:
            directory = output / f'{short}-{selector}'; directory.mkdir()
            executable = (build / configuration / f'gui_scope_boundary_{short}_{selector}.exe').resolve(strict=True)
            receipt = directory / 'process.json'
            code = runner.main(['--id', f'scope-boundary-{short}-{selector}', '--framework', 'graphics-ui', '--workload', 'p2-dsl-scope-boundaries-v1',
                                '--configuration', configuration, '--timeout', '20', '--output', str(receipt), '--', str(executable)])
            contract.require(code == 0, 'Boundary native process failed; see receipt')
            process = json.loads(receipt.read_text(encoding='utf-8')); validate_process(process, executable, source)
            data = json.loads(process['stdout']); validated = validate_record(data, mode, selector, expected_default)
            with (directory / 'recording.json').open('x', encoding='utf-8', newline='\n') as stream: stream.write(process['stdout'])
            contract.write_json(directory / 'validation.json', validated)
            jobs.append(dict(mode=mode, selector=selector, policy=data['policy'], **validated, executable_sha256=process['executable']['sha256'],
                             receipt=receipt.relative_to(output).as_posix(), receipt_sha256=runner.sha256(receipt), recording_sha256=runner.sha256(directory / 'recording.json'),
                             validation_sha256=runner.sha256(directory / 'validation.json')))
    contract.require(runner.source_manifest(ROOT) == source, 'Boundary source changed during collection')
    return dict(schema_version=1, artifact_kind='dsl-scope-boundary-validation', status='passed', source_commit=runner.git(ROOT, 'rev-parse', 'HEAD'),
                expected_default=expected_default, default_only=default_only, process_count=len(jobs), verified_frames=len(jobs) * 12,
                verified_steps=len(jobs) * 17, verified_render_errors=len(jobs) * 3, jobs=jobs,
                ranking_allowed=False, architecture_selected=False, gpu_verified=False,
                limitations=['Synchronous scope lifetimes only; no sanitizer, concurrency, OS input or GPU.',
                             'This fixture uses inference-only constructors; explicit-schema startup is verified separately.'])


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__); parser.add_argument('--build', type=Path, required=True); parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--configuration', default='Release'); parser.add_argument('--expected-default', choices=['shared-environment', 'copy-environment'], default='shared-environment')
    parser.add_argument('--default-only', action='store_true'); parser.add_argument('--unique-run', action='store_true'); args = parser.parse_args(argv)
    output = args.output.resolve()
    if args.unique_run: output /= datetime.datetime.now(datetime.timezone.utc).strftime('%Y%m%dT%H%M%S-') + uuid.uuid4().hex[:12]
    created = False
    try:
        output.mkdir(parents=True, exist_ok=False); created = True
        summary = collect(args.build.resolve(), output, args.configuration, args.expected_default, args.default_only)
    except (ValueError, KeyError, TypeError, OSError) as error:
        if not created: print(f'Boundary output unavailable: {error}', file=sys.stderr); return 1
        summary = dict(schema_version=1, artifact_kind='dsl-scope-boundary-validation', status='failed', failure=str(error), ranking_allowed=False, architecture_selected=False)
    contract.write_json(output / 'summary.json', summary); print(json.dumps(dict(status=summary['status'], summary=str(output / 'summary.json'))))
    return 0 if summary['status'] == 'passed' else 1


if __name__ == '__main__': raise SystemExit(main())

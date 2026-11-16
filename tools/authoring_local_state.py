"""Domain inputs and independent oracle for explicitly owned component-local state."""
import argparse
import copy
import datetime
import json
from pathlib import Path
import sys
import uuid

import authoring_prototypes as base
from fixture_codegen import cpp_string
import run_experiment as runner
from verify_authoring_candidate import validate_process

ROOT = base.ROOT
PROTOCOL = ROOT / 'fixtures/authoring-local-state.json'
BASE_MODES = ['builder', 'ast-copy', 'ast-shared', 'aot-copy', 'aot-shared']
MODES = [*BASE_MODES, 'hybrid']
EVENTS = ['initial', 'increment_left_alpha', 'increment_right_alpha', 'increment_left_again', 'reverse', 'rename_alpha',
          'reset_left_alpha', 'reset_handle_rejected', 'increment_reset_alpha', 'erase_beta', 'removed_handle_rejected', 'insert_beta',
          'remounted_handle_rejected', 'increment_new_beta', 'clear', 'cleared_handle_rejected', 'insert_alpha', 'increment_new_right_alpha',
          'duplicate_rejected', 'missing_reset_rejected', 'final_clear']


def load_protocol():
    data = json.loads(PROTOCOL.read_text(encoding='utf-8'))
    expected_keys = {'schema_version', 'case_id', 'size', 'initial_items', 'events', 'frames', 'scopes', 'identity', 'unmount', 'reset', 'ranking_allowed'}
    base.require(set(data) == expected_keys and type(data['schema_version']) is int and data['schema_version'] == 1
                 and data['case_id'] == 'p2-component-local-state-v1' and base.same_typed(data['size'], [1440, 900])
                 and type(data['frames']) is int and data['frames'] == len(data['events']) == 21
                 and data['scopes'] == ['left', 'right'] and data['identity'] == 'scope-and-stable-key'
                 and data['unmount'] == 'discard-on-successful-model-update' and data['reset'] == 'fresh-generation-zero-count'
                 and data['ranking_allowed'] is False, 'Local state protocol differs')
    base.require(base.same_typed(data['initial_items'], [dict(id='alpha', title='Alpha'), dict(id='beta', title='Beta')]), 'Local props differ')
    base.require([event['event'] for event in data['events']] == EVENTS, 'Local event order differs')
    for event in data['events']:
        op = event['op']
        fields = {'event', 'op'} | ({'scope', 'key'} if op in ('click', 'reset', 'reject_missing') else
                  {'key', 'title', 'index'} if op in ('insert', 'reject_duplicate') else {'key', 'title'} if op == 'rename' else
                  {'key'} if op == 'erase' else {'saved'} if op == 'reject_saved' else set())
        base.require(op in ('none', 'click', 'reset', 'reverse', 'rename', 'erase', 'insert', 'clear', 'reject_saved', 'reject_duplicate', 'reject_missing')
                     and set(event) == fields, 'Local event fields differ')
        for key in fields - {'index'}: base.require(type(event[key]) is str and event[key], 'Local event string differs')
        if 'index' in event: base.require(type(event['index']) is int and event['index'] >= 0, 'Local index differs')
        if 'scope' in event: base.require(event['scope'] in data['scopes'], 'Local scope differs')
    return data


def reference_steps():
    spec = load_protocol(); props = copy.deepcopy(spec['initial_items']); cells = {}; generation = 0; released = 0; steps = []
    tokens = json.loads((ROOT / 'fixtures/tokens.json').read_text(encoding='utf-8'))
    def reconcile():
        nonlocal generation, released, cells
        active = {(scope, item['id']) for scope in spec['scopes'] for item in props}
        released += len(set(cells) - active); cells = {key: value for key, value in cells.items() if key in active}
        for scope in spec['scopes']:
            for item in props:
                key = (scope, item['id'])
                if key not in cells:
                    generation += 1; cells[key] = dict(count=0, generation=generation)
    reconcile()
    for sequence, event in enumerate(spec['events']):
        op = event['op']
        if op == 'click': cells[event['scope'], event['key']]['count'] += 1
        elif op == 'reset':
            generation += 1; released += 1; cells[event['scope'], event['key']] = dict(count=0, generation=generation)
        elif op == 'reverse': props.reverse()
        elif op == 'rename': next(item for item in props if item['id'] == event['key'])['title'] = event['title']
        elif op == 'erase': props.remove(next(item for item in props if item['id'] == event['key']))
        elif op == 'insert': props.insert(event['index'], dict(id=event['key'], title=event['title']))
        elif op == 'clear': props.clear()
        reconcile()
        nodes = [base.node('local.root', 'canvas', [0, 0, *spec['size']])]; instances = []
        for scope in spec['scopes']:
            for index, item in enumerate(props):
                cell = cells[scope, item['id']]; prefix = 'local.' + scope; x = 24 if scope == 'left' else 744; y = 100 + 100 * index
                nodes += [base.node(prefix + '.counter.' + item['id'], 'metric', [x, y, 400, 56], item['title'] + ': ' + str(cell['count']), cell['count']),
                          base.node(prefix + '.increment.' + item['id'], 'button', [x + 416, y, 140, 32], 'Increment')]
                instances.append(dict(scope=scope, key=item['id'], **cell))
        steps.append(dict(event=event['event'], status='rejected-handle' if op == 'reject_saved' else 'rejected-update' if op.startswith('reject_') else 'frame',
                          props=copy.deepcopy(props), instances=instances, created=generation, released=released, live=len(cells),
                          frame=base.frame('local_state', sequence, event['event'], *spec['size'], True, nodes, tokens)))
    return steps


def expected_record(mode):
    base.require(mode in MODES, 'Local mode differs')
    return dict(schema_version=1, case_id=load_protocol()['case_id'], protocol_sha256=runner.sha256(PROTOCOL), mode=mode,
                policy='retained' if mode == 'builder' else 'snapshot-style' if mode == 'hybrid' else mode.split('-')[1] + '-environment', steps=reference_steps(),
                frontend_calls=1 if mode.startswith('ast') else 0, interpreted_frames=21 if mode.startswith('ast') else 0,
                compiled_frames=21 if mode.startswith('aot') else 0, stale_rejections=4, invalid_updates=2, teardown_rejected=True,
                retained_frame_preserved=True, local_live_after_clear=0,
                **(dict(native_frames=21,style_revision=1,style_load_attempts=1,style_load_successes=1) if mode == 'hybrid' else {}))


def validate_record(data, mode):
    base.require(base.same_typed(data, expected_record(mode)), 'Local identity/state/lifetime/frame recording differs')
    return dict(verified_frames=21, stale_rejections=4, invalid_updates=2, ranking_allowed=False, architecture_selected=False, gpu_verified=False)


def generate():
    spec = load_protocol()
    lines = ['// Domain props and operations only; no expected local counters, generations or frames.', '#pragma once', '#include "recording.hpp"',
             'namespace local_input {', 'struct Prop {std::string id,title; bool operator==(const Prop&) const = default;};',
             'struct Cell {std::string scope,key; std::int64_t count,generation; bool operator==(const Cell&) const = default;};',
             'struct Event {std::string event,op,scope,key,title,saved; int index{};};', 'inline std::vector<Prop> items() {return {']
    lines += ['{' + cpp_string(item['id']) + ',' + cpp_string(item['title']) + '},' for item in spec['initial_items']]
    lines += ['};}', 'inline std::vector<Event> events() {return {']
    for event in spec['events']:
        lines.append('{' + ','.join(cpp_string(event.get(key, '')) for key in ('event', 'op', 'scope', 'key', 'title', 'saved')) + ',' + str(event.get('index', 0)) + '},')
    lines += ['};}', 'inline const std::string protocol_sha256=' + cpp_string(runner.sha256(PROTOCOL)) + ';', '}']
    return '\n'.join(lines) + '\n'


def collect(build, output, configuration, include_hybrid=False):
    source = runner.source_manifest(ROOT); jobs = []
    modes = MODES if include_hybrid else BASE_MODES
    for mode in modes:
        folder = output / mode; folder.mkdir(); executable = (build / configuration / ('gui_local_state_' + mode.replace('-', '_') + '.exe')).resolve(strict=True)
        path = folder / 'process.json'
        code = runner.main(['--id', 'component-local-' + mode, '--framework', 'graphics-ui', '--workload', load_protocol()['case_id'],
            '--configuration', configuration, '--timeout', '30', '--output', str(path), '--', str(executable)])
        base.require(code == 0, 'Local native process failed; see receipt')
        process = json.loads(path.read_text(encoding='utf-8')); validate_process(process, executable, source)
        validation = validate_record(json.loads(process['stdout']), mode)
        with (folder / 'recording.json').open('x', encoding='utf-8', newline='\n') as stream: stream.write(process['stdout'])
        base.write_json(folder / 'validation.json', validation)
        jobs.append(dict(mode=mode, **validation, executable_sha256=process['executable']['sha256'], receipt=mode + '/process.json',
                         receipt_sha256=runner.sha256(path), recording_sha256=runner.sha256(folder / 'recording.json'), validation_sha256=runner.sha256(folder / 'validation.json')))
    base.require(runner.source_manifest(ROOT) == source, 'Local source changed during recording')
    return dict(schema_version=1, artifact_kind='component-local-state-validation', status='passed', source_commit=runner.git(ROOT, 'rev-parse', 'HEAD'),
                process_count=len(modes), verified_frames=21*len(modes), stale_rejections=4*len(modes), invalid_updates=2*len(modes), jobs=jobs,
                ranking_allowed=False, architecture_selected=False, gpu_verified=False,
                limitations=['Explicit native-host state; no new DSL local-state syntax or selected product Core.',
                             'Synchronous, bounded two-scope counter fixture; no async, persistence, nested component path or hot reload policy.'])


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__); parser.add_argument('--output', type=Path, required=True); parser.add_argument('--generate', action='store_true')
    parser.add_argument('--embed', action='store_true')
    parser.add_argument('--include-hybrid', action='store_true', help='Require the sixth, independent Hybrid path')
    parser.add_argument('--build', type=Path); parser.add_argument('--configuration', default='Release'); parser.add_argument('--unique-run', action='store_true')
    args = parser.parse_args(argv)
    if args.generate or args.embed:
        base.require(not (args.generate and args.embed), 'Choose domain generation or raw source embedding')
        content = generate() if args.generate else ('// Raw source only; no AST or oracle.\n#pragma once\n#include <string_view>\nnamespace local_source {\ninline constexpr std::string_view source='
            + cpp_string((ROOT / 'prototypes/declarative-dsl/local_state.gui').read_bytes().decode('utf-8')) + ';\n}\n')
        args.output.parent.mkdir(parents=True, exist_ok=True)
        if not args.output.exists() or args.output.read_text(encoding='utf-8') != content: args.output.write_text(content, encoding='utf-8', newline='\n')
        return 0
    output = args.output.resolve(); created = False
    if args.unique_run: output /= datetime.datetime.now(datetime.timezone.utc).strftime('%Y%m%dT%H%M%S-') + uuid.uuid4().hex[:12]
    try:
        base.require(args.build is not None, '--build is required'); output.mkdir(parents=True, exist_ok=False); created = True
        summary = collect(args.build.resolve(), output, args.configuration, args.include_hybrid)
    except (ValueError, KeyError, TypeError, OSError) as error:
        if not created: print(f'Local state output unavailable: {error}', file=sys.stderr); return 1
        summary = dict(schema_version=1, artifact_kind='component-local-state-validation', status='failed', failure=str(error), ranking_allowed=False)
    base.write_json(output / 'summary.json', summary); print(json.dumps(dict(status=summary['status'], summary=str(output / 'summary.json'))))
    return 0 if summary['status'] == 'passed' else 1


if __name__ == '__main__': raise SystemExit(main())

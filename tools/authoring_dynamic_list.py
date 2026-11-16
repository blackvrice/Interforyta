"""Independent logical oracle and domain header for a bounded dynamic list task."""
import argparse
import copy
import json
from pathlib import Path

import authoring_prototypes as base
from fixture_codegen import cpp_string
import run_experiment as runner

PROTOCOL = base.ROOT / 'fixtures/authoring-dynamic-list.json'


def load_protocol():
    data = json.loads(PROTOCOL.read_text(encoding='utf-8'))
    base.require(set(data) == {'schema_version', 'case_id', 'size', 'initial_cards', 'events', 'frames', 'ranking_allowed'}, 'Dynamic protocol fields differ')
    base.require(type(data['schema_version']) is int and data['schema_version'] == 1
                 and data['case_id'] == 'p2-dynamic-list-v1', 'Dynamic list version differs')
    base.require(base.same_typed(data['size'], [1440, 900]) and type(data['frames']) is int
                 and data['frames'] == len(data['events']) == 14 and data['ranking_allowed'] is False, 'Dynamic list contract differs')
    base.require([item['event'] for item in data['events']] == ['initial', 'increment_projects', 'insert_latency', 'reverse',
        'increment_latency', 'remove_latency', 'removed_handle_rejected', 'reinsert_latency', 'remounted_handle_rejected',
        'increment_reinserted_latency', 'clear', 'reinsert_projects', 'cleared_handle_rejected', 'increment_reinserted_projects'], 'Dynamic events differ')
    for card in data['initial_cards']:
        base.require(set(card) == {'id', 'title', 'value'} and type(card['id']) is str and card['id']
                     and type(card['title']) is str and type(card['value']) is int and 0 <= card['value'] <= 2147483646, 'Dynamic card differs')
    base.require(len(data['initial_cards']) == 3 and len({card['id'] for card in data['initial_cards']}) == 3, 'Dynamic initial cards differ')
    for event in data['events']:
        op = event['op']
        required = {'event', 'op'} | ({'key', 'title', 'value', 'index'} if op == 'insert' else {'key'} if op in ('click', 'erase', 'reject_saved') else set())
        base.require(op in ('none', 'click', 'insert', 'reverse', 'erase', 'reject_saved', 'clear') and set(event) in (required, required | {'save'}), 'Dynamic event fields differ')
        for field in ('key', 'title', 'save'):
            if field in event: base.require(type(event[field]) is str and event[field], 'Dynamic event string differs')
        if op == 'insert':
            base.require(type(event['value']) is int and 0 <= event['value'] <= 2147483646
                         and type(event['index']) is int and event['index'] >= 0, 'Dynamic insert differs')
    return data


def fixture_hashes():
    return {'fixtures/authoring-dynamic-list.json': runner.sha256(PROTOCOL),
            'fixtures/tokens.json': runner.sha256(base.ROOT / 'fixtures/tokens.json')}


def reference():
    spec = load_protocol(); tokens = json.loads((base.ROOT / 'fixtures/tokens.json').read_text(encoding='utf-8'))
    cards = copy.deepcopy(spec['initial_cards']); frames = []
    for sequence, event in enumerate(spec['events']):
        op = event['op']
        if op == 'click': next(card for card in cards if card['id'] == event['key'])['value'] += 1
        elif op == 'insert':
            base.require(not any(card['id'] == event['key'] for card in cards) and event['index'] <= len(cards), 'Invalid insert')
            cards.insert(event['index'], dict(id=event['key'], title=event['title'], value=event['value']))
        elif op == 'erase': cards.remove(next(card for card in cards if card['id'] == event['key']))
        elif op == 'reverse': cards.reverse()
        elif op == 'clear': cards.clear()
        nodes = [base.node('dynamic.root', 'canvas', [0, 0, *spec['size']]),
                 base.node('dynamic.title', 'label', [24, 24, 1000, 32], 'Dynamic cards')]
        for index, card in enumerate(cards):
            nodes.extend([base.node('dynamic.card.' + card['id'], 'metric', [24, 100 + index * 100, 600, 56],
                                    card['title'] + ': ' + str(card['value']), card['value']),
                          base.node('dynamic.increment.' + card['id'], 'button', [660, 100 + index * 100, 140, 32], 'Increment')])
        frames.append(base.frame('dashboard', sequence, event['event'], *spec['size'], True, nodes, tokens))
    return dict(schema_version=1, case_id=base.CASE, artifact_kind='contract-reference', candidate=None,
                fixture_sha256=fixture_hashes(), frames=frames)


def validate_recording(data, candidate):
    base.require(candidate in base.CANDIDATES, 'Unknown dynamic candidate')
    expected = reference(); expected.update(artifact_kind='candidate-recording', candidate=candidate)
    base.require(base.same_typed(data, expected), 'Dynamic recording differs')
    return dict(schema_version=1, case_id=load_protocol()['case_id'], artifact_kind='dynamic-list-recording-validation',
                status='passed', candidate=candidate, verified_frames=14, fixture_sha256=expected['fixture_sha256'],
                recording_contract_verified=True, candidate_execution_verified=False, gpu_verified=False, ranking_allowed=False, architecture_selected=False)


def validate_execution(execution, candidate, variant):
    base.require(candidate in base.CANDIDATES and (candidate != 'hybrid-cpp-style' or variant is None), 'Dynamic candidate/variant differs')
    mode = 'cpp-builder' if candidate == 'cpp-builder' else 'hybrid-cpp-style' if candidate == 'hybrid-cpp-style' else variant or 'ast-interpreter'
    expected = dict(mode=mode, frontend_calls=1 if mode == 'ast-interpreter' else 0,
                    interpreted_frames=14 if mode == 'ast-interpreter' else 0, compiled_frames=14 if mode == 'cpp-aot' else 0,
                    frames=14, stale_rejections=3, identity_checks=3, teardown_rejections=2, invalid_mutations_rejected=2,
                    bound_override_rejected=1, created=None, destroyed=None, live=None)
    if mode == 'cpp-builder': expected.update(created=14, destroyed=14, live=0)
    if mode == 'hybrid-cpp-style': expected.update(style_revision=1, style_load_attempts=1, style_load_successes=1)
    base.require(mode in ('cpp-builder', 'cpp-aot', 'ast-interpreter', 'hybrid-cpp-style') and base.same_typed(execution, expected), 'Dynamic execution counters differ')


def generate():
    spec = load_protocol()
    lines = ['// Domain data and events only; no expected frames.', '#pragma once', '#include "recording.hpp"',
             'namespace dynamic_input {', 'struct Card {std::string id,title; int value;};',
             'inline std::vector<Card> cards() {return {']
    for card in spec['initial_cards']: lines.append('{' + cpp_string(card['id']) + ',' + cpp_string(card['title']) + ',' + str(card['value']) + '},')
    lines += ['};}', 'struct Event {std::string event,op,key,title,save; int value,index;};', 'inline std::vector<Event> events() {return {']
    for event in spec['events']:
        strings = ','.join(cpp_string(event.get(key, '')) for key in ('event', 'op', 'key', 'title', 'save'))
        lines.append('{' + strings + ',' + str(event.get('value', 0)) + ',' + str(event.get('index', 0)) + '},')
    lines += ['};}', 'inline const std::map<std::string,std::string> fixture_sha256 = {']
    for key, value in fixture_hashes().items(): lines.append('{' + cpp_string(key) + ',' + cpp_string(value) + '},')
    lines += ['};', '}']
    return '\n'.join(lines) + '\n'


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__); parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args(); content = generate(); args.output.parent.mkdir(parents=True, exist_ok=True)
    if not args.output.exists() or args.output.read_text(encoding='utf-8') != content:
        args.output.write_text(content, encoding='utf-8', newline='\n')

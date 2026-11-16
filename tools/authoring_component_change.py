"""Oracle for the registered functional component change; does not claim productivity or native execution."""
import copy
import json
from pathlib import Path

import authoring_prototypes as baseline
import run_experiment as runner

PROTOCOL = baseline.ROOT / 'fixtures/authoring-component-change.json'


def load_protocol():
    data = json.loads(PROTOCOL.read_text(encoding='utf-8'))
    expected = dict(schema_version=1, case_id='p2-component-change-v1',
        additional_card=dict(id='latency', title='Latency', initial_value=24, updated_value=42), gap=20, wide_columns=4, narrow_columns=2,
        label_separator=' = ', update_button=dict(id='dashboard.update-latency', text='Update latency', bounds=[24, 500, 180, 32]),
        events=['loading_to_ready', 'update_latency', 'update_projects', 'reverse_cards', 'resize_800', 'switch_light', 'connection_error', 'retry'],
        frames=18, ranking_allowed=False)
    baseline.require(baseline.same_typed(data, expected), 'Component change protocol differs')
    return data


def reference():
    task = load_protocol()
    spec, cases, hashes = baseline.load_inputs()
    hashes['fixtures/authoring-component-change.json'] = runner.sha256(PROTOCOL)
    source, layout, tokens = cases['dashboard'], spec['dashboard'], cases['tokens']
    width, height = source['size']; margin = layout['margin']; state = 'loading'; dark = True
    cards = [dict(id=key, **copy.deepcopy(card)) for key, card in zip(layout['card_ids'], source['cards'], strict=True)]
    extra = task['additional_card']; cards.append(dict(id=extra['id'], title=extra['title'], value=extra['initial_value']))
    frames = baseline.settings_frames(spec, cases)
    for sequence, event in enumerate(['initial', *task['events']]):
        if event in ('loading_to_ready', 'retry'): state = 'ready'
        elif event == 'update_latency': next(card for card in cards if card['id'] == extra['id'])['value'] = extra['updated_value']
        elif event == 'update_projects': next(card for card in cards if card['id'] == 'projects')['value'] += 1
        elif event == 'reverse_cards': cards.reverse()
        elif event == 'resize_800': width = layout['narrow_width']
        elif event == 'switch_light': dark = False
        elif event == 'connection_error': state = 'error'
        nodes = [baseline.node('dashboard.root', 'canvas', [0, 0, width, height], value=dark),
                 baseline.node('dashboard.status', 'label', [margin, 24, width - margin * 2, 32], state.title(), state)]
        if state == 'ready':
            columns = task['wide_columns'] if width >= source['responsive_breakpoint'] else task['narrow_columns']
            card_width = (width - margin * 2 - (columns - 1) * task['gap']) // columns
            for index, card in enumerate(cards):
                bounds = [margin + index % columns * (card_width + task['gap']),
                          layout['card_top'] + index // columns * (layout['card_height'] + task['gap']), card_width, layout['card_height']]
                nodes.append(baseline.node('dashboard.card.' + card['id'], 'metric', bounds,
                                           card['title'] + task['label_separator'] + str(card['value']), card['value']))
            button = task['update_button']; nodes.append(baseline.node(button['id'], 'button', button['bounds'], button['text']))
        elif state == 'error':
            nodes.extend([baseline.node('dashboard.error', 'error', [margin, 100, width - margin * 2, 32], source['error']),
                          baseline.node('dashboard.retry', 'button', [margin, 156, 160, 32], 'Retry')])
        frames.append(baseline.frame('dashboard', sequence, event, width, height, dark, nodes, tokens))
    return dict(schema_version=1, case_id=baseline.CASE, artifact_kind='contract-reference', candidate=None, fixture_sha256=hashes, frames=frames)


def validate_recording(data, candidate):
    baseline.require(candidate in baseline.CANDIDATES, 'Unknown component-change candidate')
    expected = reference(); expected.update(artifact_kind='candidate-recording', candidate=candidate)
    baseline.require(type(data) is dict and data.keys() == expected.keys(), 'Component change recording fields differ')
    for key in expected:
        baseline.require(baseline.same_typed(data[key], expected[key]), f'Component change {key} differs')
    return dict(schema_version=1, case_id=load_protocol()['case_id'], artifact_kind='component-change-recording-validation',
                status='passed', candidate=candidate, verified_frames=18, fixture_sha256=expected['fixture_sha256'],
                recording_contract_verified=True, candidate_execution_verified=False, gpu_verified=False, ranking_allowed=False, architecture_selected=False)

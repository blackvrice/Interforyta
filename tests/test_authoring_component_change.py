import copy
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import authoring_component_change as change
import authoring_prototypes as baseline


def recording(candidate='cpp-builder'):
    data = change.reference()
    data.update(candidate=candidate, artifact_kind='candidate-recording')
    return data


class ChangeTests(unittest.TestCase):
    def test_registered_change_has_four_cards_and_real_update_event(self):
        data = recording()
        self.assertEqual(len(data['frames']), 18)
        frames = {frame['event']: frame for frame in data['frames'] if frame['workload'] == 'dashboard'}
        for event, value in (('loading_to_ready', 24), ('update_latency', 42), ('reverse_cards', 42), ('retry', 42)):
            cards = [node for node in frames[event]['nodes'] if node['role'] == 'metric']
            self.assertEqual(len(cards), 4)
            latency = next(node for node in cards if node['id'] == 'dashboard.card.latency')
            self.assertEqual(latency['value'], value)
            self.assertEqual(latency['text'], f'Latency = {value}')
            self.assertTrue(any(node['id'] == 'dashboard.update-latency' for node in frames[event]['nodes']))
        self.assertFalse(any(node['role'] == 'metric' or node['id'] == 'dashboard.update-latency'
                             for node in frames['connection_error']['nodes']))

    def test_settings_stays_identical_and_grid_changes_to_two_columns(self):
        data = recording()
        self.assertEqual(data['frames'][:9], baseline.reference()['frames'][:9])
        narrow = next(frame for frame in data['frames'] if frame['event'] == 'resize_800')
        cards = [node for node in narrow['nodes'] if node['role'] == 'metric']
        self.assertEqual([node['bounds'] for node in cards], [[24, 100, 366, 80], [410, 100, 366, 80],
                                                            [24, 200, 366, 80], [410, 200, 366, 80]])

    def test_both_candidates_pass_but_oracle_alone_does_not_claim_execution(self):
        for candidate in baseline.CANDIDATES:
            result = change.validate_recording(recording(candidate), candidate)
            self.assertEqual(result['verified_frames'], 18)
            self.assertFalse(result['candidate_execution_verified'])
            self.assertFalse(result['ranking_allowed'])

    def test_old_baseline_missing_frame_or_protocol_hash_is_rejected(self):
        for kind in ('baseline', 'frame', 'hash'):
            data = recording()
            if kind == 'baseline':
                data = baseline.reference(); data.update(candidate='cpp-builder', artifact_kind='candidate-recording')
            elif kind == 'frame': data['frames'].pop()
            else: del data['fixture_sha256']['fixtures/authoring-component-change.json']
            with self.subTest(kind=kind), self.assertRaises(ValueError): change.validate_recording(data, 'cpp-builder')

    def test_stale_component_value_label_layout_or_missing_instance_is_rejected(self):
        for kind in ('value', 'text', 'bounds', 'missing'):
            data = recording()
            frame = next(frame for frame in data['frames'] if frame['event'] == 'update_latency')
            node = next(node for node in frame['nodes'] if node['id'] == 'dashboard.card.latency')
            if kind == 'value': node['value'] = 24
            elif kind == 'text': node['text'] = 'Latency: 42'
            elif kind == 'bounds': node['bounds'][0] = 24
            else: frame['nodes'].remove(node)
            with self.subTest(kind=kind), self.assertRaises(ValueError): change.validate_recording(data, 'cpp-builder')

    def test_types_and_protocol_drift_are_rejected(self):
        data = recording(); data['frames'][0]['sequence'] = False
        with self.assertRaises(ValueError): change.validate_recording(data, 'cpp-builder')
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / 'task.json'; task = copy.deepcopy(change.load_protocol()); task['gap'] = True
            path.write_text(json.dumps(task), encoding='utf-8')
            with mock.patch.object(change, 'PROTOCOL', path), self.assertRaises(ValueError): change.load_protocol()


if __name__ == '__main__': unittest.main()

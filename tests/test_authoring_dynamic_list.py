import copy
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import authoring_dynamic_list as dynamic


def recording():
    data = dynamic.reference(); data.update(candidate='cpp-builder', artifact_kind='candidate-recording'); return data


def cards(frame): return [node for node in frame['nodes'] if node['role'] == 'metric']


class DynamicTests(unittest.TestCase):
    def test_all_structural_events_have_expected_instance_counts(self):
        data = recording()
        self.assertEqual([len(cards(frame)) for frame in data['frames']], [3, 3, 4, 4, 4, 3, 3, 4, 4, 4, 0, 1, 1, 1])
        self.assertEqual([node['id'] for node in cards(data['frames'][3])],
                         ['dynamic.card.completed', 'dynamic.card.active-jobs', 'dynamic.card.latency', 'dynamic.card.projects'])

    def test_existing_values_follow_ids_and_reinserted_values_reset(self):
        data = recording(); indexed = {frame['event']: {node['id']: node for node in cards(frame)} for frame in data['frames']}
        self.assertEqual(indexed['reverse']['dynamic.card.projects']['value'], 13)
        self.assertEqual(indexed['increment_latency']['dynamic.card.latency']['value'], 25)
        self.assertEqual(indexed['reinsert_latency']['dynamic.card.latency']['text'], 'Latency restored: 7')
        self.assertEqual(indexed['increment_reinserted_latency']['dynamic.card.latency']['value'], 8)
        self.assertEqual(indexed['reinsert_projects']['dynamic.card.projects']['value'], 2)
        self.assertEqual(indexed['increment_reinserted_projects']['dynamic.card.projects']['value'], 3)

    def test_rejected_old_callbacks_preserve_nodes_and_paint(self):
        frames = recording()['frames']
        for before, after in ((5, 6), (7, 8), (11, 12)):
            self.assertEqual(frames[before]['nodes'], frames[after]['nodes'])
            self.assertEqual(frames[before]['paint'], frames[after]['paint'])

    def test_recording_oracle_does_not_claim_execution(self):
        result = dynamic.validate_recording(recording(), 'cpp-builder')
        self.assertEqual(result['verified_frames'], 14)
        self.assertFalse(result['candidate_execution_verified']); self.assertFalse(result['ranking_allowed'])

    def test_incorrect_state_identity_label_order_and_geometry_are_rejected(self):
        for mutation in ('value', 'text', 'order', 'bounds', 'missing'):
            data = recording(); frame = data['frames'][7]; node = cards(frame)[0]
            if mutation == 'value': node['value'] = 25
            elif mutation == 'text': node['text'] = 'Latency: 25'
            elif mutation == 'order': frame['nodes'].reverse()
            elif mutation == 'bounds': node['bounds'][1] += 100
            else: frame['nodes'].remove(node)
            with self.subTest(mutation=mutation), self.assertRaises(ValueError): dynamic.validate_recording(data, 'cpp-builder')

    def test_missing_frame_hash_and_bool_integer_drift_are_rejected(self):
        for kind in ('frame', 'hash', 'bool'):
            data = recording()
            if kind == 'frame': data['frames'].pop()
            elif kind == 'hash': data['fixture_sha256'].clear()
            else: data['frames'][0]['sequence'] = False
            with self.subTest(kind=kind), self.assertRaises(ValueError): dynamic.validate_recording(data, 'cpp-builder')

    def test_domain_generation_contains_events_and_no_expected_nodes(self):
        header = dynamic.generate()
        self.assertIn(dynamic.cpp_string('reinsert_latency'), header); self.assertIn('fixture_sha256', header)
        self.assertNotIn('pc::Frame', header); self.assertNotIn('pc::Node', header)
        self.assertNotIn(dynamic.cpp_string('fill_rect'), header)
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / 'protocol.json'; data = copy.deepcopy(dynamic.load_protocol()); data['events'][2]['index'] = True
            path.write_text(json.dumps(data), encoding='utf-8')
            with mock.patch.object(dynamic, 'PROTOCOL', path), self.assertRaises(ValueError): dynamic.load_protocol()

    def test_missing_lifecycle_checks_cannot_be_approved_by_valid_json_frames(self):
        execution = dict(mode='cpp-aot', frontend_calls=0, interpreted_frames=0, compiled_frames=14, frames=14,
                         stale_rejections=3, identity_checks=3, teardown_rejections=2, invalid_mutations_rejected=2,
                         bound_override_rejected=1, created=None, destroyed=None, live=None)
        dynamic.validate_execution(execution, 'declarative-dsl', 'cpp-aot')
        for field, value in (('stale_rejections', 0), ('bound_override_rejected', True), ('frontend_calls', 1), ('created', 0)):
            changed = {**execution, field: value}
            with self.subTest(field=field), self.assertRaises(ValueError): dynamic.validate_execution(changed, 'declarative-dsl', 'cpp-aot')
        hybrid = {**execution, 'mode':'hybrid-cpp-style', 'compiled_frames':0, 'style_revision':1, 'style_load_attempts':1, 'style_load_successes':1}
        dynamic.validate_execution(hybrid,'hybrid-cpp-style',None)
        for field,value in (('style_revision',2),('style_load_attempts',0),('compiled_frames',14),('mode','cpp-aot')):
            with self.subTest(field=field), self.assertRaises(ValueError): dynamic.validate_execution({**hybrid,field:value},'hybrid-cpp-style',None)
        with self.assertRaises(ValueError): dynamic.validate_execution(hybrid,'hybrid-cpp-style','cpp-aot')


if __name__ == '__main__': unittest.main()

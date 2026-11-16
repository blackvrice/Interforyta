import copy
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest import mock
ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import verify_dsl_scope_boundary as boundary


class BoundaryTests(unittest.TestCase):
    def test_all_selectors_share_nested_output_and_explicit_default_selection(self):
        for mode in ('ast-interpreter', 'cpp-aot'):
            for selector in ('copy', 'shared', 'default'):
                data = boundary.expected_record(mode, selector)
                self.assertEqual(boundary.validate_record(data, mode, selector)['verified_frames'], 12)
        self.assertEqual(boundary.expected_record('cpp-aot', 'default')['policy'], 'shared-environment')
        self.assertEqual(boundary.expected_record('cpp-aot', 'default', 'copy-environment')['policy'], 'copy-environment')

    def test_empty_refill_and_both_collections_have_expected_node_counts(self):
        frames = {step['event']: step['frame'] for step in boundary.expected_steps() if step['status'] == 'frame'}
        self.assertEqual(len(frames['initial']['nodes']), 9)
        self.assertEqual(len(frames['empty_items']['nodes']), 1)
        self.assertEqual(len(frames['empty_groups']['nodes']), 1)
        self.assertEqual(len(frames['refill_groups']['nodes']), 5)
        self.assertEqual(frames['repair_viewport']['nodes'][1]['text'], 'Gamma / Three: 34')

    def test_error_positions_are_original_source_and_nested_call_chain(self):
        for event, code in (('overflow', 'E_RANGE'), ('duplicate', 'E_ID')):
            diagnostic = boundary.diagnostic(event)
            self.assertEqual(diagnostic['code'], code); self.assertGreater(diagnostic['line'], 1)
            self.assertEqual([call['name'] for call in diagnostic['calls']], ['Group', 'Cell'])
        self.assertEqual(boundary.diagnostic('bad_viewport')['calls'], [])

    def test_stale_handle_or_damaged_snapshot_claim_is_rejected(self):
        for event, field in (('stale_after_refill', 'handle_rejected'), ('abort_action', 'snapshot_preserved'), ('overflow', 'retained_frame_preserved'), ('teardown', 'handle_rejected')):
            data = boundary.expected_record('cpp-aot', 'shared'); step = next(step for step in data['steps'] if step['event'] == event); step[field] = False
            with self.subTest(event=event), self.assertRaises(ValueError): boundary.validate_record(data, 'cpp-aot', 'shared')

    def test_missing_error_wrong_call_position_or_missing_frame_is_rejected(self):
        for kind in ('error', 'position', 'frame'):
            data = boundary.expected_record('ast-interpreter', 'copy')
            if kind == 'error': data['steps'].pop(10)
            elif kind == 'position': data['steps'][10]['diagnostic']['calls'][0]['column'] += 1
            else: data['steps'][0]['frame']['nodes'].pop()
            with self.subTest(kind=kind), self.assertRaises(ValueError): boundary.validate_record(data, 'ast-interpreter', 'copy')

    def test_default_cannot_be_approved_as_wrong_policy(self):
        data = boundary.expected_record('ast-interpreter', 'default'); data['policy'] = 'copy-environment'
        with self.assertRaises(ValueError): boundary.validate_record(data, 'ast-interpreter', 'default')

    def test_source_hash_counter_and_bool_integer_drift_is_rejected(self):
        for kind in ('hash', 'counter', 'bool'):
            data = boundary.expected_record('cpp-aot', 'default')
            if kind == 'hash': data['source_sha256'] = '0' * 64
            elif kind == 'counter': data['execution_counters']['compiled_frames'] = 15
            else: data['steps'][0]['frame']['sequence'] = False
            with self.subTest(kind=kind), self.assertRaises(ValueError): boundary.validate_record(data, 'cpp-aot', 'default')

    def test_initial_empty_limitation_is_explicit_and_protocol_typed(self):
        self.assertEqual(boundary.load_protocol()['initial_empty_collection'], 'requires-explicit-schema-not-supported')
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / 'spec.json'; data = copy.deepcopy(boundary.load_protocol()); data['frames'] = True
            path.write_text(json.dumps(data), encoding='utf-8')
            with mock.patch.object(boundary, 'PROTOCOL', path), self.assertRaises(ValueError): boundary.load_protocol()


if __name__ == '__main__': unittest.main()

import copy
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest import mock
ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import verify_dsl_explicit_schema as schema


class SchemaTests(unittest.TestCase):
    def test_all_selectors_and_modes_have_empty_initial_state(self):
        for mode in ('ast-interpreter', 'cpp-aot'):
            for selector in ('copy', 'shared', 'default'):
                data = schema.expected_record(mode, selector)
                self.assertEqual(len(data['steps'][0]['frame']['nodes']), 1)
                self.assertEqual(schema.validate_record(data, mode, selector)['verified_frames'], 11)

    def test_population_clear_reload_and_new_ids_are_reflected(self):
        frames = {step['event']: step['frame'] for step in schema.expected_steps() if step['status'] == 'frame'}
        self.assertEqual(len(frames['load_tags']['nodes']), 6)
        self.assertEqual(frames['post_reject_click']['nodes'][1]['text'], 'Alpha: 3')
        self.assertEqual(len(frames['clear_entries']['nodes']), 2)
        self.assertEqual(frames['increment_gamma']['nodes'][1]['text'], 'Gamma: 10')
        self.assertEqual(len(frames['empty_again']['nodes']), 1)

    def test_eight_error_paths_and_rollbacks_are_required(self):
        errors = [step for step in schema.expected_steps() if step['status'] == 'rejected-update']
        self.assertEqual(len(errors), 8)
        self.assertTrue(all(step['model_preserved'] and step['snapshot_preserved'] for step in errors))
        self.assertIn('collections.entries[0].value', errors[0]['diagnostic']['message'])

    def test_old_inference_only_or_nonempty_initial_claim_is_rejected(self):
        data = schema.expected_record('cpp-aot', 'default'); data['initially_empty'] = False
        with self.assertRaises(ValueError): schema.validate_record(data, 'cpp-aot', 'default')
        data = schema.expected_record('cpp-aot', 'default'); data['steps'][0]['frame']['nodes'].append(copy.deepcopy(data['steps'][1]['frame']['nodes'][1]))
        with self.assertRaises(ValueError): schema.validate_record(data, 'cpp-aot', 'default')

    def test_damaged_data_diagnostic_or_snapshot_protection_is_rejected(self):
        for kind in ('path', 'rollback', 'frame', 'missing'):
            data = schema.expected_record('ast-interpreter', 'shared')
            if kind == 'path': data['steps'][4]['diagnostic']['message'] = 'wrong field'
            elif kind == 'rollback': data['steps'][4]['snapshot_preserved'] = False
            elif kind == 'frame': data['steps'][5]['frame']['nodes'][1]['value'] = 99
            else: data['steps'].pop(4)
            with self.subTest(kind=kind), self.assertRaises(ValueError): schema.validate_record(data, 'ast-interpreter', 'shared')

    def test_schema_ownership_and_stale_handle_are_not_optional(self):
        data = schema.expected_record('cpp-aot', 'copy'); data['declaration_owned'] = False
        with self.assertRaises(ValueError): schema.validate_record(data, 'cpp-aot', 'copy')
        data = schema.expected_record('cpp-aot', 'copy'); data['steps'][14]['handle_rejected'] = False
        with self.assertRaises(ValueError): schema.validate_record(data, 'cpp-aot', 'copy')

    def test_counter_hash_policy_and_bool_integer_drift_are_rejected(self):
        for kind in ('counter', 'hash', 'policy', 'bool'):
            data = schema.expected_record('cpp-aot', 'default')
            if kind == 'counter': data['execution_counters']['frontend_calls'] = 1
            elif kind == 'hash': data['source_sha256'] = '0' * 64
            elif kind == 'policy': data['policy'] = 'copy-environment'
            else: data['steps'][0]['frame']['sequence'] = False
            with self.subTest(kind=kind), self.assertRaises(ValueError): schema.validate_record(data, 'cpp-aot', 'default')

    def test_protocol_records_legacy_inference_and_explicit_support_separately(self):
        data = schema.load_protocol(); self.assertEqual(data['explicit_initial_empty'], 'supported'); self.assertEqual(data['inference_only_initial_empty'], 'rejected')
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / 'spec.json'; data['rejected_updates'] = True; path.write_text(json.dumps(data), encoding='utf-8')
            with mock.patch.object(schema, 'PROTOCOL', path), self.assertRaises(ValueError): schema.load_protocol()


if __name__ == '__main__': unittest.main()

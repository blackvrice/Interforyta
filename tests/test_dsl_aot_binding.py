import copy
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest import mock
ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import verify_dsl_aot_binding as binding


class BindingTests(unittest.TestCase):
    def test_all_policies_validate_same_successful_frames(self):
        for selector in ('copy', 'shared', 'default'):
            data = binding.expected_record(selector)
            self.assertEqual(binding.validate_record(data, selector)['verified_frames'], 4)

    def test_empty_record_declarations_reject_before_any_rendering(self):
        data = binding.expected_record('default')
        self.assertEqual(len(data['rejections']), 16)
        self.assertTrue(all(item['renderer_calls'] == 0 for item in data['rejections']))
        self.assertEqual(data['rejections'][0]['message'], 'compiled declaration mismatch at collections.entries.value: expected int')

    def test_missing_filename_does_not_invent_a_source_location(self):
        rejection = next(item for item in binding.expected_record('copy')['rejections'] if item['case'] == 'empty_file')
        self.assertEqual(rejection['file'], '')
        self.assertIn('metadata.file', rejection['message'])

    def test_wrong_schema_or_missing_action_cannot_be_approved(self):
        for kind in ('schema', 'action', 'calls'):
            data = binding.expected_record('default')
            if kind == 'schema': data['rejections'][0]['message'] = 'accepted'
            elif kind == 'action': data['rejections'].pop(8)
            else: data['rejections'][0]['renderer_calls'] = 1
            with self.subTest(kind=kind), self.assertRaises(ValueError): binding.validate_record(data, 'default')

    def test_native_counters_policy_and_frame_types_are_verified(self):
        for kind in ('frontend', 'policy', 'value', 'bool'):
            data = binding.expected_record('default')
            if kind == 'frontend': data['frontend_calls'] = 1
            elif kind == 'policy': data['policy'] = 'copy-environment'
            elif kind == 'value': data['frames'][2]['nodes'][1]['value'] = 1
            else: data['frames'][0]['sequence'] = False
            with self.subTest(kind=kind), self.assertRaises(ValueError): binding.validate_record(data, 'default')

    def test_ownership_unused_actions_and_teardown_are_required(self):
        for field in ('declaration_owned', 'unused_actions_allowed', 'teardown_handle_rejected'):
            data = binding.expected_record('copy'); data[field] = False
            with self.subTest(field=field), self.assertRaises(ValueError): binding.validate_record(data, 'copy')

    def test_default_selection_is_explicit_and_missing_metadata_is_rejected(self):
        data = binding.expected_record('default', 'copy-environment')
        binding.validate_record(data, 'default', 'copy-environment')
        with self.assertRaises(ValueError): binding.validate_record(data, 'default')
        data = binding.expected_record('copy'); del data['metadata_version']
        with self.assertRaises(ValueError): binding.validate_record(data, 'copy')

    def test_protocol_is_frozen_and_typed(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / 'spec.json'; data = copy.deepcopy(binding.load_protocol()); data['frames'] = True
            path.write_text(json.dumps(data), encoding='utf-8')
            with mock.patch.object(binding, 'PROTOCOL', path), self.assertRaises(ValueError): binding.load_protocol()


if __name__ == '__main__': unittest.main()

import contextlib
import copy
import io
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import verify_dsl_aot_regeneration as regeneration


class RegenerationTests(unittest.TestCase):
    def test_metadata_changes_are_checked_even_while_tags_remain_empty(self):
        baseline = regeneration.expected_record()
        typed = regeneration.expected_record('typed')
        expanded = regeneration.expected_record('expanded')
        self.assertEqual(baseline['frames'], typed['frames'])
        self.assertEqual(typed['frames'], expanded['frames'])
        for schema, record in (('baseline', baseline), ('typed', typed), ('expanded', expanded)):
            regeneration.validate_record(record, schema)
        with self.assertRaises(ValueError): regeneration.validate_record(baseline, 'typed')
        with self.assertRaises(ValueError): regeneration.validate_record(typed, 'expanded')

    def test_action_name_and_argument_type_are_required_despite_same_rendered_frame(self):
        string = regeneration.expected_record('expanded', 'string')
        null = regeneration.expected_record('expanded', 'null')
        renamed = regeneration.expected_record('expanded', 'renamed')
        self.assertEqual(string['frames'], renamed['frames'])
        regeneration.validate_record(renamed, 'expanded', 'renamed')
        with self.assertRaises(ValueError): regeneration.validate_record(string, 'expanded', 'null')
        with self.assertRaises(ValueError): regeneration.validate_record(null, 'expanded', 'renamed')

    def test_native_frames_counters_policy_and_types_are_strict(self):
        for field in ('frame', 'frontend', 'compiled', 'policy', 'teardown', 'bool'):
            record = regeneration.expected_record()
            if field == 'frame': record['frames'][2]['nodes'][1]['value'] = 1
            elif field == 'frontend': record['frontend_calls'] = 1
            elif field == 'compiled': record['compiled_frames'] = 2
            elif field == 'policy': record['policy'] = 'copy-environment'
            elif field == 'teardown': record['teardown_handle_rejected'] = False
            else: record['metadata']['version'] = True
            with self.subTest(field=field), self.assertRaises(ValueError): regeneration.validate_record(record)
        regeneration.validate_record(regeneration.expected_record(policy='copy-environment'), policy='copy-environment')

    def test_frozen_protocol_rejects_boolean_count_and_reordered_stages(self):
        for field in ('count', 'order'):
            data = copy.deepcopy(regeneration.load_protocol())
            if field == 'count': data['expected_builds'] = True
            else: data['stages'].reverse()
            with tempfile.TemporaryDirectory() as directory:
                path = Path(directory) / 'protocol.json'; path.write_text(json.dumps(data), encoding='utf-8')
                with mock.patch.object(regeneration, 'PROTOCOL', path), self.assertRaises(ValueError): regeneration.load_protocol()

    def test_mutation_sequence_restores_inputs_and_retries_unchanged_failure(self):
        domain = (ROOT / regeneration.DOMAIN).read_text(encoding='utf-8')
        source = (ROOT / regeneration.DSL).read_text(encoding='utf-8')
        stages = regeneration.mutations(domain, source)
        self.assertEqual([stage['name'] for stage in stages], regeneration.load_protocol()['stages'])
        self.assertEqual(stages[-1]['domain'], domain); self.assertEqual(stages[-1]['source'], source)
        self.assertEqual(stages[8]['domain'], stages[9]['domain']); self.assertEqual(stages[8]['source'], stages[9]['source'])
        self.assertNotIn('argument:', stages[6]['source'])
        with self.assertRaises(ValueError): regeneration.mutations(domain + domain, source)

    def states(self):
        return {key: None if key == 'embedded_source' else dict(sha256='old', mtime_ns=1, bytes=10)
                for key in ('object', 'executable', 'generator', 'generator_object', 'domain_input', 'generated_header', 'source_map',
                            'generation_stamp', 'embedded_source')}

    def test_no_op_rejects_unnecessary_native_or_map_rebuild(self):
        before = self.states(); receipt = dict(status='passed', exit_code=0)
        regeneration.validate_transition('no-op', before, before, receipt)
        for key in ('object', 'generator_object', 'source_map', 'generation_stamp'):
            after = copy.deepcopy(before); after[key]['mtime_ns'] = 2
            with self.subTest(key=key), self.assertRaises(ValueError): regeneration.validate_transition('no-op', before, after, receipt)

    def test_expected_failure_requires_real_diagnostic_and_last_valid_outputs(self):
        before = self.states(); receipt = dict(status='failed', exit_code=1, stdout='empty_schema.gui:12:9: E_TYPE: control/action argument mismatch', stderr='')
        rebuilt = copy.deepcopy(before)
        for key in ('generator', 'generator_object'): rebuilt[key]['mtime_ns'] = 2
        regeneration.validate_transition('action-type-error', before, rebuilt, receipt)
        for key in ('generated_header', 'source_map', 'object', 'executable'):
            after = copy.deepcopy(rebuilt); after[key]['sha256'] = 'corrupt'
            with self.subTest(key=key), self.assertRaises(ValueError): regeneration.validate_transition('action-type-error', before, after, receipt)
        receipt['stdout'] = 'build tool failed'
        with self.assertRaises(ValueError): regeneration.validate_transition('action-type-error', before, before, receipt)

    def test_successful_schema_change_requires_frontend_and_native_metadata_refresh(self):
        before = self.states(); after = copy.deepcopy(before)
        for key in ('object', 'executable', 'generator', 'generator_object', 'generated_header', 'source_map', 'generation_stamp'):
            after[key] = dict(sha256='new', mtime_ns=2, bytes=11)
        receipt = dict(status='passed', exit_code=0)
        regeneration.validate_transition('schema-type', before, after, receipt)
        for key in ('generator_object', 'generated_header', 'object'):
            stale = copy.deepcopy(after); stale[key] = before[key]
            with self.subTest(key=key), self.assertRaises(ValueError): regeneration.validate_transition('schema-type', before, stale, receipt)

    def test_workspace_outside_out_is_rejected_without_building(self):
        with tempfile.TemporaryDirectory() as directory, contextlib.redirect_stderr(io.StringIO()):
            output = Path(directory) / 'evidence'
            with mock.patch.object(regeneration, 'verify') as verify:
                self.assertEqual(regeneration.main(['--workspace', str(Path(directory) / 'source'), '--output', str(output)]), 1)
                verify.assert_not_called(); self.assertFalse(output.exists())

    def test_check_does_not_overwrite_existing_evidence(self):
        with tempfile.TemporaryDirectory() as directory, contextlib.redirect_stderr(io.StringIO()):
            output = Path(directory); keep = output / 'summary.json'; keep.write_bytes(b'keep')
            with mock.patch.object(regeneration, 'record_probe') as record:
                self.assertEqual(regeneration.main(['--check', '--build', str(ROOT / 'out'), '--output', str(output)]), 1)
                record.assert_not_called(); self.assertEqual(keep.read_bytes(), b'keep')


if __name__ == '__main__': unittest.main()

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
import authoring_local_state as local


class LocalStateTests(unittest.TestCase):
    def test_all_paths_have_identical_props_state_and_frames(self):
        steps = local.reference_steps()
        for mode in local.MODES:
            record = local.expected_record(mode)
            self.assertEqual(record['steps'], steps)
            self.assertEqual(local.validate_record(record, mode)['verified_frames'], 21)

    def test_scopes_are_isolated_and_prop_changes_retain_counts(self):
        steps = {step['event']: step for step in local.reference_steps()}
        self.assertEqual([cell['count'] for cell in steps['increment_left_alpha']['instances']], [1, 0, 0, 0])
        renamed = steps['rename_alpha']
        self.assertEqual([cell['count'] for cell in renamed['instances']], [0, 2, 0, 1])
        self.assertTrue(all(set(prop) == {'id', 'title'} for prop in renamed['props']))
        self.assertEqual(steps['reverse']['instances'], steps['rename_alpha']['instances'])

    def test_reset_and_remount_allocate_new_generations(self):
        steps = {step['event']: step for step in local.reference_steps()}
        self.assertEqual([cell['generation'] for cell in steps['reset_left_alpha']['instances']], [2, 5, 4, 3])
        self.assertEqual([cell['generation'] for cell in steps['insert_beta']['instances']], [6, 5, 7, 3])
        final = steps['final_clear']
        self.assertEqual((final['created'], final['released'], final['live']), (9, 9, 0))

    def test_stale_state_index_identity_and_cross_scope_alias_are_rejected(self):
        for kind in ('count', 'generation', 'scope', 'key'):
            record = local.expected_record('builder'); cell = record['steps'][4]['instances'][0]
            cell[kind] = {'count': 2, 'generation': 1, 'scope': 'right', 'key': 'alpha'}[kind]
            with self.subTest(kind=kind), self.assertRaises(ValueError): local.validate_record(record, 'builder')

    def test_native_counters_mode_policy_and_bool_types_are_required(self):
        for field, value in (('frontend_calls', 0), ('interpreted_frames', 20), ('compiled_frames', 1), ('policy', 'shared-environment'), ('stale_rejections', True)):
            record = local.expected_record('ast-copy'); record[field] = value
            with self.subTest(field=field), self.assertRaises(ValueError): local.validate_record(record, 'ast-copy')
        with self.assertRaises(ValueError): local.validate_record(local.expected_record('aot-copy'), 'aot-shared')

    def test_rollback_release_and_retained_frames_are_verified(self):
        for kind in ('props', 'release', 'frame', 'teardown'):
            record = local.expected_record('aot-shared')
            if kind == 'props': record['steps'][18]['props'][0]['title'] = 'Duplicate'
            elif kind == 'release': record['steps'][-1]['released'] = 7
            elif kind == 'frame': record['steps'][3]['frame']['nodes'][1]['value'] = 0
            else: record['teardown_rejected'] = False
            with self.subTest(kind=kind), self.assertRaises(ValueError): local.validate_record(record, 'aot-shared')

    def test_protocol_rejects_reordered_stages_boolean_index_and_unknown_scope(self):
        for kind in ('order', 'index', 'scope'):
            data = copy.deepcopy(local.load_protocol())
            if kind == 'order': data['events'].reverse()
            elif kind == 'index': data['events'][11]['index'] = True
            else: data['events'][1]['scope'] = 'unknown'
            with tempfile.TemporaryDirectory() as directory:
                path = Path(directory) / 'protocol.json'; path.write_text(json.dumps(data), encoding='utf-8')
                with mock.patch.object(local, 'PROTOCOL', path), self.assertRaises(ValueError): local.load_protocol()

    def test_generated_header_has_only_domain_operations_not_expected_values(self):
        text = local.generate()
        self.assertIn('struct Prop', text); self.assertIn('struct Cell', text)
        self.assertIn(local.cpp_string('reset_left_alpha'), text)
        self.assertNotIn('pc::Frame', text); self.assertNotIn('Alpha: 2', text); self.assertNotIn('expected_steps', text)

    def test_collector_does_not_accept_failed_native_process(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory); (root / 'Release').mkdir(); (root / 'Release/gui_local_state_builder.exe').write_bytes(b'test')
            output = root / 'evidence'; output.mkdir()
            with mock.patch.object(local.runner, 'main', return_value=1), self.assertRaises(ValueError): local.collect(root, output, 'Release')
            self.assertFalse((output / 'builder/recording.json').exists())

    def test_existing_evidence_is_preserved(self):
        with tempfile.TemporaryDirectory() as directory, contextlib.redirect_stderr(io.StringIO()):
            path = Path(directory); (path / 'summary.json').write_bytes(b'keep')
            with mock.patch.object(local, 'collect') as collect:
                self.assertEqual(local.main(['--output', str(path), '--build', str(ROOT / 'out')]), 1)
                collect.assert_not_called(); self.assertEqual((path / 'summary.json').read_bytes(), b'keep')

    def test_hybrid_native_style_counts_and_snapshot_policy_are_strict(self):
        record=local.expected_record('hybrid'); local.validate_record(record,'hybrid')
        for field,value in (('policy','retained'),('native_frames',20),('style_revision',2),('style_load_attempts',0),('style_load_successes',True)):
            data=copy.deepcopy(record); data[field]=value
            with self.subTest(field=field),self.assertRaises(ValueError): local.validate_record(data,'hybrid')
        data=copy.deepcopy(record); del data['native_frames']
        with self.assertRaises(ValueError): local.validate_record(data,'hybrid')

    def test_hybrid_collection_is_explicit_and_legacy_default_is_preserved(self):
        for include in (False,True):
            with tempfile.TemporaryDirectory() as directory, contextlib.redirect_stdout(io.StringIO()):
                output=Path(directory)/'result'
                with mock.patch.object(local,'collect',return_value=dict(status='passed')) as collect:
                    args=['--build',str(ROOT/'out'),'--output',str(output)]
                    if include: args.append('--include-hybrid')
                    self.assertEqual(local.main(args),0)
                    self.assertEqual(collect.call_args.args[-1],include)


if __name__ == '__main__': unittest.main()

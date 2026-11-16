import contextlib
import copy
import io
import json
from pathlib import Path
import re
import sys
import tempfile
import unittest
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import verify_hybrid_style as hybrid
import verify_authoring_candidate as collector
import authoring_component_change as change
import authoring_dynamic_list as dynamic


class HybridTests(unittest.TestCase):
    def test_full_reload_sequence_validates_independent_frames(self):
        directory = ROOT / 'out/example-inputs'; data = hybrid.expected_record(directory)
        self.assertEqual(hybrid.validate_record(data, directory)['verified_frames'], 17)
        self.assertEqual(len([step for step in data['steps'] if step['status'] == 'rejected']), 10)

    def test_reloaded_geometry_and_palette_reach_all_component_instances(self):
        steps = {step['case']: step for step in hybrid.expected_record(ROOT / 'out/inputs')['steps']}
        settings = steps['changed_settings']['frame']; cards = steps['changed_dashboard']['frame']
        self.assertTrue(all(node['bounds'][0] == 32 and node['bounds'][2] == 936 for node in settings['nodes'][1:7]))
        self.assertEqual([node['bounds'][2] for node in cards['nodes'] if node['role'] == 'metric'], [445, 445, 445])
        self.assertEqual(next(paint['color'] for paint in settings['paint'] if paint['op'] == 'fill_rect' and paint['node'] == 'settings.save'), '#a778ed')

    def test_stale_style_geometry_and_color_cannot_be_approved(self):
        directory = ROOT / 'out/inputs'
        for kind in ('bounds', 'color', 'model'):
            data = hybrid.expected_record(directory); frame = next(step['frame'] for step in data['steps'] if step['case'] == 'changed_settings')
            if kind == 'bounds': frame['nodes'][2]['bounds'][0] = 24
            elif kind == 'color': frame['paint'][0]['color'] = '#000000'
            else: frame['nodes'][-1]['value'] = 0
            with self.subTest(kind=kind), self.assertRaises(ValueError): hybrid.validate_record(data, directory)

    def test_failure_preservation_location_and_error_code_are_exact(self):
        directory = ROOT / 'out/inputs'
        for field, value in (('prepared_preserved', False), ('handle_accepted', False), ('code', 'E_OTHER'), ('line', True), ('revision', 2), ('file', 'invented.gstyle')):
            data = hybrid.expected_record(directory); data['steps'][2][field] = value
            with self.subTest(field=field), self.assertRaises(ValueError): hybrid.validate_record(data, directory)

    def test_same_style_and_restored_style_lifetimes_are_required(self):
        directory = ROOT / 'out/inputs'
        for field in ('stale_after_change_rejected', 'stale_after_restore_rejected', 'prepared_requires_refresh', 'same_style_preserved', 'retained_frame_preserved'):
            data = hybrid.expected_record(directory); data[field] = False
            with self.subTest(field=field), self.assertRaises(ValueError): hybrid.validate_record(data, directory)

    def test_reload_counts_and_versioned_protocol_are_strict(self):
        directory = ROOT / 'out/inputs'; data = hybrid.expected_record(directory); data['style_load_attempts'] = 13
        with self.assertRaises(ValueError): hybrid.validate_record(data, directory)
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp) / 'protocol.json'; spec = copy.deepcopy(hybrid.load_protocol()); spec['frames'] = True
            path.write_text(json.dumps(spec), encoding='utf-8')
            with mock.patch.object(hybrid, 'PROTOCOL', path), self.assertRaises(ValueError): hybrid.load_protocol()

    def test_style_payloads_have_no_expected_ui_or_model_values(self):
        files = hybrid.input_files()
        self.assertNotIn('missing_file.gstyle', files)
        self.assertEqual(files['baseline.gstyle'], files['restored.gstyle'])
        for content in files.values():
            self.assertNotIn(b'pc::Frame', content); self.assertNotIn(b'settings.save', content); self.assertNotIn(b'Projects: 12', content)
        with self.assertRaises(ValueError): hybrid.replace_once('a a', 'a', 'b')

    def test_independent_candidate_does_not_import_other_candidate_engines(self):
        directory = ROOT / 'prototypes/hybrid-cpp-style'
        for path in [*directory.glob('*.hpp'), *directory.glob('*.cpp')]:
            text = path.read_text(encoding='utf-8')
            includes = re.findall(r'#include\s+["<]([^">]+)', text)
            self.assertFalse(any('cpp-builder' in name or 'declarative-dsl' in name or 'generated_renderers' in name or 'authoring_source' in name for name in includes), path)

    def test_unsupported_hybrid_tasks_are_rejected_before_execution(self):
        for options in (dict(variant='cpp-aot'), dict(change=True, dynamic=True)):
            with self.subTest(options=options), mock.patch.object(collector.runner, 'main') as run, self.assertRaises(ValueError):
                collector.collect(Path('test.exe'), 'hybrid-cpp-style', Path('out'), **options)
            run.assert_not_called()

    def test_existing_evidence_is_preserved(self):
        with tempfile.TemporaryDirectory() as temp, contextlib.redirect_stderr(io.StringIO()):
            path = Path(temp); (path / 'summary.json').write_bytes(b'keep')
            with mock.patch.object(hybrid, 'collect') as collect:
                self.assertEqual(hybrid.main(['--build', str(ROOT / 'out'), '--output', str(path)]), 1)
                collect.assert_not_called(); self.assertEqual((path / 'summary.json').read_bytes(), b'keep')

    def collect_mock_c1(self, directory, observed_frames, dynamic_task=False):
        executable = (Path(directory) / 'candidate.exe').resolve(); executable.write_bytes(b'unit mock, not native execution evidence')
        output = Path(directory) / ('frames-' + str(observed_frames)); output.mkdir()
        source = collector.runner.source_manifest(ROOT)
        recording = (dynamic if dynamic_task else change).reference(); recording.update(artifact_kind='candidate-recording', candidate='hybrid-cpp-style')
        execution = dict(mode='hybrid-cpp-style',frames=observed_frames,style_revision=1,style_load_attempts=1,style_load_successes=1)
        if dynamic_task: execution.update(frontend_calls=0,interpreted_frames=0,compiled_frames=0,stale_rejections=3,identity_checks=3,teardown_rejections=2,
            invalid_mutations_rejected=2,bound_override_rejected=1,created=None,destroyed=None,live=None)
        def run(args):
            path = Path(args[args.index('--output') + 1])
            process = dict(schema_version=2, status='passed', exit_code=0, failure=None, source_changed_during_run=False,
                executable_changed_during_run=False, command=[str(executable)], source_sha256=source,
                fixture_sha256={key:value for key,value in source.items() if key.startswith('fixtures/')},
                executable=dict(path=str(executable),sha256=collector.runner.sha256(executable)), source_commit='unit-mock', stdout=json.dumps(recording),
                stderr=json.dumps({'dynamic_execution' if dynamic_task else 'hybrid_execution':execution}))
            path.write_text(json.dumps(process),encoding='utf-8'); return 0
        with mock.patch.object(collector.runner,'main',side_effect=run):
            return collector.collect(executable,'hybrid-cpp-style',output,change=not dynamic_task,dynamic=dynamic_task), output

    def test_collector_accepts_c1_contract_and_its_actual_frame_counter(self):
        with tempfile.TemporaryDirectory() as temp:
            result, output = self.collect_mock_c1(temp,18)
            self.assertEqual(result['verified_frames'],18)
            self.assertEqual(result['task_case_id'],'p2-component-change-v1')
            self.assertEqual(result['hybrid_execution']['frames'],18)
            self.assertIsNone(result['dsl_execution']); self.assertTrue((output/'recording.json').exists())

    def test_collector_rejects_baseline_counter_for_a_c1_recording(self):
        with tempfile.TemporaryDirectory() as temp, self.assertRaisesRegex(ValueError,'Hybrid'):
            self.collect_mock_c1(temp,17)

    def test_collector_accepts_hybrid_dynamic_and_preserves_its_mode_counters(self):
        with tempfile.TemporaryDirectory() as temp:
            result,output = self.collect_mock_c1(temp,14,dynamic_task=True)
            self.assertEqual(result['verified_frames'],14); self.assertEqual(result['task_case_id'],'p2-dynamic-list-v1')
            self.assertEqual(result['dynamic_execution']['mode'],'hybrid-cpp-style')
            self.assertIsNone(result['dsl_execution']); self.assertNotIn('hybrid_execution',result)
            self.assertTrue((output/'recording.json').exists())

    def test_collector_rejects_incorrect_hybrid_dynamic_frame_counters(self):
        with tempfile.TemporaryDirectory() as temp, self.assertRaisesRegex(ValueError,'Dynamic'):
            self.collect_mock_c1(temp,17,dynamic_task=True)


if __name__ == '__main__': unittest.main()

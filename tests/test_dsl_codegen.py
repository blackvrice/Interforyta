import copy
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import compare_dsl_execution as pilot
import verify_authoring_candidate as collector

GENERATOR = None
if '--generator' in sys.argv:
    index = sys.argv.index('--generator'); GENERATOR = sys.argv[index + 1]; del sys.argv[index:index + 2]


def trace(mode='ast-interpreter', memory=True):
    spec = pilot.load_protocol()
    return dict(schema_version=1, case_id=spec['case_id'], protocol_sha256=pilot.runner.sha256(pilot.PROTOCOL), mode=mode,
        samples=[dict(cycle=index, warmup=index < 10, prepare_wall_ms=1000 if index < 10 else index - 9,
                      fixture_wall_ms=1.0, frontend_calls=0 if mode == 'cpp-aot' else 2,
                      interpreted_frames=0 if mode == 'cpp-aot' else 17, compiled_frames=17 if mode == 'cpp-aot' else 0,
                      frames=17, trace_fnv1a64=pilot.expected_fingerprint(),
                      memory_status='win32-process-snapshot' if memory else 'unavailable-platform',
                      private_bytes=1024 if memory else None, working_set_bytes=2048 if memory else None,
                      peak_working_set_bytes=4096 if memory else None) for index in range(40)])


class PilotTests(unittest.TestCase):
    def test_profiles_verify_counters_hash_and_exclude_warmup(self):
        for mode in pilot.load_protocol()['modes']:
            rows = pilot.validate_profile(trace(mode), mode, pilot.load_protocol())
            stats = pilot.summarize(rows)
            self.assertEqual(stats['prepare_wall_ms'], dict(n=30, min=1, median=15.5, max=30))

    def test_profile_rejects_missing_duplicate_or_reordered_cycles(self):
        for kind in ('missing', 'duplicate', 'reorder'):
            data = trace()
            if kind == 'missing': data['samples'].pop()
            elif kind == 'duplicate': data['samples'][1] = copy.deepcopy(data['samples'][0])
            else: data['samples'].reverse()
            with self.subTest(kind=kind), self.assertRaises(ValueError): pilot.validate_profile(data, 'ast-interpreter', pilot.load_protocol())

    def test_profile_rejects_wrong_mode_warmup_counters_or_fixture(self):
        for key, value in (('warmup', 1), ('cycle', False), ('frontend_calls', 0), ('frames', 16), ('trace_fnv1a64', '0' * 16)):
            data = trace(); data['samples'][0][key] = value
            with self.subTest(key=key), self.assertRaises(ValueError): pilot.validate_profile(data, 'ast-interpreter', pilot.load_protocol())
        with self.assertRaises(ValueError): pilot.validate_profile(trace('cpp-aot'), 'ast-interpreter', pilot.load_protocol())

    def test_profile_rejects_nonfinite_negative_or_bool_timing(self):
        for value in (float('nan'), float('inf'), -1, True, None):
            data = trace(); data['samples'][10]['prepare_wall_ms'] = value
            with self.subTest(value=value), self.assertRaises(ValueError): pilot.validate_profile(data, 'ast-interpreter', pilot.load_protocol())

    def test_memory_nulls_and_capability_are_not_zero_substituted(self):
        data = trace(memory=False)
        rows = pilot.validate_profile(data, 'ast-interpreter', pilot.load_protocol())
        self.assertIsNone(pilot.summarize(rows)['private_bytes'])
        data['samples'][0]['private_bytes'] = 0
        with self.assertRaises(ValueError): pilot.validate_profile(data, 'ast-interpreter', pilot.load_protocol())
        data = trace(); data['samples'][0]['peak_working_set_bytes'] = 1
        with self.assertRaises(ValueError): pilot.validate_profile(data, 'ast-interpreter', pilot.load_protocol())

    def test_aggregate_uses_three_process_medians_and_detects_invalid_identity(self):
        spec = pilot.load_protocol(); jobs = []
        for round_id in range(1, 4):
            for mode in (spec['modes'] if round_id % 2 else list(reversed(spec['modes']))):
                value = {1: 2, 2: 10, 3: 100}[round_id]
                stats = {key: dict(n=30, min=value, median=value, max=value) for key in pilot.TIMINGS + pilot.MEMORY}
                jobs.append(dict(round=round_id, mode=mode, executable_sha256=mode, statistics=stats))
        result = pilot.aggregate(jobs, spec)
        self.assertTrue(all(row['n'] == 3 and row['process_medians'] == [2, 10, 100] and row['median'] == 10 for row in result))
        for changed in (jobs[:-1], [jobs[0], *jobs[:-1]], list(reversed(jobs))):
            with self.assertRaises(ValueError): pilot.aggregate(changed, spec)
        changed = copy.deepcopy(jobs); changed[2]['executable_sha256'] = 'other'
        with self.assertRaises(ValueError): pilot.aggregate(changed, spec)
        changed = copy.deepcopy(jobs); changed[2]['statistics']['private_bytes'] = None
        with self.assertRaises(ValueError): pilot.aggregate(changed, spec)

    def test_protocol_rejects_type_or_version_drift(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / 'spec.json'; data = pilot.load_protocol(); data['warmup_cycles'] = True
            path.write_text(json.dumps(data), encoding='utf-8')
            with mock.patch.object(pilot, 'PROTOCOL', path), self.assertRaises(ValueError): pilot.load_protocol()

    def test_dsl_collector_rejects_aot_counter_claim_on_interpreter(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory); executable = path / 'fake.exe'; executable.write_bytes(b'mocked; never executed')
            def fake(args):
                target = Path(args[args.index('--output') + 1]); target.parent.mkdir(parents=True)
                data = collector.contract.reference(); data.update(candidate='declarative-dsl', artifact_kind='candidate-recording')
                target.write_text(json.dumps(dict(stdout=json.dumps(data), stderr=json.dumps(dict(dsl_execution=dict(mode='cpp-aot',
                    frontend_calls=2, interpreted_frames=17, compiled_frames=0))))), encoding='utf-8')
                return 0
            output = path / 'run'
            with mock.patch.object(collector.runner, 'main', side_effect=fake), mock.patch.object(collector, 'validate_process'):
                with self.assertRaisesRegex(ValueError, 'counters'):
                    collector.collect(executable, 'declarative-dsl', output, variant='cpp-aot')


@unittest.skipUnless(GENERATOR, 'CMake supplies the native DSL compiler')
class NativeCodegenTests(unittest.TestCase):
    def run_generator(self, output, *inputs):
        return subprocess.run([GENERATOR, '--output', str(output), *map(str, inputs)], capture_output=True, encoding='utf-8', timeout=10)

    def test_component_type_scope_cycle_and_expansion_fail_without_replacing_header(self):
        cases = [
            ('view dashboard {button "x" {layout:fill();on:"increment_card";argument:1;}}', 'E_TYPE'),
            ('view dashboard {button "x" {layout:fill();argument:"projects";}}', 'E_TYPE'),
            ('component Item(key:string) {} view settings {use Item(1);}', 'E_TYPE'),
            ('component Item(key:string) {} view settings {use Item();}', 'E_TYPE'),
            ('component Item() {label "x" {layout:fill();text:card.title;}} view settings {}', 'E_NAME'),
            ('component A() {use B();} component B() {use A();} view settings {}', 'E_COMPONENT'),
        ]
        # A small acyclic graph whose naive inline expansion would grow exponentially.
        graph = 'component C0() {label "x" {layout:fill();}}\n'
        for index in range(1, 15): graph += f'component C{index}() {{use C{index-1}(); use C{index-1}();}}\n'
        cases.append((graph + 'view settings {use C14();}', 'E_LIMIT'))
        for text, code in cases:
            with tempfile.TemporaryDirectory() as directory:
                root = Path(directory); source = root / 'component.gui'; source.write_text(text, encoding='utf-8')
                output = root / 'old.hpp'; output.write_bytes(b'keep')
                result = self.run_generator(output, source)
                self.assertEqual(result.returncode, 1); self.assertIn(code, result.stderr)
                self.assertEqual(output.read_bytes(), b'keep')

    def test_codegen_rejects_syntax_names_and_types_without_clobbering_output(self):
        for source, code in (('view settings {\n label "x" {layout:fill();text:1;}\n}', 'E_TYPE'),
                             ('view settings {\n label "x" {layout:fill();text:unknown;}\n}', 'E_NAME'),
                             ('view settings {\n label "x" {layout:fill() text:"x";}\n}', 'E_PARSE')):
            with tempfile.TemporaryDirectory() as directory:
                root = Path(directory); input_file = root / 'broken.gui'; input_file.write_text(source, encoding='utf-8')
                output = root / 'old.hpp'; output.write_bytes(b'keep')
                run = self.run_generator(output, input_file)
                self.assertEqual(run.returncode, 1); self.assertIn('broken.gui:2:', run.stderr); self.assertIn(code, run.stderr)
                self.assertEqual(output.read_bytes(), b'keep')

    def test_codegen_is_deterministic_and_rejects_duplicate_function_names(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory); source = root / 'sample.gui'
            source.write_text('view settings { label "한글" {layout:fill();text:"quote \\\"";} }', encoding='utf-8')
            output = root / 'generated.hpp'
            run = self.run_generator(output, source); self.assertEqual(run.returncode, 0, run.stderr)
            old = output.read_bytes(); timestamp = output.stat().st_mtime_ns
            run = self.run_generator(output, source); self.assertEqual(run.returncode, 0, run.stderr)
            self.assertEqual(output.read_bytes(), old); self.assertEqual(output.stat().st_mtime_ns, timestamp)
            other = root / 'other'; other.mkdir(); duplicate = other / 'sample.gui'; duplicate.write_bytes(source.read_bytes())
            run = self.run_generator(output, source, duplicate)
            self.assertEqual(run.returncode, 1); self.assertEqual(output.read_bytes(), old)


if __name__ == '__main__': unittest.main()

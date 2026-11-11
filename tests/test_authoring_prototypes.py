import contextlib
import copy
import io
import json
import re
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import authoring_prototypes as p2
import authoring_inputs
import embed_authoring_dsl
import verify_authoring_candidate as collector

RECORDER = None
if "--recorder" in sys.argv:
    index = sys.argv.index("--recorder")
    RECORDER = sys.argv[index + 1]
    del sys.argv[index:index + 2]


class AuthoringContractTests(unittest.TestCase):
    def setUp(self):
        self.reference = p2.reference()
        self.trace = copy.deepcopy(self.reference)
        self.trace.update(artifact_kind="candidate-recording", candidate="cpp-builder")

    def test_plan_is_not_execution_and_requires_two_independent_candidates(self):
        plan = p2.plan()
        self.assertEqual(plan["status"], "not_run")
        self.assertEqual(plan["minimum_independent_candidates"], 2)
        self.assertEqual((plan["planned_settings_frames"], plan["planned_dashboard_frames"],
                          plan["planned_frames_per_candidate"]), (9, 8, 17))
        self.assertTrue(all(candidate["status"] == "not_run" for candidate in plan["candidates"]))
        self.assertFalse(plan["candidate_execution_verified"])
        self.assertFalse(plan["ranking_allowed"])

    def test_reference_is_distinct_from_candidate_evidence(self):
        with self.assertRaisesRegex(ValueError, "artifact_kind"):
            p2.validate_recording(self.reference, "cpp-builder")
        result = p2.validate_recording(self.trace, "cpp-builder")
        self.assertEqual(result["verified_frames"], 17)
        self.assertTrue(result["recording_contract_verified"])
        self.assertFalse(result["candidate_execution_verified"])
        self.assertFalse(result["gpu_verified"])
        self.assertFalse(result["architecture_selected"])

    def test_same_observations_are_required_of_all_three_candidates(self):
        for candidate in p2.CANDIDATES:
            trace = {**self.trace, "candidate": candidate}
            self.assertEqual(p2.validate_recording(trace, candidate)["candidate"], candidate)

    def test_settings_invalid_and_valid_save_and_unicode_are_observed(self):
        frames = self.trace["frames"][:9]
        def nodes(index):
            return {node["id"]: node for node in frames[index]["nodes"]}
        self.assertEqual(nodes(0)["settings.volume"]["value"], 50)
        self.assertEqual(nodes(1)["settings.volume"]["value"], 75)
        self.assertEqual(nodes(3)["settings.language"]["value"], "한국어")
        self.assertIn("settings.validation", nodes(4))
        self.assertFalse(nodes(5)["settings.save"]["enabled"])
        self.assertEqual(nodes(5)["settings.save"]["value"], 0)
        self.assertEqual(nodes(6)["settings.username"]["value"], "홍길동")
        self.assertNotIn("settings.validation", nodes(6))
        self.assertEqual(nodes(8)["settings.save"]["value"], 1)
        self.assertTrue(nodes(8)["settings.save"]["enabled"])
        self.assertEqual(frames[7]["paint"][0]["color"], "#f3f6fb")

    def test_dashboard_updates_follow_stable_ids_through_reorder_and_resize(self):
        frames = self.trace["frames"][9:]
        def cards(index):
            return [node for node in frames[index]["nodes"] if node["role"] == "metric"]
        self.assertEqual(cards(0), [])
        self.assertEqual([node["id"] for node in cards(1)],
                         ["dashboard.card.projects", "dashboard.card.active-jobs", "dashboard.card.completed"])
        self.assertEqual(cards(2)[0]["value"], 13)
        self.assertEqual(cards(3)[-1]["id"], "dashboard.card.projects")
        self.assertEqual(cards(3)[-1]["text"], "Projects: 13")
        self.assertEqual(cards(1)[0]["bounds"], [24, 100, 453, 80])
        self.assertEqual(cards(4)[-1]["bounds"], [24, 292, 752, 80])
        self.assertEqual(cards(6), [])
        self.assertIn("dashboard.retry", [node["id"] for node in frames[6]["nodes"]])
        self.assertEqual(cards(7)[-1]["value"], 13)
        self.assertEqual(frames[7]["paint"][0]["color"], "#f3f6fb")

    def test_missing_duplicate_and_reordered_frames_fail(self):
        for mode in ("missing", "duplicate", "reorder"):
            trace = copy.deepcopy(self.trace)
            if mode == "missing": trace["frames"].pop()
            elif mode == "duplicate": trace["frames"][1] = copy.deepcopy(trace["frames"][0])
            else: trace["frames"].reverse()
            with self.subTest(mode=mode), self.assertRaises(ValueError):
                p2.validate_recording(trace, "cpp-builder")

    def test_stale_values_duplicate_ids_and_hidden_nodes_fail(self):
        for mode in ("stale", "duplicate", "hidden", "validation"):
            trace = copy.deepcopy(self.trace)
            if mode == "stale": trace["frames"][1]["nodes"][2]["value"] = 50
            elif mode == "duplicate": trace["frames"][0]["nodes"][2]["id"] = "settings.title"
            elif mode == "hidden": trace["frames"][9]["nodes"].append(copy.deepcopy(trace["frames"][10]["nodes"][-1]))
            else: trace["frames"][4]["nodes"].pop()
            with self.subTest(mode=mode), self.assertRaisesRegex(ValueError, "nodes"):
                p2.validate_recording(trace, "cpp-builder")

    def test_paint_order_text_geometry_color_and_missing_commands_fail(self):
        for mode in ("order", "text", "geometry", "color", "missing"):
            trace = copy.deepcopy(self.trace)
            paint = trace["frames"][0]["paint"]
            if mode == "order": paint.reverse()
            elif mode == "text": paint[2]["text"] = "stale"
            elif mode == "geometry": paint[0]["bounds"][2] += 1
            elif mode == "color": paint[0]["color"] = "#ffffff"
            else: paint.pop()
            with self.subTest(mode=mode), self.assertRaisesRegex(ValueError, "paint"):
                p2.validate_recording(trace, "cpp-builder")

    def test_bool_int_float_null_and_nonfinite_substitution_fail(self):
        for value in (True, 50.0, None, float("nan"), float("inf")):
            trace = copy.deepcopy(self.trace)
            trace["frames"][0]["nodes"][2]["value"] = value
            with self.subTest(value=value), self.assertRaises(ValueError):
                p2.validate_recording(trace, "cpp-builder")

    def test_fixture_candidate_identity_and_extra_fields_fail(self):
        for key, value in (("fixture_sha256", {}), ("candidate", "declarative-dsl"),
                           ("case_id", "other"), ("schema_version", True), ("extra", True)):
            trace = {**self.trace, key: value}
            with self.subTest(key=key), self.assertRaises(ValueError):
                p2.validate_recording(trace, "cpp-builder")

    def test_protocol_changes_need_a_new_version(self):
        with tempfile.TemporaryDirectory() as directory:
            target = Path(directory)
            for name in (*p2.FIXTURES, "editor"):
                shutil.copyfile(ROOT / "fixtures" / f"{name}.json", target / f"{name}.json")
            path = target / "authoring-prototypes.json"
            data = json.loads(path.read_text(encoding="utf-8"))
            data["settings"]["margin"] = 24.0
            path.write_text(json.dumps(data), encoding="utf-8")
            with self.assertRaisesRegex(ValueError, "versioned"):
                p2.reference(target)

    def test_generated_candidate_header_contains_inputs_without_oracle_frames(self):
        with mock.patch.object(p2, 'reference', side_effect=AssertionError('generator must not use oracle')):
            header = authoring_inputs.generate()
        header = re.sub(r'\\([0-7]{3})', lambda match: chr(int(match[1], 8)), header)
        self.assertIn('initial_volume = 50', header)
        self.assertIn('expected_save_count = 1', header)
        self.assertIn('reverse_cards', header)
        self.assertNotIn('pc::Frame', header)
        self.assertNotIn('settings.root', header)
        for value in p2.reference()['fixture_sha256'].values():
            self.assertIn(value, header)

    def test_dsl_embedding_preserves_source_bytes_without_parsing_or_translating(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            sources = {'settings': 'invalid DSL 한글 "quote"\r\n\\end', 'dashboard': 'view dashboard {\n// 日本語\n}'}
            for name, source in sources.items():
                (root / f'{name}.gui').write_bytes(source.encode('utf-8'))
            header = embed_authoring_dsl.generate(root)
            for name, source in sources.items():
                match = re.search(rf' {name} = "((?:\\[0-7]{{3}})*)";', header)
                self.assertIsNotNone(match)
                raw = bytes(int(value, 8) for value in re.findall(r'\\([0-7]{3})', match[1]))
                self.assertEqual(raw, source.encode('utf-8'))
            self.assertNotIn('pc::Frame', header)

    def test_candidate_receipt_rejects_failed_changed_or_different_execution(self):
        with tempfile.TemporaryDirectory() as directory:
            executable = (Path(directory) / 'candidate.exe').resolve()
            executable.write_bytes(b'test executable hash; not run')
            source = {'fixtures/test.json': 'test-fixture', 'candidate.cpp': 'test-source'}
            record = dict(schema_version=2, status='passed', exit_code=0, failure=None,
                          source_changed_during_run=False, executable_changed_during_run=False,
                          command=[str(executable)], source_sha256=source, fixture_sha256={'fixtures/test.json': 'test-fixture'},
                          executable=dict(path=str(executable), sha256=collector.runner.sha256(executable)))
            collector.validate_process(record, executable, source)
            for key, value in (('status', 'failed'), ('exit_code', 1), ('exit_code', False), ('failure', 'timeout'),
                               ('source_changed_during_run', True), ('executable_changed_during_run', True),
                               ('command', [str(executable), 'oracle.json']), ('source_sha256', {}),
                               ('fixture_sha256', {}), ('executable', {})):
                with self.subTest(key=key, value=value), self.assertRaises(ValueError):
                    collector.validate_process({**record, key: value}, executable, source)
            executable.write_bytes(b'changed')
            with self.assertRaisesRegex(ValueError, 'executable'):
                collector.validate_process(record, executable, source)

    def test_candidate_collector_preserves_failed_receipt_and_old_directory(self):
        with tempfile.TemporaryDirectory() as directory, contextlib.redirect_stdout(io.StringIO()), contextlib.redirect_stderr(io.StringIO()):
            root = Path(directory)
            executable = root / 'dummy.exe'
            executable.write_bytes(b'not executed: runner is mocked')
            output = root / 'run'
            def failed(args):
                path = Path(args[args.index('--output') + 1])
                path.write_text(json.dumps(dict(status='failed', exit_code=1, stderr='test failure')), encoding='utf-8')
                return 1
            with mock.patch.object(collector.runner, 'main', side_effect=failed):
                args = ['--executable', str(executable), '--candidate', 'cpp-builder', '--output', str(output)]
                self.assertEqual(collector.main(args), 1)
            summary = json.loads((output / 'summary.json').read_text(encoding='utf-8'))
            self.assertEqual(summary['status'], 'failed')
            self.assertFalse(summary['candidate_execution_verified'])
            self.assertTrue((output / 'process.json').is_file())
            self.assertFalse((output / 'recording.json').exists())
            original = (output / 'summary.json').read_bytes()
            self.assertEqual(collector.main(args), 1)
            self.assertEqual((output / 'summary.json').read_bytes(), original)

    def test_cli_preserves_old_files_and_writes_no_failed_validation(self):
        with tempfile.TemporaryDirectory() as directory, contextlib.redirect_stdout(io.StringIO()), contextlib.redirect_stderr(io.StringIO()):
            root = Path(directory)
            reference = root / "reference.json"
            self.assertEqual(p2.main(["--reference", "--output", str(reference)]), 0)
            original = reference.read_bytes()
            self.assertEqual(p2.main(["--plan", "--output", str(reference)]), 1)
            self.assertEqual(reference.read_bytes(), original)
            result = root / "result.json"
            self.assertEqual(p2.main(["--validate", str(reference), "--candidate", "cpp-builder", "--output", str(result)]), 1)
            self.assertFalse(result.exists())
            candidate = root / "supplied.json"
            candidate.write_text(json.dumps(self.trace), encoding="utf-8")
            self.assertEqual(p2.main(["--validate", str(candidate), "--candidate", "cpp-builder", "--output", str(result)]), 0)
            self.assertEqual(json.loads(result.read_text(encoding="utf-8"))["recording_sha256"], p2.runner.sha256(candidate))

    @unittest.skipUnless(RECORDER, "CMake supplies the compiled C++ recorder")
    def test_cpp_recorder_roundtrips_types_unicode_escaping_and_painter_order(self):
        run = subprocess.run([RECORDER], capture_output=True, encoding="utf-8", check=True, timeout=10)
        data = json.loads(run.stdout)
        self.assertEqual(data["case_id"], p2.CASE)
        self.assertEqual(data["artifact_kind"], "candidate-recording")
        self.assertEqual(data["candidate"], "cpp-builder")
        frame = data["frames"][0]
        self.assertEqual((frame["sequence"], frame["viewport"]), (0, [1000, 700]))
        nodes = frame["nodes"]
        self.assertIsNone(nodes[0]["value"])
        self.assertIs(nodes[1]["value"], False)
        self.assertIs(nodes[1]["enabled"], False)
        self.assertEqual(nodes[2]["value"], 9223372036854775807)
        self.assertEqual(nodes[2]["bounds"], [-7, 136, 952, 32])
        self.assertEqual(nodes[3]["value"], '한글 "quote" \\ line\n\t\x01')
        self.assertEqual(nodes[3]["value"], nodes[3]["text"])
        self.assertEqual([command["op"] for command in frame["paint"]], ["fill_rect", "text"])
        self.assertEqual(frame["paint"][1]["text"], nodes[3]["text"])
        with self.assertRaises(ValueError):
            p2.validate_recording(data, "cpp-builder")


if __name__ == "__main__":
    unittest.main()

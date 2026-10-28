import copy
import json
from pathlib import Path
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import debug_binding_trial as debug


class BindingDiagnosticTests(unittest.TestCase):
    def failure(self):
        record = dict(status="failed", exit_code=1, failure=None, framework="qt-quick",
            source_changed_during_run=False, executable_changed_during_run=False, stderr="M.render-update: stale label")
        checks = dict(schema_version=1, framework="qt-quick", complete=False, stage=2, failure_capture_ok=True,
            checks=[dict(id=name, passed=name != "M.render-update") for name in debug.FAILURE_CHECKS],
            final=dict(latency_ms=42), observed_cards=["Projects: 12", "Active jobs: 3", "Completed: 48", "Latency: 24 ms"])
        return record, checks

    def test_only_the_registered_semantic_failure_is_accepted(self):
        record, checks = self.failure()
        debug.validate_rejection(record, checks, "qt-quick")
        for delta in [dict(status="passed"), dict(exit_code=0), dict(exit_code=2), dict(failure="timeout"),
                      dict(source_changed_during_run=True), dict(executable_changed_during_run=True),
                      dict(framework="rmlui"), dict(stderr="process crashed")]:
            with self.subTest(delta=delta), self.assertRaises(ValueError):
                debug.validate_rejection({**record, **delta}, checks, "qt-quick")

    def test_wrong_or_incomplete_ui_evidence_is_rejected(self):
        record, checks = self.failure()
        for delta in [dict(complete=True), dict(stage=1), dict(failure_capture_ok=False), dict(final=dict(latency_ms=24)),
                      dict(observed_cards=["Latency: 42 ms"]), dict(checks=[]), dict(framework="slint")]:
            with self.subTest(delta=delta), self.assertRaises(ValueError):
                debug.validate_rejection(record, {**checks, **delta}, "qt-quick")

    def test_multiple_assertion_failures_are_not_a_detection(self):
        record, checks = self.failure()
        checks["checks"][0]["passed"] = False
        with self.assertRaises(ValueError):
            debug.validate_rejection(record, checks, "qt-quick")

    def test_missing_model_update_or_duplicate_check_is_rejected(self):
        record, checks = self.failure()
        for index in [0, 8]:
            bad = copy.deepcopy(checks)
            bad["checks"][index] = bad["checks"][-1]
            with self.assertRaises(ValueError):
                debug.validate_rejection(record, bad, "qt-quick")

    def test_mutation_requires_one_unambiguous_site(self):
        self.assertEqual(debug.mutate(b"a old b", "old", "new"), b"a new b")
        for original, before, after in [(b"none", "old", "new"), (b"old old", "old", "new"),
                                        (b"old", "old", "old"), (b"text", "", "new")]:
            with self.assertRaises(ValueError):
                debug.mutate(original, before, after)

    def test_restore_preserves_concurrent_edits(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "source.cpp"
            path.write_bytes(b"user changed the file")
            with self.assertRaisesRegex(ValueError, "Concurrent"):
                debug.restore(path, b"original", b"mutated")
            self.assertEqual(path.read_bytes(), b"user changed the file")
            path.write_bytes(b"mutated")
            self.assertEqual(debug.restore(path, b"original", b"mutated"), "restored")
            self.assertEqual(debug.restore(path, b"original", b"mutated"), "already-original")

    def test_protocol_rejects_changed_symptom_or_duplicate_framework(self):
        protocol = json.loads((ROOT / "fixtures/debug-binding.json").read_text(encoding="utf-8"))
        for framework in protocol["framework_order"]:
            self.assertEqual(debug.registered_case(protocol, framework)["framework"], framework)
        for delta in [dict(expected_model=24), dict(expected_failure="M.model-update"), dict(ranking_allowed=True)]:
            with self.assertRaises(ValueError):
                debug.registered_case({**protocol, **delta}, "qt-quick")
        protocol["cases"][1] = protocol["cases"][0]
        with self.assertRaises(ValueError):
            debug.registered_case(protocol, "qt-quick")

    def test_path_escape_or_wrong_target_is_rejected(self):
        original = json.loads((ROOT / "fixtures/debug-binding.json").read_text(encoding="utf-8"))
        for delta in [dict(path="benchmarks/competitors/qt-quick/../../../../outside.cpp"), dict(target="other"), dict(short="rmlui")]:
            protocol = copy.deepcopy(original)
            protocol["cases"][0].update(delta)
            with self.assertRaises(ValueError):
                debug.registered_case(protocol, "qt-quick")


if __name__ == "__main__":
    unittest.main()

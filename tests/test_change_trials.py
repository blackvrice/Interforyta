import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import change_trial as trial
import verify_m1 as m1


class TrialTests(unittest.TestCase):
    def setUp(self):
        (ROOT / "out").mkdir(exist_ok=True)
        self.temp = tempfile.TemporaryDirectory(dir=ROOT / "out", prefix="trial-test-")
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.directory = self.root / "journal"
        self.binary = self.root / "host.exe"
        self.binary.write_bytes(b"fake executable identity")
        self.protocol = self.root / "protocol.json"
        self.protocol.write_bytes((ROOT / "fixtures/m1-dashboard.json").read_bytes())

    def begin(self):
        def git(root, *args):
            return "1" * 40 if args[0] == "rev-parse" else ""
        with patch.object(trial.runner, "git", side_effect=git):
            return trial.begin(self.root, self.directory, "qt-quick", self.protocol, self.binary)

    def test_begin_is_prospective_and_never_overwrites(self):
        self.begin()
        with self.assertRaises(FileExistsError):
            self.begin()
        self.assertEqual(trial.events(self.directory)[0]["kind"], "begin")

    def test_dirty_source_cannot_arm_a_trial(self):
        with patch.object(trial.runner, "git", return_value=" M tools/subject.py"):
            with self.assertRaisesRegex(ValueError, "Commit"):
                trial.begin(self.root, self.directory, "qt-quick", self.protocol, self.binary)
        self.assertFalse(self.directory.exists())

    def test_tampered_event_chain_is_rejected(self):
        self.begin()
        trial.append(self.directory, "attempt-start", {"attempt_kind": "build"})
        path = self.directory / "event-0000.json"
        data = json.loads(path.read_text(encoding="utf-8"))
        data["framework"] = "rmlui"
        path.write_text(json.dumps(data))
        with self.assertRaisesRegex(ValueError, "hash"):
            trial.events(self.directory)

    def test_finish_without_passing_acceptance_is_rejected(self):
        self.begin()
        with self.assertRaisesRegex(ValueError, "passing acceptance"):
            trial.finish(self.root, self.directory, self.root / "missing.json")

    def test_shared_edits_invalidate_framework_only_trial(self):
        self.begin()
        trial.append(self.directory, "attempt-end", {"attempt_kind": "acceptance", "status": "passed"})
        (self.root / "tools").mkdir()
        (self.root / "tools/shared.py").write_text("# changed shared oracle")
        with self.assertRaisesRegex(ValueError, "shared edits"):
            trial.finish(self.root, self.directory, self.root / "missing.json")

    def test_abandoned_trial_cannot_be_finished_or_restarted(self):
        self.begin()
        trial.append(self.directory, "abandon", {"reason": "protocol bug", "ttm_s": None})
        with self.assertRaisesRegex(ValueError, "live"):
            trial.active(self.directory)

    def test_clock_and_host_discontinuity_rejected(self):
        start = {"monotonic_ns": 1000000000, "wall_ns": 9000000000, "host": "same"}
        end = {"monotonic_ns": 3000000000, "wall_ns": 11000000000, "host": "same"}
        self.assertEqual(trial.elapsed_seconds(start, end), 2)
        for change in ({"host": "different"}, {"monotonic_ns": 0}, {"wall_ns": 99000000000}):
            with self.subTest(change=change), self.assertRaises(ValueError):
                trial.elapsed_seconds(start, {**end, **change})

    def test_m1_requires_updated_binding_and_complete_unique_checks(self):
        data = {"schema_version": 1, "framework": "qt-quick", "complete": True, "stage": 9,
                "checks": [{"id": name, "passed": True} for name in sorted(m1.CHECKS)],
                "final": {"latency_ms": 42, "body_px": 18, "medium_px": 20, "component_instances": 4, "selected": 99999}}
        m1.validate_checks(data, "qt-quick")
        data["final"]["latency_ms"] = 24
        with self.assertRaises(ValueError):
            m1.validate_checks(data, "qt-quick")
        data["final"]["latency_ms"] = 42
        data["checks"][-1] = data["checks"][0]
        with self.assertRaises(ValueError):
            m1.validate_checks(data, "qt-quick")


if __name__ == "__main__":
    unittest.main()

import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import first_implementation as trial


class FirstImplementationTest(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory()
        self.addCleanup(scratch.cleanup)
        self.directory = Path(scratch.name) / "trial"
        self.seconds = 0
        stamp = patch.object(trial.journal, "stamp", side_effect=self.stamp)
        stamp.start()
        self.addCleanup(stamp.stop)
        self.protocol = trial.read(trial.PROTOCOL)

    def stamp(self):
        return {"host": "test", "monotonic_ns": self.seconds * 10**9, "wall_ns": (500 + self.seconds) * 10**9}

    def begin(self, mode="prospective", setup="clean"):
        trial.begin(self.directory, "qt-quick", mode, setup, "test-operator")
        (self.directory / "evidence").mkdir()

    def evidence(self, checkpoint, seconds, passes=True):
        self.seconds = seconds
        name = f"evidence/{seconds}.json"
        witness = f"evidence/{seconds}.txt"
        (self.directory / witness).write_text("test witness", encoding="utf-8")
        checks = dict.fromkeys(self.protocol["checkpoints"][checkpoint], passes)
        trial.journal.put(self.directory / name, {"checkpoint": checkpoint, "note": "test", "checks": checks, "files": [witness]})
        return name

    def run_all(self):
        for checkpoint, seconds in zip(trial.CHECKPOINTS, (10, 30, 37, 41, 55)):
            trial.record(self.directory, evidence=self.evidence(checkpoint, seconds))
        return trial.summary(self.directory)

    def test_clean_trial_subtracts_install_and_learning_from_milestones(self):
        self.begin()
        result = self.run_all()
        self.assertEqual(result["status"], "complete")
        self.assertEqual((result["clean_install_s"], result["learning_s"]), (10, 20))
        self.assertEqual(result["metrics"], {"ttfa_s": 7, "ttfi_s": 11, "tfc_s": 25})
        self.assertFalse(result["ranking_allowed"])
        with self.assertRaisesRegex(ValueError, "closed"):
            trial.record(self.directory, reason="late abort")

    def test_rehearsal_keeps_study_metrics_null(self):
        self.begin(mode="rehearsal", setup="cached")
        result = self.run_all()
        self.assertEqual(result["metrics"], dict.fromkeys(trial.METRICS))
        self.assertEqual(result["rehearsal_implementation_s"]["ttfi_s"], 11)
        self.assertIsNone(result["clean_install_s"])

    def test_failed_attempt_and_partial_metrics_survive_abandonment(self):
        self.begin(setup="cached")
        for step, seconds, passes in [("install-ready", 1, False), ("install-ready", 3, True),
                                      ("learning-ready", 5, True), ("first-display", 7, True)]:
            trial.record(self.directory, evidence=self.evidence(step, seconds, passes))
        trial.record(self.directory, reason="operator stopped")
        result = trial.summary(self.directory)
        self.assertEqual(result["status"], "abandoned")
        self.assertEqual(result["rejected_observations"], 1)
        self.assertIsNone(result["clean_install_s"])
        self.assertEqual(result["metrics"], {"ttfa_s": 2, "ttfi_s": None, "tfc_s": None})

    def test_out_of_order_and_non_boolean_observations_are_rejected(self):
        self.begin()
        with self.assertRaisesRegex(ValueError, "next checkpoint"):
            trial.record(self.directory, evidence=self.evidence("first-display", 5))
        evidence = self.evidence("install-ready", 7)
        record = trial.read(self.directory / evidence)
        record["checks"]["locked_dependency_ready"] = 1
        (self.directory / evidence).write_text(json.dumps(record), encoding="utf-8")
        with self.assertRaisesRegex(ValueError, "boolean"):
            trial.record(self.directory, evidence=evidence)
        self.assertEqual(len(trial.journal.events(self.directory)), 1)

    def test_audit_detects_changed_witness_and_rejects_path_escape(self):
        self.begin()
        with self.assertRaisesRegex(ValueError, "retained file"):
            trial.record(self.directory, evidence="evidence/../event-0000.json")
        trial.record(self.directory, evidence=self.evidence("install-ready", 5))
        (self.directory / "evidence/5.txt").write_text("changed witness", encoding="utf-8")
        with self.assertRaisesRegex(ValueError, "hash mismatch"):
            trial.summary(self.directory)

    def test_clock_rollback_and_overlapping_writer_preserve_active_trial(self):
        self.begin()
        trial.record(self.directory, evidence=self.evidence("install-ready", 4))
        evidence = self.evidence("learning-ready", 2)
        with self.assertRaisesRegex(ValueError, "discontinuity"):
            trial.record(self.directory, evidence=evidence)
        with trial.writer(self.directory), self.assertRaises(FileExistsError):
            trial.record(self.directory, reason="overlap")
        self.assertEqual(trial.summary(self.directory)["checkpoints_passed"], ["install-ready"])

    def test_trial_id_and_rejected_evidence_are_single_use(self):
        self.begin()
        evidence = self.evidence("install-ready", 2, False)
        trial.record(self.directory, evidence=evidence)
        with self.assertRaisesRegex(ValueError, "own evidence"):
            trial.record(self.directory, evidence=evidence)
        with self.assertRaises(FileExistsError):
            trial.begin(self.directory, "slint", "prospective", "clean", "another-operator")
        self.assertEqual(trial.summary(self.directory)["rejected_observations"], 1)


if __name__ == "__main__":
    unittest.main()

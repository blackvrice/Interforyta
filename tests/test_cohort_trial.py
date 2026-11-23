from collections import Counter
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import Mock

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))

import cohort_trial as trial


class CohortTrialTests(unittest.TestCase):
    def setUp(self):
        self.temp = self.enterContext(tempfile.TemporaryDirectory())
        self.study = trial.Study(Path(self.temp) / "study")
        self.study.private.mkdir(parents=True)
        cfg = self.study.cfg
        target = trial.competitor_path(self.study.source, "qt-quick")
        target.mkdir(parents=True)
        self.patch = self.study.prior["changes"]["qt-quick"]
        self.subject = self.patch["file"]
        content = (trial.competitor_path(trial.ROOT, "qt-quick") / self.subject).read_text(encoding="utf-8")
        (target / self.subject).write_bytes(content.encode("utf-8"))
        broken = trial.label_source(content, self.study.prior, self.patch, cfg["prefixes"]["diagnostic_fault"])
        self.reference = dict(file=self.subject, line=broken[:broken.index('"View: "')].count("\n") + 1,
                              actual_fragment="View:", expected_fragment="Panel:")
        self.study.setup = Mock(return_value=dict(protocol_sha256="test", references={
            "qt-quick": dict(files={self.subject: trial.runner.sha256(target / self.subject)},
                            change={}, diagnose=dict(finding=self.reference,
                                symptom=dict(actual="View: Item 0", expected="Panel: Item 0", model="Item 0")))},
        ))
        self.study.build = Mock(side_effect=self.mock_warm_build)
        self.profile = dict(confirmed_independent=True, prior_packet_access=False, professional_ui_years=1.5,
                            framework_experience=dict.fromkeys(trial.FRAMEWORKS, "occasional"),
                            environment="unit-test", ai_config=None)

    def enroll(self, actor="human-under-two-01"):
        return self.study.enroll(actor, self.profile)

    def mock_warm_build(self, setup, framework, directory, stage):
        result = dict(exit_code=0)
        trial.write(directory / (stage + ".json"), result)
        return result

    def finish_slot(self, actor, slot):
        _, packet = self.study.paths(actor, slot)
        (packet / "source" / self.subject).write_bytes(b"participant edit")
        self.study.check = Mock(return_value=dict(status="passed", samples=12))
        return self.study.attempt(actor, slot)

    def test_registered_sequences_cross_order_and_framework_positions(self):
        cfg, prior = trial.registration()
        assignments = [trial.schedule(cfg, prior, index) for index in range(4)]
        self.assertEqual([len(row) for row in assignments], [8] * 4)
        first = [row[::2] for row in assignments]
        self.assertTrue(all(Counter(pair["kind"] for pair in row) == {"change": 2, "diagnose": 2} for row in first))
        edges = Counter((before["framework"], after["framework"]) for row in first for before, after in zip(row, row[1:]))
        self.assertEqual(len(edges), 12)
        self.assertEqual(set(edges.values()), {1})

    def test_experience_and_prior_access_are_enforced(self):
        with self.assertRaisesRegex(ValueError, "stratum"):
            self.enroll("human-two-plus-01")
        with self.assertRaisesRegex(ValueError, "prior answer"):
            self.study.enroll("human-under-two-01", dict(self.profile, prior_packet_access=True))
        self.assertEqual(self.enroll()["group"], "human-under-two")

    def test_ai_enrollment_preserves_fixed_model_configuration(self):
        config = dict(model="model-build-id", tool_version="tool-1", prompt_revision="p110-packet-v1", settings="fixed")
        profile = dict(self.profile, professional_ui_years=None, ai_config=config)
        self.study.enroll("ai-01", profile)
        with self.assertRaisesRegex(ValueError, "registered configuration"):
            self.study.enroll("ai-02", dict(profile, ai_config=dict(config, model="other")))

    def test_slot_requires_prior_terminal_entry(self):
        actor = self.enroll()["actor"]
        with self.assertRaisesRegex(ValueError, "Previous slot"):
            self.study.begin(actor, 2)
        self.study.begin(actor, 1)
        with self.assertRaisesRegex(ValueError, "already started"):
            self.study.begin(actor, 1)
        self.study.abandon(actor, 1, "participant-stopped")
        self.assertEqual(self.study.begin(actor, 2)["task"]["task"], "diagnose")

    def test_fault_packet_contains_symptom_and_no_supervisor_manifest(self):
        actor = self.enroll()["actor"]
        self.study.begin(actor, 1)
        self.study.abandon(actor, 1, "time-limit")
        packet = self.study.begin(actor, 2)
        self.assertEqual(set(packet["task"]), {"framework", "task", "required_prefix", "requirements", "symptom", "finding_format"})
        public = Path(packet["packet"])
        self.assertEqual({p.name for p in public.iterdir()}, {"source", "task.json"})
        self.assertIn('"View: "', (public / "source" / self.subject).read_text(encoding="utf-8"))

    def test_failure_and_correct_finding_precede_verified_repair(self):
        actor = self.enroll()["actor"]
        self.study.begin(actor, 1)
        self.assertEqual(self.study.attempt(actor, 1)["status"], "unmodified")
        self.assertEqual(self.finish_slot(actor, 1)["status"], "passed")
        self.study.begin(actor, 2)
        wrong = dict(self.reference, line=self.reference["line"] + 1)
        self.assertEqual(self.study.report(actor, 2, wrong), {"recorded": True})
        self.assertEqual(self.study.report(actor, 2, self.reference), {"recorded": True})
        self.finish_slot(actor, 2)
        path, _ = self.study.paths(actor, 2)
        history = trial.journal.events(path)
        right = next(event for event in history if event.get("finding") == self.reference)
        self.assertEqual(history[-1]["verified_finding_s"], right["elapsed_s"])
        summary = self.study.summarize()
        self.assertEqual(summary["real_passed_slots"], 2)
        self.assertEqual(summary["groups"]["human-under-two"]["experience"]["qt-quick"], {"occasional": 1})
        self.assertEqual(summary["groups"]["human-under-two"]["cells"]["qt-quick/diagnose"]["blind_ttd_s"]["median"],
                         right["elapsed_s"])
        self.assertFalse(summary["collection_closed"])

    def test_package_edits_and_result_tampering_are_rejected(self):
        actor = self.enroll()["actor"]
        data = self.study.begin(actor, 1)
        packet = Path(data["packet"])
        unexpected = packet / "source/unregistered.cpp"
        unexpected.write_bytes(b"bad")
        with self.assertRaisesRegex(ValueError, "issued files"):
            self.study.attempt(actor, 1)
        unexpected.unlink()
        self.finish_slot(actor, 1)
        directory, _ = self.study.paths(actor, 1)
        (directory / "attempt-001/result.json").write_bytes(b"changed")
        with self.assertRaisesRegex(ValueError, "result changed"):
            self.study.summarize()

    def test_pilot_never_counts_as_recruited_participant(self):
        with self.assertRaisesRegex(ValueError, "pilot-01"):
            self.study.enroll("pilot-01", self.profile)
        self.study.enroll("pilot-01", self.profile, pilot=True)
        self.study.begin("pilot-01", 1)
        self.finish_slot("pilot-01", 1)
        summary = self.study.summarize()
        self.assertEqual(summary["pilot"][0]["status"], "passed")
        self.assertEqual(summary["planned_slots"], 96)
        self.assertEqual(summary["real_passed_slots"], 0)
        self.assertTrue(all(row["status"] == "unassigned" for row in summary["rows"]))

    def test_coordinator_commands_are_serialized(self):
        with self.study.exclusive():
            with self.assertRaises(FileExistsError):
                with self.study.exclusive():
                    self.fail("Concurrent operation must be rejected")
        self.assertFalse((self.study.private / "coordinator.lock").exists())


if __name__ == "__main__":
    unittest.main()

"""Regression tests for the canonical development registry and generated views."""
import copy
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import development_roadmap as roadmap


class RegistryContracts(unittest.TestCase):
    def setUp(self):
        self.data = roadmap.load_registry()
        # A controlled state makes negative controls independent of future progress.
        self.data["focus"] = "P11-01"
        self.data["active_task"] = None
        for task in self.data["tasks"]:
            if task["id"] != "P11-00":
                task["status"] = "planned"

    def task(self, task_id):
        return next(t for t in self.data["tasks"] if t["id"] == task_id)

    def assert_invalid(self, message):
        with self.assertRaisesRegex(ValueError, message):
            roadmap.validate(self.data)

    def test_current_views_and_legacy_projection(self):
        data = roadmap.load_registry()
        by_id = roadmap.validate(data)
        for path, expected in roadmap.documents(data, by_id).items():
            self.assertEqual(path.read_text(encoding="utf-8"), expected, path.name)
        rows = roadmap.legacy_rows((roadmap.DOCS / "ROADMAP.md").read_text(encoding="utf-8"))
        self.assertEqual(set(rows), {t["id"] for t in self.data["legacy"]})

    def test_duplicate_id(self):
        self.data["tasks"].append(copy.deepcopy(self.data["tasks"][0]))
        self.assert_invalid("duplicate ID")

    def test_unknown_dependency(self):
        self.task("P11-01")["prerequisites"].append("P99-01")
        self.assert_invalid("unknown prerequisite")

    def test_cyclic_dependency(self):
        first = self.task("P11-01")
        first["prerequisites"] = ["P11-02"]
        self.task("P11-02")["prerequisites"] = ["P11-01"]
        for task in (first, self.task("P11-02")):
            task["status"] = "planned"
        self.assert_invalid("dependency cycle")

    def test_done_without_evidence(self):
        self.task("P11-00")["evidence"] = []
        self.assert_invalid("evidence required")

    def test_done_requires_done_prerequisite(self):
        task = self.task("P11-03")
        task["status"] = "done"
        task["evidence"] = ["not-a-real-receipt.md"]
        self.task("P11-02")["status"] = "planned"
        self.assert_invalid("incomplete prerequisite")

    def test_blocked_reason(self):
        self.task("P11-09")["status"] = "blocked"
        self.task("P11-09")["blocked_conditions"] = ""
        self.assert_invalid("remaining conditions required")

    def test_missing_upstream_and_legacy_mapping(self):
        del self.data["upstream"]["GUI-UP-14"]
        self.assert_invalid("GUI-UP-01~14")
        self.data = roadmap.load_registry()
        del self.data["legacy_links"]["P10-08"]
        self.assert_invalid("legacy bridge")

    def test_active_is_not_focus(self):
        by_id = roadmap.validate(self.data)
        task = self.task("P11-01")
        task["status"] = "planned"
        self.data["active_task"] = task["id"]
        self.assert_invalid("active_task")
        self.data["active_task"] = None
        self.assertNotIn("▶", roadmap.badge(task, by_id, None))
        task["status"] = "active"
        self.data["active_task"] = task["id"]
        roadmap.validate(self.data)
        self.assertIn("▶", roadmap.badge(task, by_id, task["id"]))

    def test_legacy_status_only_updates_preserving_history(self):
        original = (roadmap.DOCS / "ROADMAP.md").read_text(encoding="utf-8")
        rows = roadmap.legacy_rows(original)
        item = next(t for t in self.data["legacy"] if t["id"] == "P10-03")
        item["status"] = "planned" if rows[item["id"]][0] == "완료" else "done"
        projected = roadmap.project_legacy(self.data, original)
        updated = roadmap.legacy_rows(projected)
        self.assertEqual(updated[item["id"]][0], roadmap.LEGACY_LABELS[item["status"]])
        self.assertEqual(updated[item["id"]][1], rows[item["id"]][1])
        for task_id in set(rows) - {item["id"]}:
            self.assertEqual(rows[task_id], updated[task_id])

    def test_ready_distinguishes_status_and_dependencies(self):
        first, second = self.task("P11-01"), self.task("P11-02")
        first["status"], second["status"] = "planned", "planned"
        by_id = {t["id"]: t for t in self.data["legacy"] + self.data["tasks"]}
        ready = {t["id"] for t in roadmap.ready_tasks(self.data, by_id)}
        self.assertIn(first["id"], ready)
        self.assertNotIn(second["id"], ready)
        first["status"] = "done"
        ready = {t["id"] for t in roadmap.ready_tasks(self.data, by_id)}
        self.assertIn(second["id"], ready)


if __name__ == "__main__":
    unittest.main()

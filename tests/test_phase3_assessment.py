import json
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import phase3_assessment as assessment
from run_phase3_assessment_evidence import p95


class AssessmentTests(unittest.TestCase):
    def fixture(self):
        return json.loads((assessment.ROOT / "fixtures/phase3-assessment.json").read_text(encoding="utf-8"))

    def test_real_assessment_keeps_missing_scores_and_weights(self):
        result = assessment.evaluate(self.fixture())
        self.assertFalse(result["ranking_available"])
        scenarios = result["scenarios"]
        self.assertEqual(len(scenarios), 31)
        for row in scenarios:
            self.assertEqual(sum(row["weights"].values()), 100)
            self.assertTrue(all(abs(row["weights"][axis] - weight) <= 5 for axis, (weight, _) in assessment.AXES.items()))
            self.assertIsNone(row["scores"])
            self.assertIsNone(row["leaders"])

    def test_comparable_test_values_are_normalized_and_ties_are_retained(self):
        data = self.fixture()
        for cells in data["observations"].values():
            for axis in cells:
                cells[axis] = dict(value=1, condition="same-test", source="test.json", confidence="test")
        result = assessment.evaluate(data)
        self.assertTrue(result["ranking_available"])
        self.assertEqual(result["scenarios"][0]["leaders"], list(assessment.CANDIDATES))
        data["observations"]["A"]["runtime"]["value"] = 2
        self.assertEqual(assessment.evaluate(data)["normalized"]["A"]["runtime"], 0)

    def test_different_conditions_invalidate_comparison_and_booleans_fail(self):
        data = self.fixture()
        for candidate, cells in data["observations"].items():
            cells["runtime"] = dict(value=1, condition=candidate, source="test.json", confidence="test")
        self.assertFalse(assessment.evaluate(data)["axes"]["runtime"]["comparable"])
        data["observations"]["A"]["runtime"]["value"] = True
        with self.assertRaisesRegex(ValueError, "Invalid measured observation"):
            assessment.evaluate(data)

    def test_partial_comparability_does_not_redistribute_missing_weights(self):
        data = self.fixture()
        for number, cells in enumerate(data["observations"].values()):
            cells["api"] = dict(value=5, condition="common-checks", source="test.json", confidence="test")
            cells["runtime"] = dict(value=number + 1, condition="common-runtime", source="test.json", confidence="test")
        result = assessment.evaluate(data)
        self.assertTrue(result["axes"]["api"]["comparable"])
        self.assertTrue(result["axes"]["runtime"]["comparable"])
        self.assertEqual(result["normalized"]["A"]["runtime"], 100)
        self.assertEqual(result["normalized"]["G"]["runtime"], 0)
        self.assertEqual({row["api"] for row in result["normalized"].values()}, {100})
        self.assertFalse(result["ranking_available"])
        self.assertIsNone(result["scenarios"][0]["scores"])
        self.assertEqual(result["scenarios"][0]["weights"]["productivity"], 25)

    def test_observed_runtime_percentile_uses_nearest_rank(self):
        self.assertEqual(p95(list(range(100, 0, -1))), 95)
        self.assertEqual(p95(list(range(1, 257))), 244)
        with self.assertRaisesRegex(ValueError, "P95 needs samples"):
            p95([])


if __name__ == "__main__":
    unittest.main()

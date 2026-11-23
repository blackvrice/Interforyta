from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import phase3_sensitivity as sensitivity


class SensitivityTests(unittest.TestCase):
    def observations(self, values):
        return dict(case_id="p3-assessment-v1", observations={
            name: {
                axis: (dict(value=value, condition="test", source="test.json", confidence="test")
                       if (value := values(name, axis)) is not None else None)
                for axis in sensitivity.AXES
            } for name in sensitivity.CANDIDATES
        })

    def pair(self, scenario, left, right):
        return next(row for row in scenario["pairwise"] if (row["left"], row["right"]) == (left, right))

    def test_registered_evidence_replays_without_attributing_rank(self):
        result = sensitivity.run(sensitivity.DEFAULT_EVIDENCE)
        self.assertEqual(result["comparable_axes"], ["api", "runtime"])
        self.assertEqual(result["unobserved_weight_range_pp"], [55, 65])
        self.assertEqual(len(result["scenarios"]), 31)
        self.assertEqual(result["pairwise_cases"], 651)
        self.assertEqual(result["pairwise_reversal_possible_cases"], 651)
        self.assertTrue(all(row["observed_order_changes"] == 0 and row["scores"] is None and row["leaders"] is None
                            for row in result["scenarios"]))
        baseline = result["scenarios"][0]
        self.assertEqual(baseline["candidates"]["A"], dict(observed_points=40.0, possible_total_points=[40.0, 100.0]))
        self.assertAlmostEqual(self.pair(baseline, "A", "G")["right_minus_left_to_tie_if_only_axis_differs"]["design"],
                               60.818713, places=6)
        cpu = result["runtime_process_variation"]
        self.assertEqual(len(cpu["rounds"]), 5)
        self.assertEqual([row["lowest_cpu_p95"] for row in cpu["rounds"]], [["A"], ["A"], ["C"], ["A"], ["A"]])

    def test_missing_candidate_disables_axis_for_everyone(self):
        data = self.observations(lambda name, axis: 5 if axis == "api" or axis == "runtime" and name == "A" else None)
        result = sensitivity.analyze(data)
        self.assertEqual(result["comparable_axes"], ["api"])
        baseline = result["scenarios"][0]
        self.assertEqual(baseline["candidates"]["A"], baseline["candidates"]["G"])
        self.assertEqual(self.pair(baseline, "A", "G")["possible_difference_points"], [-80.0, 80.0])
        self.assertFalse(result["ranking_available"])

    def test_boundary_tie_and_strict_dominance_are_distinct(self):
        def value(name, axis):
            if axis == "tooling":
                return None
            if axis == "runtime":
                return {"A": 1, "B": 2}.get(name, 3)
            return 1

        result = sensitivity.analyze(self.observations(value))
        baseline = result["scenarios"][0]
        close = self.pair(baseline, "A", "B")
        self.assertEqual(close["possible_difference_points"], [0.0, 20.0])
        self.assertEqual(close["possible_relations"], ["tie", "left-higher"])
        self.assertEqual(close["right_minus_left_to_tie_if_only_axis_differs"]["tooling"], 100.0)
        self.assertEqual(self.pair(baseline, "A", "C")["possible_relations"], ["left-higher"])
        self.assertIsNone(baseline["leaders"])

    def test_complete_observations_collapse_intervals_to_original_scores(self):
        data = self.observations(lambda name, axis: 1 if axis != "runtime" or name == "A" else 2)
        result = sensitivity.analyze(data)
        self.assertTrue(result["ranking_available"])
        for row in result["scenarios"]:
            self.assertEqual(row["leaders"], ["A"])
            self.assertEqual(row["unobserved_weight_pp"], 0)
            for candidate, score in row["scores"].items():
                self.assertEqual(row["candidates"][candidate]["possible_total_points"], [score, score])


if __name__ == "__main__":
    unittest.main()

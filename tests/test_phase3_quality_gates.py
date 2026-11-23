import json
from pathlib import Path
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from phase3_quality_gates import evaluate, verdict


class QualityGateTests(unittest.TestCase):
    def setUp(self):
        path = ROOT / "fixtures/phase3-quality-gates.json"
        self.spec = json.loads(path.read_text(encoding="utf-8"))
        self.checks = {
            name: {"status": "PASS"}
            for gate in self.spec["gates"].values()
            for row in gate["criteria"]
            for name in row["checks"]
        }

    def test_passing_probes_do_not_approve_the_product(self):
        result = evaluate(self.spec, self.checks)
        self.assertEqual(result["quality_prerequisite"], "BLOCKED")
        states = result["gates"]
        self.assertEqual(states["Architecture"]["prototype_implementation"], "PASS")
        self.assertEqual(states["Product"]["prototype_implementation"], "NOT TESTED")
        self.assertTrue(all(row["integrated_implementation"] == row["adoption"] == "BLOCKED"
                            for row in states.values()))

    def test_failing_probe_takes_precedence_over_an_open_dependency(self):
        self.checks["d3d12-validation"]["status"] = "FAIL"
        result = evaluate(self.spec, self.checks)
        self.assertEqual(result["gates"]["Performance"]["integrated_implementation"], "FAIL")
        self.assertEqual(result["quality_prerequisite"], "FAIL")

    def test_not_tested_and_blocked_are_distinct(self):
        self.assertEqual(verdict([]), "NOT TESTED")
        self.assertEqual(verdict(["PASS", "NOT TESTED"]), "NOT TESTED")
        self.assertEqual(verdict(["NOT TESTED", "BLOCKED"]), "BLOCKED")
        with self.assertRaisesRegex(ValueError, "Unknown quality gate status"):
            verdict(["passed"])


if __name__ == "__main__":
    unittest.main()

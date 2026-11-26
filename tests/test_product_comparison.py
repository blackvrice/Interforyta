import copy
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from compare_product_baseline import aggregate, compare_pair, decision, POLICY, METRICS


def receipt(ms, native_bytes, resources):
    return {"frame_count": 120, "compared_pixels": 14726400,
            "workloads_ms": {workload: {metric: {q: ms for q in ("p50", "p95", "p99")} for metric in METRICS}
                             for workload in ("steady", "popup_open", "popup_close")},
            "memory": {"native_resources": {"peak": resources}, "native_resource_bytes": {"peak": native_bytes},
                       "private_bytes": {"peak": 100 * 1024 * 1024}}}


def groups(candidate_ms=7):
    fresh = receipt(10, 1024, 4); reuse = receipt(candidate_ms, 1024 + 3 * 1024 * 1024, 7)
    pair = compare_pair(fresh, reuse)
    result = {"pairs": [copy.deepcopy(pair) for _ in range(4)]}
    result["paired_aggregate"] = aggregate(result["pairs"])
    return {"settings-hardware": copy.deepcopy(result), "settings-warp": copy.deepcopy(result)}


class ProductComparisonTests(unittest.TestCase):
    def test_pairing_and_policy(self):
        data = groups()
        self.assertEqual(data["settings-hardware"]["paired_aggregate"]["steady"]["record_ms"]["p50"]["median_change_percent"], -30)
        self.assertEqual(decision(data, 4)["status"], "adopt_opt_in")
        self.assertEqual(decision(data, 3)["status"], "diagnostic_only")
        self.assertEqual(decision(groups(9.9), 4)["status"], "not_adopted")

    def test_memory_and_pair_count(self):
        data = groups(); data["settings-warp"]["pairs"][0]["memory_peak_delta"]["native_resource_bytes"] = POLICY["max_native_added_bytes"] + 1
        self.assertEqual(decision(data, 4)["status"], "not_adopted")
        data = groups(); data["settings-hardware"]["paired_aggregate"]["steady"]["record_ms"]["p50"]["improved_pairs"] = 2
        self.assertEqual(decision(data, 4)["status"], "not_adopted")

    def test_reject_disparate_workloads(self):
        fresh, reuse = receipt(10, 0, 4), receipt(7, 0, 7)
        reuse["compared_pixels"] -= 1
        with self.assertRaises(ValueError): compare_pair(fresh, reuse)


if __name__ == "__main__":
    unittest.main()

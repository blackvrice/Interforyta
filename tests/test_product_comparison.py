import copy
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from compare_product_baseline import aggregate, compare_pair, decision, POLICY, METRICS, upload_pair, upload_decision, UPLOAD_POLICY, command_pair, command_decision, COMMAND_POLICY, preparation_pair, preparation_decision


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

    def test_upload_candidate_policy(self):
        fresh = receipt(10, 1024, 4); reuse = receipt(7, 1024 + 1024 * 1024, 7)
        for data, created, reused in ((fresh, 240, 0), (reuse, 40, 200)):
            for group in data["workloads_ms"].values(): group["upload_ms"] = group["record_ms"].copy()
            data["upload_workload_buffers"] = {"total_upload_created":created,"total_upload_reused":reused}
            data["upload_working_set"] = {"retained_upload_buffers":3,"retained_upload_bytes":1024}
        pair = upload_pair(fresh, reuse)
        group = {"pairs": [copy.deepcopy(pair) for _ in range(4)]}
        group["paired_aggregate"] = aggregate(group["pairs"])
        data = {"settings-warp":copy.deepcopy(group),"settings-hardware":copy.deepcopy(group)}
        self.assertEqual(upload_decision(data,4)["apps"]["settings"]["status"], "adopt_opt_in")
        data["settings-warp"]["pairs"][0]["upload_workload"]["reuse_percent"] = UPLOAD_POLICY["min_workload_reuse_percent"] - 1
        self.assertEqual(upload_decision(data,4)["apps"]["settings"]["status"], "not_adopted")
        reuse["upload_workload_buffers"]["total_upload_created"] += 1
        with self.assertRaises(ValueError): upload_pair(fresh,reuse)

    def test_reject_disparate_workloads(self):
        fresh, reuse = receipt(10, 0, 4), receipt(7, 0, 7)
        reuse["compared_pixels"] -= 1
        with self.assertRaises(ValueError): compare_pair(fresh, reuse)

    def test_command_list_acceptance_and_whole_cycle(self):
        fresh, reuse = receipt(10, 1024, 4), receipt(7, 1024 + 65536, 5)
        for data, created, reused, retained in ((fresh, 120, 0, 0), (reuse, 20, 100, 1)):
            data["command_workload_lists"] = {"total_command_created": created, "total_command_reused": reused}
            data["retained_command_lists"] = retained
            data["cycle_wall_ms"] = {"p50": 20}
            data["process_cpu_ms_per_cycle"] = {"p50": 0, "mean": 20}
        pair = command_pair(fresh, reuse)
        group = {"pairs": [copy.deepcopy(pair) for _ in range(4)]}
        group["paired_aggregate"] = aggregate(group["pairs"])
        data = {"settings-warp": copy.deepcopy(group), "settings-hardware": copy.deepcopy(group)}
        self.assertEqual(command_decision(data, 4)["apps"]["settings"]["status"], "adopt_opt_in")
        self.assertEqual(command_decision(data, 1)["apps"]["settings"]["status"], "diagnostic_only")
        for p in data["settings-warp"]["pairs"]:
            p["cycle_scope"]["process_cpu_ms_per_cycle"]["change_percent"] = COMMAND_POLICY["max_process_cpu_mean_regression_percent"] + 1
        report = command_decision(data, 4)["apps"]["settings"]
        self.assertEqual(report["status"], "not_adopted")
        self.assertFalse(report["checks"]["whole_cycle_cost"])
        reuse["command_workload_lists"]["total_command_created"] += 1
        with self.assertRaises(ValueError): command_pair(fresh, reuse)

    def test_preparation_policy_keeps_native_workload(self):
        fresh, reuse = receipt(10, 1024, 4), receipt(6, 1024, 4)
        for data, hits in ((fresh,0),(reuse,120)):
            for label,work in data["workloads_ms"].items():
                work["prepare_ms"] = work["record_ms"].copy()
                work["layout_ms"] = {q: None if label=="steady" else 0.01 if hits==0 else 0.004 for q in ("p50","p95","p99")}
            data["cycle_wall_ms"]={"p50":100};data["process_cpu_ms_per_cycle"]={"mean":20}
            data["preparation"]={"clipped_glyph_quads":0,"prepared_geometry_reused":hits,"layout_cache_hit":80 if hits else 0,"layout_frames":80,
                "working_set":{"retained_geometry_entries":2 if hits else 0,"retained_geometry_bytes":1024 if hits else 0,"retained_layout_entries":2 if hits else 0},
                "workload_counters":{"draw_calls":240,"scissor_calls":0,"geometry_upload_bytes":1024,"texture_upload_bytes":0,"submissions":120}}
        for candidate in ("geometry","layout","batch"):
            pair=preparation_pair(fresh,reuse,candidate);group={"pairs":[copy.deepcopy(pair) for _ in range(4)]};group["paired_aggregate"]=aggregate(group["pairs"])
            data={"settings-hardware":copy.deepcopy(group),"settings-warp":copy.deepcopy(group)}
            self.assertEqual(preparation_decision(data,4,candidate)["apps"]["settings"]["status"],"diagnostic_only" if candidate=="batch" else "adopt_opt_in")
        reuse["preparation"]["workload_counters"]["geometry_upload_bytes"]+=1
        with self.assertRaises(ValueError):preparation_pair(fresh,reuse,"geometry")


if __name__ == "__main__":
    unittest.main()

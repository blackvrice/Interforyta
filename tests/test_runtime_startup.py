import copy
import math
from pathlib import Path
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import runtime_startup as runtime


class StartupTests(unittest.TestCase):
    def good(self):
        record = dict(exit_code=0, failure=None, ready_markers_ms=[12.0], process_wall_ms=20.0,
            source_changed_during_run=False, executable_changed_during_run=False)
        host = dict(schema_version=1, case_id="r1-launch-to-observed-update-v1", framework="qt-quick", complete=True,
            native_visible=True, width=1440, height=900, model_latency_ms=42, shown_latency="Latency: 42 ms",
            count=100000, body_px=18, columns=4, medium_px=20, component_instances=4, rows=12, ticks=3,
            capture_after_marker=True, host_entry_to_observed_ms=10.0, gpu_ms=None, ttfi_ms=None, input_to_display_ms=None)
        return record, host

    def test_nearest_rank_and_sample_standard_deviation(self):
        data = runtime.distribution(list(range(1, 11)))
        self.assertEqual((data["n"], data["p50"], data["p95"], data["p99"]), (10, 5, 10, 10))
        self.assertAlmostEqual(data["sample_stdev"], math.sqrt(55 / 6))
        self.assertIsNone(runtime.distribution([1])["sample_stdev"])

    def test_bad_observations_do_not_become_percentiles(self):
        for values in [[], [0], [-1], [True], [float("nan")], [float("inf")]]:
            with self.subTest(values=values), self.assertRaises(ValueError):
                runtime.distribution(values)

    def test_schedule_rotates_without_losing_samples(self):
        names = list(runtime.FRAMEWORKS)
        plan = runtime.schedule(names, 10)
        self.assertEqual(len(plan), 40)
        for name in names:
            self.assertEqual(sum(f == name for _, f in plan), 10)
        self.assertEqual([f for r, f in plan if r == 1], names[1:] + names[:1])

    def test_marker_is_received_before_process_exit(self):
        code = "import time; print('noise'); print('" + runtime.MARKER + "',flush=True); time.sleep(0.3)"
        result = runtime.execute([sys.executable, "-c", code], 5)
        self.assertEqual(result["exit_code"], 0)
        self.assertEqual(len(result["ready_markers_ms"]), 1)
        self.assertGreater(result["process_wall_ms"] - result["ready_markers_ms"][0], 100)

    def test_exit_success_alone_or_duplicate_marker_is_not_ready(self):
        record, host = self.good()
        for markers in [[], [1, 2], [0], [float("nan")], [-1]]:
            with self.assertRaises(ValueError):
                runtime.validate({**record, "ready_markers_ms": markers}, host, "qt-quick")

    def test_failed_or_changed_process_rejected(self):
        record, host = self.good()
        runtime.validate(record, host, "qt-quick")
        for change in [dict(exit_code=1), dict(failure="timeout"), dict(source_changed_during_run=True), dict(executable_changed_during_run=True)]:
            with self.assertRaises(ValueError):
                runtime.validate({**record, **change}, host, "qt-quick")

    def test_wrong_window_or_stale_binding_cannot_emit_valid_sample(self):
        record, host = self.good()
        for change in [dict(complete=False), dict(native_visible=False), dict(width=800), dict(model_latency_ms=24),
                       dict(shown_latency="Latency: 24 ms"), dict(rows=0), dict(rows=100000), dict(count=10000),
                       dict(body_px=16), dict(columns=3), dict(ticks=2), dict(capture_after_marker=False)]:
            with self.subTest(change=change), self.assertRaises(ValueError):
                runtime.validate(record, {**host, **change}, "qt-quick")

    def test_missing_metadata_rejected(self):
        record, host = self.good()
        for key in ["framework", "gpu_ms", "input_to_display_ms"]:
            changed = copy.deepcopy(host)
            del changed[key]
            with self.assertRaises(ValueError):
                runtime.validate(record, changed, "qt-quick")

    def test_impossible_chronology_rejected(self):
        record, host = self.good()
        with self.assertRaises(ValueError):
            runtime.validate({**record, "ready_markers_ms": [30]}, host, "qt-quick")
        with self.assertRaises(ValueError):
            runtime.validate(record, {**host, "host_entry_to_observed_ms": 30}, "qt-quick")

    def test_failure_and_missing_framework_are_not_silently_replaced(self):
        records = [dict(framework=f, status="passed", round=1, launch_to_observed_marker_ms=2,
            host_entry_to_observed_ms=1) for f in runtime.FRAMEWORKS]
        self.assertEqual(runtime.summarize(records, 1)["status"], "passed")
        records[0]["status"] = "failed"
        summary = runtime.summarize(records, 1)
        self.assertEqual(summary["status"], "failed")
        self.assertEqual(summary["results"][0]["excluded_failures"], [1])
        self.assertIsNone(summary["results"][0]["launch_to_observed_marker_ms"])
        self.assertEqual(runtime.summarize(records[1:], 1)["status"], "failed")


if __name__ == "__main__":
    unittest.main()

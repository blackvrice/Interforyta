import copy
from pathlib import Path
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import runtime_list as runtime


def fixture(count=10000):
    rows = []
    for cycle in range(5):
        for op, name in enumerate(runtime.OPERATIONS):
            version = cycle + (op >= 2)
            at_end = op < 3
            rows.append(dict(cycle=cycle, operation=name, warmup=cycle < 2, dispatch_ms=0.1,
                observed_ms=1000 if cycle < 2 else 0.4, ticks=1, rows=12,
                first=count-12 if at_end else 0, last=count-1 if at_end else 11,
                selected=0 if op in (0, 4) else count-1, version=version,
                scroll_y=count*40-400 if at_end else 0, last_y=676 if at_end else 756,
                last_h=40, list_y=316, list_h=400,
                last_label=(f"Updated Item {count-1} #{version}" if version else f"Item {count-1}") if at_end else "Item 11"))
    return dict(schema_version=1, case_id="r2-list-request-observed-v1", framework="qt-quick", complete=True,
        count=count, pilot=True, warmup_cycles=2, sample_cycles=3, final_version=5, width=1440, height=900,
        body_px=18, columns=4, medium_px=20, viewport_height=400, row_height=40, samples=rows,
        gpu_ms=None, cpu_frame_ms=None, input_to_display_ms=None)


class ListRuntimeTests(unittest.TestCase):
    def test_registered_pilot_contract_accepts_both_actual_counts(self):
        for count in (10000, 100000):
            self.assertEqual(len(runtime.validate(fixture(count), "qt-quick", count, True)), 25)

    def test_changed_counter_with_stale_text_is_rejected(self):
        data = fixture()
        data["samples"][7]["last_label"] = "Updated Item 9999 #1"
        with self.assertRaisesRegex(ValueError, "stale"):
            runtime.validate(data, "qt-quick", 10000, True)

    def test_repeated_selection_cannot_be_accepted_as_new_input(self):
        data = fixture()
        data["samples"][5]["selected"] = 9999
        with self.assertRaisesRegex(ValueError, "selection"):
            runtime.validate(data, "qt-quick", 10000, True)

    def test_cached_offscreen_end_or_wrong_scroll_is_rejected(self):
        for change in [dict(last_y=740), dict(scroll_y=0), dict(last=9998), dict(last_h=0)]:
            data = fixture()
            data["samples"][0].update(change)
            with self.assertRaises(ValueError):
                runtime.validate(data, "qt-quick", 10000, True)

    def test_nonfinite_or_impossible_intervals_are_rejected(self):
        for change in [dict(dispatch_ms=0), dict(observed_ms=float("nan")), dict(scroll_y=float("inf")),
                       dict(dispatch_ms=2000), dict(observed_ms=5001), dict(ticks=0), dict(rows=100000)]:
            data = fixture()
            data["samples"][0].update(change)
            with self.assertRaises(ValueError):
                runtime.validate(data, "qt-quick", 10000, True)

    def test_wrong_order_warmup_or_missing_sample_is_rejected(self):
        original = fixture()
        for key, value in [("cycle", 1), ("operation", "update_selected"), ("warmup", False)]:
            data = copy.deepcopy(original)
            data["samples"][0][key] = value
            with self.assertRaises(ValueError):
                runtime.validate(data, "qt-quick", 10000, True)
        original["samples"].pop()
        with self.assertRaises(ValueError):
            runtime.validate(original, "qt-quick", 10000, True)

    def test_wrong_count_or_incomplete_fixture_is_rejected(self):
        for change in [dict(count=100000), dict(complete=False), dict(final_version=1), dict(body_px=16)]:
            with self.assertRaises(ValueError):
                runtime.validate({**fixture(), **change}, "qt-quick", 10000, True)

    def test_warmup_values_are_retained_but_excluded_from_statistics(self):
        data = fixture()
        stats = runtime.statistics_for(data["samples"])
        self.assertEqual(len(data["samples"]), 25)
        for result in stats:
            self.assertEqual(result["observed_ms"]["n"], 3)
            self.assertEqual(result["observed_ms"]["p99"], 0.4)

    def test_schedule_has_three_fresh_processes_per_pair(self):
        plan = runtime.schedule(list(runtime.FRAMEWORKS), [10000, 100000], 3)
        self.assertEqual(len(plan), 24)
        self.assertEqual(len(set(plan)), 24)
        self.assertEqual(plan[8:10], [(2, "slint", 100000), (2, "slint", 10000)])
        for name in runtime.FRAMEWORKS:
            for count in (10000, 100000):
                self.assertEqual(sum(f == name and c == count for _, f, c in plan), 3)

    def test_duplicate_rounds_and_missing_groups_do_not_pass(self):
        self.assertEqual(runtime.summarize([], 3)["status"], "failed")
        records = [dict(framework="qt-quick", count=10000, round=1, status="passed", statistics=[], receipt="x.json") for _ in range(3)]
        result = runtime.summarize(records, 3)
        self.assertEqual(result["status"], "failed")
        self.assertIsNone(result["results"][0]["pooled_statistics"])


if __name__ == "__main__":
    unittest.main()

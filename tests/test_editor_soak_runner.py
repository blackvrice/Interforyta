import copy
import json
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from run_editor_soak import MIB, validate


def receipt():
    baseline = dict(editor_soak="sample", editor="game", phase="baseline", seconds=0, cycles=0,
                    private_bytes=100 * MIB, working_set_bytes=110 * MIB, cpu_ticks_100ns=1000,
                    gdi=3, user=3, device_generation=1, native_resources=3, native_resource_bytes=10000,
                    native_pending=0, logical_pending=0, presents=10)
    active = dict(baseline, phase="active", seconds=5, cycles=4, private_bytes=101 * MIB, presents=30)
    end = dict(active, phase="active_end", seconds=10, cycles=8, private_bytes=102 * MIB, presents=50, cpu_ticks_100ns=1000000)
    idle = dict(end, phase="idle_end", seconds=12, cpu_ticks_100ns=1005000)
    summary = dict(editor_soak="passed", editor="game", adapter="Microsoft Basic Render Driver", validation=True,
                   active_seconds=10, idle_seconds=2, warmup_cycles=4, cycles=8, compared_pixels=8000,
                   native_resources_stable=True, handles_stable=True, close=True, active_presents=40, idle_presents=0,
                   private_peak_growth_bytes=2 * MIB, private_tail_growth_bytes=2 * MIB, private_final_growth_bytes=2 * MIB,
                   idle_cpu_percent_one_core=.025)
    return [baseline, active, end, idle, summary]


class EditorSoakReceiptTests(unittest.TestCase):
    def check(self, rows):
        return validate("\n".join(json.dumps(row) for row in rows), "game", "warp", 10, 2, 4)

    def test_accept_complete_receipt(self):
        self.assertEqual(self.check(receipt())["cycles"], 8)

    def test_fixed_surface_is_diagnostic_only(self):
        rows = receipt()
        rows[-1]["surface_churn"] = False
        with self.assertRaises(ValueError):
            self.check(rows)
        result = validate("\n".join(json.dumps(row) for row in rows), "game", "warp", 10, 2, 4, fixed_surface=True)
        self.assertFalse(result["surface_churn"])

    def test_reject_resource_and_idle_drift(self):
        for index, change in ((1, {"native_resources": 4}), (2, {"native_pending": 1}),
                              (3, {"presents": 51}), (3, {"cpu_ticks_100ns": 2_000_000_000}), (2, {"gdi": 4})):
            with self.subTest(change=change):
                rows = receipt()
                rows[index].update(change)
                with self.assertRaises(ValueError):
                    self.check(rows)

    def test_reject_memory_and_incomplete_duration(self):
        original = receipt()
        rows = copy.deepcopy(original)
        rows[1]["private_bytes"] = 165 * MIB
        rows[-1]["private_peak_growth_bytes"] = 65 * MIB
        with self.assertRaises(ValueError):
            self.check(rows)
        for field, value in (("active_seconds", 9), ("idle_seconds", 1), ("validation", False), ("close", False)):
            with self.subTest(field=field):
                rows = copy.deepcopy(original)
                rows[-1][field] = value
                with self.assertRaises(ValueError):
                    self.check(rows)


if __name__ == "__main__":
    unittest.main()

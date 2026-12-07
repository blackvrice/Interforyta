"""P35-00: P26-03 Offscreen 기준선 원자료 무결성(SHA-256) 및 조건별 분리 회귀 비교 테스트."""

import json
from pathlib import Path
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import benchmark_regression_compare as cmp_tool  # noqa: E402


class P35BaselineIntegrityAndCompareTests(unittest.TestCase):
    def test_01_p26_baseline_seal_immutable_sha256(self) -> None:
        ok, errs = cmp_tool.verify_seal(cmp_tool.DEFAULT_SEAL)
        self.assertTrue(ok, f"P26-03 baseline seal failed: {errs}")

    def test_02_same_condition_pass_and_regression_detection(self) -> None:
        base = {
            "adapter": "Hardware",
            "validation": False,
            "measurement_mode": "offscreen_with_readback",
            "cpu_1k_controls_ms": {"p50": 0.22},
            "gpu_4k_ui_ms": None,
        }
        cand_ok = {
            "adapter": "Hardware",
            "validation": False,
            "measurement_mode": "offscreen_with_readback",
            "cpu_1k_controls_ms": {"p50": 0.24},
            "gpu_4k_ui_ms": None,
        }
        res_ok = cmp_tool.compare_reports(base, cand_ok, max_regression_pct=25.0)
        self.assertTrue(res_ok["same_condition"])
        self.assertTrue(res_ok["passed"])

        cand_bad = {
            "adapter": "Hardware",
            "validation": False,
            "measurement_mode": "offscreen_with_readback",
            "cpu_1k_controls_ms": {"p50": 0.40},
        }
        res_bad = cmp_tool.compare_reports(base, cand_bad, max_regression_pct=25.0)
        self.assertFalse(res_bad["passed"])
        self.assertEqual(len(res_bad["regressions"]), 1)

    def test_03_cross_mode_condition_separated_not_mixed(self) -> None:
        base = {
            "adapter": "Hardware",
            "validation": False,
            "measurement_mode": "offscreen_with_readback",
            "gpu_1080p_ui_ms": {"p50": 9.71},
        }
        cand_native = {
            "adapter": "Hardware",
            "validation": False,
            "measurement_mode": "native_swapchain_present",
            "gpu_1080p_ui_ms": {"p50": 1.20},
        }
        res = cmp_tool.compare_reports(base, cand_native)
        self.assertFalse(res["same_condition"])
        self.assertEqual(res["rows"][0]["status"], "separated_condition")
        md = cmp_tool.format_markdown(res)
        self.assertIn("SEPARATED", md)

    def test_04_cli_verify_and_compare_real_p26_files(self) -> None:
        hw = ROOT / "benchmarks/results/phase26/2026-12-07/win-gtx1660s-1080p-4k/hardware_gtx1660s.json"
        with tempfile.TemporaryDirectory(prefix="gui_p35_00_") as tmp:
            out_md = Path(tmp) / "report.md"
            rc = cmp_tool.main(["--verify-seal", "--compare", str(hw), str(hw), "--out-md", str(out_md)])
            self.assertEqual(rc, 0)
            self.assertTrue(out_md.is_file())
            self.assertIn("PASS", out_md.read_text(encoding="utf-8"))


if __name__ == "__main__":
    unittest.main()

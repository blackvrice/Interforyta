"""P18-16 Windows 성능 후보 최종 채택 판정 단위 테스트."""

from __future__ import annotations

import json
import sys
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(REPO_ROOT / "tools"))

import verify_p18_windows_adoption as mod


class P18WindowsAdoptionTest(unittest.TestCase):
    def test_all_sealed_sources_exist_and_hash(self) -> None:
        manifest = mod.build_decision_manifest(REPO_ROOT)
        self.assertEqual(len(manifest["sealed_sources"]), 8)
        for key, info in manifest["sealed_sources"].items():
            self.assertEqual(len(info["sha256"]), 64, f"invalid sha256 for {key}")
            self.assertGreater(info["bytes"], 0)

    def test_rejected_candidates_remain_rejected(self) -> None:
        manifest = mod.build_decision_manifest(REPO_ROOT)
        decisions = {c["id"]: c["decision"] for c in manifest["candidates"]}
        self.assertEqual(decisions["CAND-08-command-list-reuse"], "rejected")
        self.assertEqual(decisions["CAND-09-clipped-glyph-batching"], "rejected")
        self.assertEqual(decisions["CAND-10-settings-layout-reuse"], "rejected")
        self.assertEqual(decisions["CAND-01-event-driven-startup-idle"], "adopt_default")
        self.assertEqual(decisions["CAND-02-gxmlc-incremental-cache-worker"], "adopt_default")
        self.assertEqual(decisions["CAND-03-core-incremental-layout-cache"], "adopt_opt_in")

    def test_sealed_manifest_matches_generated(self) -> None:
        sealed = REPO_ROOT / "benchmarks/results/phase18/2026-12-02/win-adoption-decision-01/adoption_decision_manifest.json"
        self.assertTrue(sealed.is_file(), "sealed adoption decision manifest missing")
        existing = json.loads(sealed.read_text(encoding="utf-8"))
        current = mod.build_decision_manifest(REPO_ROOT)
        self.assertEqual(existing, current)


if __name__ == "__main__":
    unittest.main()

#!/usr/bin/env python3
"""v0.4.0 (P11-25) 5종 Windows 제품군 통합 매니페스트 단위 테스트."""

from __future__ import annotations

import json
import sys
import tempfile
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(REPO_ROOT / "tools"))

import verify_v040_product_suite as verifier  # noqa: E402


class V040ProductSuiteTest(unittest.TestCase):
    def test_sealed_manifest_passes(self) -> None:
        errors = verifier.check_manifest(verifier.DEFAULT_MANIFEST_PATH)
        self.assertEqual(errors, [], f"Sealed v0.4.0 manifest failed: {errors}")

    def test_tampered_manifest_rejected(self) -> None:
        data = json.loads(verifier.DEFAULT_MANIFEST_PATH.read_text(encoding="utf-8"))
        data["physical_gpu_product_suite"]["app_count"] = 3
        with tempfile.TemporaryDirectory() as tmp:
            p = Path(tmp) / "tampered.json"
            p.write_text(json.dumps(data, indent=2), encoding="utf-8")
            errors = verifier.check_manifest(p)
            self.assertTrue(any("manifest_sha256 mismatch" in e for e in errors))
            self.assertTrue(any("Expected 5 physical GPU" in e for e in errors))


if __name__ == "__main__":
    unittest.main()

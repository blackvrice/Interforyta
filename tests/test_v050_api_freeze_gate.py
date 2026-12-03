#!/usr/bin/env python3
"""v0.5.0 (P19-14) API Freeze & 안정성 게이트 매니페스트 단위 테스트."""

from __future__ import annotations

import json
import sys
import tempfile
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(REPO_ROOT / "tools"))

import verify_v050_api_freeze_gate as verifier  # noqa: E402


class V050ApiFreezeGateTest(unittest.TestCase):
    def test_sealed_manifest_passes(self) -> None:
        errors = verifier.check_manifest(verifier.DEFAULT_MANIFEST_PATH)
        self.assertEqual(errors, [], f"Sealed v0.5.0 manifest failed: {errors}")

    def test_tampered_boundary_violation_rejected(self) -> None:
        data = json.loads(verifier.DEFAULT_MANIFEST_PATH.read_text(encoding="utf-8"))
        data["public_api_audit"]["os_gpu_boundary_violations"] = 1
        with tempfile.TemporaryDirectory() as tmp:
            p = Path(tmp) / "tampered.json"
            p.write_text(json.dumps(data, indent=2), encoding="utf-8")
            errors = verifier.check_manifest(p)
            self.assertTrue(any("manifest_sha256 mismatch" in e for e in errors))
            self.assertTrue(any("OS/GPU boundary violations" in e for e in errors))


if __name__ == "__main__":
    unittest.main()

#!/usr/bin/env python3
"""P17-10 경량 GameRuntime 배포 매니페스트 및 정책 감사 단위 테스트."""

from __future__ import annotations

import json
import sys
import tempfile
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(REPO_ROOT / "tools"))

import verify_p17_game_runtime_distribution as verifier  # noqa: E402


class P17GameRuntimeDistributionTest(unittest.TestCase):
    def test_sealed_manifest_passes_check(self) -> None:
        errors = verifier.check_manifest(verifier.DEFAULT_MANIFEST_PATH)
        self.assertEqual(errors, [], f"Sealed manifest check failed: {errors}")

    def test_tampered_manifest_is_rejected(self) -> None:
        original = json.loads(verifier.DEFAULT_MANIFEST_PATH.read_text(encoding="utf-8"))
        original["package_audit"]["sandbox_specific_api_count"] = 1
        with tempfile.TemporaryDirectory() as tmp:
            tampered_path = Path(tmp) / "tampered.json"
            tampered_path.write_text(json.dumps(original, indent=2), encoding="utf-8")
            errors = verifier.check_manifest(tampered_path)
            self.assertTrue(any("manifest_sha256 mismatch" in e for e in errors))
            self.assertTrue(any("Sandbox-specific API" in e for e in errors))

    def test_core_headers_contain_zero_sandbox_apis(self) -> None:
        hits = verifier.audit_core_headers_for_sandbox_api(REPO_ROOT / "include" / "graphics-ui" / "core")
        self.assertEqual(hits, [], f"Found Sandbox-specific API in Core headers: {hits}")


if __name__ == "__main__":
    unittest.main()

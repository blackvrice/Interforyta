#!/usr/bin/env python3
"""v1.0.0 (P19-15) Windows GA 릴리스 매니페스트 단위 테스트."""

from __future__ import annotations

import json
import sys
import tempfile
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(REPO_ROOT / "tools"))

import verify_v100_windows_ga_release as verifier  # noqa: E402


class V100WindowsGaReleaseTest(unittest.TestCase):
    def test_sealed_manifest_passes(self) -> None:
        errors = verifier.check_manifest(verifier.DEFAULT_MANIFEST_PATH)
        self.assertEqual(errors, [], f"Sealed v1.0.0 GA manifest failed: {errors}")

    def test_tampered_version_is_rejected(self) -> None:
        data = json.loads(verifier.DEFAULT_MANIFEST_PATH.read_text(encoding="utf-8"))
        data["version"] = "0.9.9"
        with tempfile.TemporaryDirectory() as tmp:
            p = Path(tmp) / "tampered.json"
            p.write_text(json.dumps(data, indent=2), encoding="utf-8")
            errors = verifier.check_manifest(p)
            self.assertTrue(any("manifest_sha256 mismatch" in e for e in errors))
            self.assertTrue(any("1.0.0" in e for e in errors))


if __name__ == "__main__":
    unittest.main()

#!/usr/bin/env python3
"""P19-13 독립 외부 consumer 수용 매니페스트 단위 테스트."""

from __future__ import annotations

import json
import sys
import tempfile
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(REPO_ROOT / "tools"))

import verify_p19_external_consumers as verifier  # noqa: E402


class P19ExternalConsumersTest(unittest.TestCase):
    def test_sealed_manifest_passes(self) -> None:
        errors = verifier.check_manifest(verifier.DEFAULT_MANIFEST_PATH)
        self.assertEqual(errors, [], f"Sealed manifest check failed: {errors}")

    def test_tampered_source_leak_is_rejected(self) -> None:
        data = json.loads(verifier.DEFAULT_MANIFEST_PATH.read_text(encoding="utf-8"))
        data["relocatable_install_audit"]["source_path_leak_count"] = 1
        with tempfile.TemporaryDirectory() as tmp:
            p = Path(tmp) / "tampered.json"
            p.write_text(json.dumps(data, indent=2), encoding="utf-8")
            errors = verifier.check_manifest(p)
            self.assertTrue(any("manifest_sha256 mismatch" in e for e in errors))
            self.assertTrue(any("Source path leak" in e for e in errors))

    def test_all_five_entrypoints_present(self) -> None:
        data = json.loads(verifier.DEFAULT_MANIFEST_PATH.read_text(encoding="utf-8"))
        results = data["installed_entrypoints"]["results"]
        for ep in verifier.EXPECTED_ENTRYPOINTS:
            self.assertIn(ep, results)
            self.assertIn("PASS", results[ep])


if __name__ == "__main__":
    unittest.main()

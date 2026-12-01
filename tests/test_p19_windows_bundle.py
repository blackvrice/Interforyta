#!/usr/bin/env python3
"""P19-09: 포터블 배포 번들 MANIFEST.sha256.json 무결성·변조·누락·경로 탈출 거부 단위 테스트."""

from __future__ import annotations

import json
import sys
import tempfile
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(REPO_ROOT / "tools"))

import package_windows_bundle as pkg  # noqa: E402


class TestWindowsBundleManifest(unittest.TestCase):
    def _make_valid_bundle(self, root: Path) -> Path:
        f1 = root / "bin" / "hello.txt"
        f1.parent.mkdir(parents=True, exist_ok=True)
        f1.write_bytes(b"graphicsui-release-artifact\n")
        manifest = {
            "schema_version": 1,
            "files": [
                {
                    "path": "bin/hello.txt",
                    "bytes": f1.stat().st_size,
                    "sha256": pkg.sha256_file(f1),
                }
            ],
        }
        (root / "MANIFEST.sha256.json").write_text(json.dumps(manifest), encoding="utf-8")
        return root

    def test_valid_manifest_passes(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = self._make_valid_bundle(Path(tmp))
            ok, errs = pkg.verify_manifest(root)
            self.assertTrue(ok, errs)
            self.assertEqual(errs, [])

    def test_tampered_file_is_rejected(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = self._make_valid_bundle(Path(tmp))
            (root / "bin" / "hello.txt").write_bytes(b"graphicsui-release-artifacX\n")
            ok, errs = pkg.verify_manifest(root)
            self.assertFalse(ok)
            self.assertTrue(any("SHA-256 mismatch" in e for e in errs), errs)

    def test_missing_and_unmanifested_files_are_rejected(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = self._make_valid_bundle(Path(tmp))
            (root / "bin" / "hello.txt").unlink()
            (root / "extra.txt").write_text("rogue", encoding="utf-8")
            ok, errs = pkg.verify_manifest(root)
            self.assertFalse(ok)
            self.assertTrue(any("Missing file" in e for e in errs), errs)
            self.assertTrue(any("Unexpected unmanifested file" in e for e in errs), errs)

    def test_path_traversal_is_rejected(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = self._make_valid_bundle(Path(tmp))
            manifest = {
                "schema_version": 1,
                "files": [{"path": "../escape.txt", "bytes": 1, "sha256": "0" * 64}],
            }
            (root / "MANIFEST.sha256.json").write_text(json.dumps(manifest), encoding="utf-8")
            ok, errs = pkg.verify_manifest(root)
            self.assertFalse(ok)
            self.assertTrue(any("traversal" in e for e in errs), errs)


if __name__ == "__main__":
    unittest.main()

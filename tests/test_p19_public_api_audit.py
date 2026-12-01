#!/usr/bin/env python3
"""P19-10: 공개 API 감사기(tools/audit_public_api.py) 정상 통과 및 경계/CP949 위반 거부 단위 테스트."""

from __future__ import annotations

import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(REPO_ROOT / "tools"))

import audit_public_api as audit  # noqa: E402


class TestPublicApiAudit(unittest.TestCase):
    def test_repository_passes_strict_check(self) -> None:
        proc = subprocess.run(
            [sys.executable, str(REPO_ROOT / "tools" / "audit_public_api.py"), "--check"],
            cwd=REPO_ROOT,
            capture_output=True,
            text=True,
        )
        self.assertEqual(proc.returncode, 0, proc.stdout + proc.stderr)
        self.assertIn("Public API audit PASS", proc.stdout)

    def test_forbidden_os_include_and_native_token_rejected(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            hdr = Path(tmp) / "bad_os.hpp"
            hdr.write_text(
                "#pragma once\n"
                "#include <windows.h>\n"
                "namespace graphics_ui::core {\n"
                "struct Bad { HWND handle; };\n"
                "}\n",
                encoding="utf-8",
            )
            _, errs = audit.scan_core_header(hdr)
            self.assertTrue(any("forbidden OS/GPU/UI include" in e for e in errs), errs)
            self.assertTrue(any("forbidden native type 'HWND'" in e for e in errs), errs)

    def test_cp949_trailing_non_ascii_comment_rejected(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            hdr = Path(tmp) / "bad_cp949.hpp"
            hdr.write_text(
                "#pragma once\n"
                "namespace graphics_ui::core {\n"
                "// 마침표 없는 한글 주석\n"
                "struct Good {};\n"
                "}\n",
                encoding="utf-8",
            )
            _, errs = audit.scan_core_header(hdr)
            self.assertTrue(any("CP949 hazard" in e for e in errs), errs)


if __name__ == "__main__":
    unittest.main()

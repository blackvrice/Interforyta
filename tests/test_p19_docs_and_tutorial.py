#!/usr/bin/env python3
"""P19-11: 오프라인 API 레퍼런스 동기화, 문서 링크 무결성, 튜토리얼 스니펫 실제 빌드·실행 검증."""

from __future__ import annotations

import re
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(REPO_ROOT / "tools"))

import generate_api_docs as gen  # noqa: E402

VCVARS_BAT = r"C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat"
CMAKE_EXE = r"C:\Users\black\AppData\Local\Programs\CLion\bin\cmake\win\x64\bin\cmake.exe"
NINJA_EXE = r"C:\Users\black\AppData\Local\Programs\CLion\bin\ninja\win\x64\ninja.exe"


def extract_fenced_block(markdown_text: str, lang: str) -> str:
    m = re.search(rf"```{re.escape(lang)}\r?\n(.*?)\r?\n```", markdown_text, flags=re.DOTALL)
    if not m:
        raise AssertionError(f"Could not find fenced ```{lang} block in QUICKSTART_TUTORIAL.md")
    return m.group(1) + "\n"


class TestDocsAndTutorial(unittest.TestCase):
    def test_api_reference_sync_and_links_pass(self) -> None:
        proc = subprocess.run(
            [sys.executable, str(REPO_ROOT / "tools" / "generate_api_docs.py"), "--check"],
            cwd=REPO_ROOT,
            capture_output=True,
            text=True,
        )
        self.assertEqual(proc.returncode, 0, proc.stdout + proc.stderr)
        self.assertIn("Offline docs & link audit PASS", proc.stdout)

    def test_broken_markdown_link_is_rejected(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            doc = Path(tmp) / "broken.md"
            doc.write_text("See [missing](does_not_exist.md) for details.\n", encoding="utf-8")
            errs = gen.check_markdown_links([doc])
            self.assertTrue(any("broken link" in e for e in errs), errs)

    def test_tutorial_gxml_offline_aot_commands_work(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            out_dir = Path(tmp)
            gxml = REPO_ROOT / "examples" / "ide" / "screens" / "start_screen.gxml"
            gcss = REPO_ROOT / "examples" / "ide" / "screens" / "start_screen.gcss"
            model = REPO_ROOT / "examples" / "ide" / "screens" / "start_screen.model.json"
            out_ir = out_dir / "start_screen.guir"
            out_map = out_dir / "start_screen.sourcemap.json"

            r1 = subprocess.run(
                [sys.executable, "-B", str(REPO_ROOT / "tools" / "gxmlc.py"), "--validate", "--markup", str(gxml), "--model", str(model)],
                cwd=REPO_ROOT,
                capture_output=True,
                text=True,
            )
            self.assertEqual(r1.returncode, 0, r1.stdout + r1.stderr)

            r2 = subprocess.run(
                [
                    sys.executable,
                    "-B",
                    str(REPO_ROOT / "tools" / "gxmlc.py"),
                    "--compile-ir",
                    "--markup",
                    str(gxml),
                    "--style",
                    str(gcss),
                    "--model",
                    str(model),
                    "--output",
                    str(out_ir),
                    "--source-map",
                    str(out_map),
                ],
                cwd=REPO_ROOT,
                capture_output=True,
                text=True,
            )
            self.assertEqual(r2.returncode, 0, r2.stdout + r2.stderr)
            self.assertTrue(out_ir.is_file() and out_ir.stat().st_size > 100)
            self.assertTrue(out_map.is_file() and out_map.stat().st_size > 100)

    def test_clean_novice_tutorial_cmake_project_builds_and_runs(self) -> None:
        install_prefix = REPO_ROOT / "out" / "p19-10-install"
        if sys.platform != "win32" or not install_prefix.is_dir():
            self.skipTest("Installed Windows GraphicsUI prefix not present")

        tutorial_text = (REPO_ROOT / "docs" / "QUICKSTART_TUTORIAL.md").read_text(encoding="utf-8")
        cmake_src = extract_fenced_block(tutorial_text, "cmake")
        cpp_src = extract_fenced_block(tutorial_text, "cpp")

        with tempfile.TemporaryDirectory(prefix="graphicsui_tutorial_smoke_") as tmp:
            root = Path(tmp)
            proj = root / "src"
            bld = root / "build"
            proj.mkdir()
            (proj / "CMakeLists.txt").write_text(cmake_src, encoding="utf-8")
            (proj / "main.cpp").write_text(cpp_src, encoding="utf-8")

            bat = root / "build_and_run.bat"
            bat.write_text(
                "@echo off\r\n"
                f'call "{VCVARS_BAT}" >nul\r\n'
                f'"{CMAKE_EXE}" -S "{proj}" -B "{bld}" -G Ninja '
                f'-DCMAKE_MAKE_PROGRAM="{NINJA_EXE}" -DCMAKE_BUILD_TYPE=Release '
                f'-DCMAKE_PREFIX_PATH="{install_prefix.resolve().as_posix()}"\r\n'
                "if errorlevel 1 exit /b 1\r\n"
                f'"{CMAKE_EXE}" --build "{bld}" -j 8\r\n'
                "if errorlevel 1 exit /b 1\r\n"
                f'"{bld / "quickstart_app.exe"}"\r\n'
                "if errorlevel 1 exit /b 1\r\n",
                encoding="utf-8",
            )
            proc = subprocess.run(["cmd", "/c", str(bat)], cwd=root, capture_output=True, text=True, timeout=120)
            self.assertEqual(proc.returncode, 0, proc.stdout + proc.stderr)
            self.assertIn("GraphicsUI 0.2.0 quickstart OK (root=264x64)", proc.stdout)


if __name__ == "__main__":
    unittest.main()

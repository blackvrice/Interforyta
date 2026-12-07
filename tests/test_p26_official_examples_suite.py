"""P26-02: 19종 공식 공개 API 예제 프로젝트 스위트 정적 헤더 감사 + 독립 find_package 빌드/실행 검증."""

from pathlib import Path
import re
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parent.parent
SUITE_DIR = ROOT / "examples" / "official-suite"
INSTALL_PREFIX = ROOT / "out" / "p26-01-sdk-install"
VCVARS = Path(r"C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat")

FORBIDDEN_INCLUDE = re.compile(
    r'#\s*include\s*[<"](?:windows\.h|d3d12\.h|vulkan/|AppKit/|X11/|src/|graphics-ui/sdk/|graphics-ui/platform/)',
    re.IGNORECASE,
)


def run_msvc(cmd: str, cwd: Path) -> subprocess.CompletedProcess:
    full = f'call "{VCVARS}" >nul && {cmd}'
    return subprocess.run(full, cwd=str(cwd), shell=True, capture_output=True, text=True, check=False)


class P26OfficialExamplesSuiteTests(unittest.TestCase):
    def test_01_public_api_only_header_audit(self) -> None:
        sources = sorted(SUITE_DIR.glob("[0-9][0-9]_*.cpp"))
        self.assertEqual(len(sources), 19, f"Expected 19 official examples, found {len(sources)}")
        for src in sources:
            text = src.read_text(encoding="utf-8")
            self.assertIsNone(
                FORBIDDEN_INCLUDE.search(text),
                f"Forbidden internal/OS/GPU include detected in {src.name}",
            )

    def test_02_isolated_find_package_build_and_run_all_19(self) -> None:
        self.assertTrue(INSTALL_PREFIX.exists(), f"Installed Core SDK missing: {INSTALL_PREFIX}")
        with tempfile.TemporaryDirectory(prefix="gui_p26_suite_") as tmp:
            bld = Path(tmp) / "build"
            cfg = run_msvc(
                f'cmake -S "{SUITE_DIR}" -B "{bld}" -G Ninja -DCMAKE_BUILD_TYPE=Release '
                f'-DCMAKE_PREFIX_PATH="{INSTALL_PREFIX}"',
                ROOT,
            )
            self.assertEqual(cfg.returncode, 0, cfg.stdout + cfg.stderr)

            build = run_msvc(f'cmake --build "{bld}"', ROOT)
            self.assertEqual(build.returncode, 0, build.stdout + build.stderr)

            ctest = subprocess.run(
                ["ctest", "--test-dir", str(bld), "--output-on-failure"],
                capture_output=True, text=True, check=False,
            )
            self.assertEqual(ctest.returncode, 0, ctest.stdout + ctest.stderr)
            self.assertIn("100% tests passed", ctest.stdout)
            self.assertIn("out of 19", ctest.stdout)
            print(ctest.stdout.strip())


if __name__ == "__main__":
    unittest.main()

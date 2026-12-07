"""P34-03: 순수 C11 (.c) 독립 find_package GUI 소비자 자동화 검증."""

from pathlib import Path
import re
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parent.parent
C11_DIR = ROOT / "examples" / "c11-consumer"
CORE_INSTALL_PREFIX = ROOT / "out" / "p19-10-install"
VCVARS = Path(r"C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat")

FORBIDDEN_INCLUDE = re.compile(
    r'#\s*include\s*[<"](?:windows\.h|d3d12\.h|vulkan/|AppKit/|X11/|src/|graphics-ui/core/|graphics-ui/sdk/|graphics-ui/platform/|iostream[>"]|vector[>"]|string[>"])',
    re.IGNORECASE,
)


def run_msvc(cmd: str, cwd: Path) -> subprocess.CompletedProcess:
    full = f'call "{VCVARS}" >nul && {cmd}'
    return subprocess.run(full, cwd=str(cwd), shell=True, capture_output=True, text=True, check=False)


class P34PureC11ConsumerTests(unittest.TestCase):
    def test_01_pure_c11_source_audit(self) -> None:
        main_c = C11_DIR / "main.c"
        self.assertTrue(main_c.is_file(), "examples/c11-consumer/main.c must exist")
        self.assertEqual(list(C11_DIR.glob("*.cpp")), [], "No C++ sources allowed in pure C11 consumer")
        text = main_c.read_text(encoding="utf-8")
        self.assertIn("#ifdef __cplusplus", text)
        self.assertIn("_Static_assert", text)
        self.assertIsNone(FORBIDDEN_INCLUDE.search(text), "Forbidden C++/internal/OS header found in main.c")

    def test_02_isolated_find_package_pure_c11_build_and_run(self) -> None:
        self.assertTrue(CORE_INSTALL_PREFIX.exists(), f"Installed Core SDK missing: {CORE_INSTALL_PREFIX}")
        with tempfile.TemporaryDirectory(prefix="gui_p34_03_c11_") as tmp:
            bld = Path(tmp) / "build"
            cfg = run_msvc(
                f'cmake -S "{C11_DIR}" -B "{bld}" -G Ninja -DCMAKE_BUILD_TYPE=Release '
                f'-DCMAKE_PREFIX_PATH="{CORE_INSTALL_PREFIX}"',
                ROOT,
            )
            self.assertEqual(cfg.returncode, 0, cfg.stdout + cfg.stderr)

            build = run_msvc(f'cmake --build "{bld}" -v', ROOT)
            self.assertEqual(build.returncode, 0, build.stdout + build.stderr)
            self.assertIn("/std:c11", build.stdout + build.stderr, "MSVC /std:c11 flag must be used")

            ctest = subprocess.run(
                ["ctest", "--test-dir", str(bld), "--output-on-failure", "-V"],
                capture_output=True, text=True, check=False,
            )
            self.assertEqual(ctest.returncode, 0, ctest.stdout + ctest.stderr)
            self.assertIn("100% tests passed", ctest.stdout)
            self.assertIn("C11_GUI_CONSUMER_PASS", ctest.stdout)
            print(ctest.stdout.strip())


if __name__ == "__main__":
    unittest.main()

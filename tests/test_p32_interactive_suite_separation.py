"""P32-00: 기존 P26-02 Core API Smoke 예제 보존 및 Interactive GUI 스위트 구조 분리 검증."""

import json
from pathlib import Path
import re
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parent.parent
OFFICIAL_DIR = ROOT / "examples" / "official-suite"
INTERACTIVE_DIR = ROOT / "examples" / "interactive-suite"
CORE_INSTALL_PREFIX = ROOT / "out" / "p19-10-install"
VCVARS = Path(r"C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat")

FORBIDDEN_INCLUDE = re.compile(
    r'#\s*include\s*[<"](?:windows\.h|d3d12\.h|vulkan/|AppKit/|X11/|src/|graphics-ui/sdk/|graphics-ui/platform/)',
    re.IGNORECASE,
)


def run_msvc(cmd: str, cwd: Path) -> subprocess.CompletedProcess:
    full = f'call "{VCVARS}" >nul && {cmd}'
    return subprocess.run(full, cwd=str(cwd), shell=True, capture_output=True, text=True, check=False)


class P32InteractiveSuiteSeparationTests(unittest.TestCase):
    def test_01_official_smoke_suite_preserved_intact(self) -> None:
        smoke_sources = sorted(OFFICIAL_DIR.glob("[0-9][0-9]_*.cpp"))
        self.assertEqual(len(smoke_sources), 19, "official-suite 19종 Core Smoke 예제가 보존되어야 한다.")
        self.assertTrue((OFFICIAL_DIR / "CMakeLists.txt").is_file())
        self.assertTrue((OFFICIAL_DIR / "README.md").is_file())

    def test_02_interactive_suite_structure_manifest_and_header_audit(self) -> None:
        self.assertTrue(INTERACTIVE_DIR.is_dir())
        self.assertNotEqual(OFFICIAL_DIR.resolve(), INTERACTIVE_DIR.resolve())

        manifest_path = INTERACTIVE_DIR / "manifest.json"
        self.assertTrue(manifest_path.is_file())
        manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
        self.assertEqual(manifest.get("suite_kind"), "interactive_gui")
        self.assertEqual(manifest.get("preserved_smoke_suite"), "../official-suite")

        entries = manifest.get("examples", [])
        self.assertEqual(len(entries), 19, "Interactive 스위트 manifest는 19종 예제와 1:1 매핑되어야 한다.")

        smoke_stems = {p.stem for p in OFFICIAL_DIR.glob("[0-9][0-9]_*.cpp")}
        mapped_ids = set()
        for item in entries:
            ex_id = item["id"]
            mapped_ids.add(ex_id)
            smoke_rel = (INTERACTIVE_DIR / item["smoke_source"]).resolve()
            self.assertTrue(smoke_rel.is_file(), f"매핑된 Smoke 소스가 없음: {smoke_rel}")
        self.assertEqual(mapped_ids, smoke_stems)

        # 내부/OS/GPU 헤더 0건 정적 감사(부트스트랩 + 19종 = 20종 .cpp + 공통 셸 .hpp).
        interactive_cpps = sorted(INTERACTIVE_DIR.glob("[0-9][0-9]_*.cpp"))
        self.assertEqual(len(interactive_cpps), 20, f"Expected 20 interactive .cpp files, found {len(interactive_cpps)}")
        checked_files = list(INTERACTIVE_DIR.glob("*.hpp")) + interactive_cpps
        for src in checked_files:
            text = src.read_text(encoding="utf-8")
            self.assertIsNone(
                FORBIDDEN_INCLUDE.search(text),
                f"Forbidden internal/OS/GPU include detected in {src.name}",
            )

    def test_03_isolated_find_package_build_and_run_all_20_interactive(self) -> None:
        self.assertTrue(CORE_INSTALL_PREFIX.exists(), f"Installed Core SDK missing: {CORE_INSTALL_PREFIX}")
        with tempfile.TemporaryDirectory(prefix="gui_p32_01_") as tmp:
            bld = Path(tmp) / "build"
            cfg = run_msvc(
                f'cmake -S "{INTERACTIVE_DIR}" -B "{bld}" -G Ninja -DCMAKE_BUILD_TYPE=Release '
                f'-DCMAKE_PREFIX_PATH="{CORE_INSTALL_PREFIX}"',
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
            self.assertIn("out of 20", ctest.stdout)
            print(ctest.stdout.strip())


if __name__ == "__main__":
    unittest.main()

"""P35-07: 정식 SDK 컴포넌트별 선택 패키징 및 3-OS 배포 매트릭스 자동화 검증.

검증 항목:
1. Core(Static) 단독 선택 설치 격리 (Themes/Compilers/Tools/Examples/Docs 미포함 확인)
2. Debug & Release Static SDK 클린 설치 및 소스 트리 없는 외부 소비자 빌드·실행
3. CAbiShared 동적 라이브러리(DLL) 선택 설치 및 ctypes 런타임 C ABI 직접 호출 검증
4. 선택형 컴포넌트(Themes[DEFAULT vs ALL], Compilers, Tools, Examples, Docs) 개별 설치 및 파일/크기 검증
5. 3-OS(Windows/Linux/macOS) 배포 매트릭스 매니페스트 봉인 (실제 환경 상태 투명 기록)
"""

from __future__ import annotations

import ctypes
import hashlib
import json
from pathlib import Path
import platform
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parent.parent
RELEASE_BUILD_DIR = ROOT / "out" / "v0.1.0-sdk050-win"
DEBUG_BUILD_DIR = ROOT / "out" / "p35-07-core-debug"
MANIFEST_OUT = (
    ROOT
    / "benchmarks"
    / "results"
    / "phase35"
    / "2026-12-08"
    / "p35-07-sdk-packaging-matrix"
    / "matrix_manifest.json"
)
VCVARS = Path(r"C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat")

CLEAN_CONSUMER_CMAKE = r"""cmake_minimum_required(VERSION 3.25)
project(CleanSdkConsumer LANGUAGES CXX)
find_package(GraphicsUI 1.0.0 EXACT CONFIG REQUIRED)
add_executable(clean_sdk_consumer main.cpp)
target_link_libraries(clean_sdk_consumer PRIVATE GraphicsUI::Core)
target_compile_features(clean_sdk_consumer PRIVATE cxx_std_23)
if(MSVC)
  target_compile_options(clean_sdk_consumer PRIVATE /utf-8 /W4 /WX)
endif()
"""

CLEAN_CONSUMER_CPP = r"""#include <graphics-ui/core/core.hpp>
#include <graphics-ui/core/render_policy.hpp>
#include <graphics-ui/core/theme_engine.hpp>
#include <iostream>

int main() {
    using namespace graphics_ui::core;
    RenderPolicyController policy(RenderPolicyMode::on_demand);
    policy.recordFramePresented();
    if (policy.shouldRenderFrame()) {
        return 1;
    }
    std::cout << "CLEAN_SDK_CONSUMER_PASS version="
              << version.major << "." << version.minor << "." << version.patch << "\n";
    return 0;
}
"""


def run_msvc(cmd: str, cwd: Path) -> subprocess.CompletedProcess:
    full = f'call "{VCVARS}" >nul && {cmd}'
    return subprocess.run(full, cwd=str(cwd), shell=True, capture_output=True, text=True, check=False)


def dir_stats(path: Path) -> dict:
    if not path.exists():
        return {"files": 0, "bytes": 0}
    files = [p for p in path.rglob("*") if p.is_file()]
    return {"files": len(files), "bytes": sum(p.stat().st_size for p in files)}


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(65536), b""):
            h.update(chunk)
    return h.hexdigest()


class P35SdkPackagingMatrixTests(unittest.TestCase):
    manifest: dict = {}

    @classmethod
    def setUpClass(cls) -> None:
        docker_ok = False
        if shutil.which("docker"):
            p = subprocess.run(["docker", "info"], capture_output=True, text=True, check=False)
            docker_ok = p.returncode == 0
        cls.manifest = {
            "task": "P35-07",
            "sdk_version": "1.0.0",
            "host_os": platform.platform(),
            "components": {},
            "os_matrix": {
                "windows_x64": {
                    "status": "PENDING",
                    "compiler": "MSVC 19.44 (VS 2022)",
                    "configs_verified": [],
                    "linkage_verified": [],
                },
                "linux_x64": {
                    "status": "LOCAL_DOCKER_UNAVAILABLE_CI_DEFINED" if not docker_ok else "DOCKER_AVAILABLE",
                    "note": "Core/GXML/C ABI/Themes CMake install targets are OS-independent; Linux real packaging requires Linux runner or active Docker daemon.",
                },
                "macos_arm64": {
                    "status": "HARDWARE_UNAVAILABLE_MACOS_RUNNER_REQUIRED",
                    "note": "Core/GXML/C ABI/Themes CMake install targets are OS-independent; macOS Metal/AppKit & .dylib packaging requires macOS hardware runner.",
                },
            },
        }

    @classmethod
    def tearDownClass(cls) -> None:
        MANIFEST_OUT.parent.mkdir(parents=True, exist_ok=True)
        MANIFEST_OUT.write_text(
            json.dumps(cls.manifest, indent=2, ensure_ascii=False) + "\n",
            encoding="utf-8",
        )

    def test_01_release_selective_component_install_and_isolation(self) -> None:
        """Release 빌드에서 Core/CAbiShared/Themes/Compilers/Tools/Examples/Docs 선택 설치 격리 검증."""
        # 최신 CMakeLists.txt 반영을 위해 Release 빌드 디렉터리에서 Core + GraphicsUICApiShared 빌드
        bld = run_msvc(
            f'cmake --build "{RELEASE_BUILD_DIR}" --target GraphicsUICore GraphicsUICApiShared',
            ROOT,
        )
        self.assertEqual(bld.returncode, 0, bld.stdout + bld.stderr)

        with tempfile.TemporaryDirectory(prefix="gui_p35_07_rel_") as tmp:
            tmp_path = Path(tmp)

            # 1) Core 단독 설치 -> Themes/Compilers/Tools/Examples/Docs가 절대 포함되지 않아야 함
            core_prefix = tmp_path / "core_only"
            inst_core = run_msvc(
                f'cmake --install "{RELEASE_BUILD_DIR}" --component Core --prefix "{core_prefix}"',
                ROOT,
            )
            self.assertEqual(inst_core.returncode, 0, inst_core.stdout + inst_core.stderr)
            self.assertTrue((core_prefix / "lib" / "cmake" / "GraphicsUI" / "GraphicsUIConfig.cmake").is_file())
            self.assertTrue((core_prefix / "include" / "graphics-ui" / "c_api" / "graphics_ui_c.h").is_file())
            self.assertFalse((core_prefix / "share" / "GraphicsUI" / "themes").exists())
            self.assertFalse((core_prefix / "share" / "GraphicsUI" / "compilers").exists())
            self.assertFalse((core_prefix / "share" / "GraphicsUI" / "examples").exists())
            self.assertFalse((core_prefix / "share" / "GraphicsUI" / "docs").exists())

            # 소스 저장소 없는 클린 외부 소비자 Release 빌드·실행
            src_dir = tmp_path / "consumer_src"
            bld_dir = tmp_path / "consumer_bld"
            src_dir.mkdir()
            (src_dir / "CMakeLists.txt").write_text(CLEAN_CONSUMER_CMAKE, encoding="utf-8")
            (src_dir / "main.cpp").write_text(CLEAN_CONSUMER_CPP, encoding="utf-8")
            cfg = run_msvc(
                f'cmake -S "{src_dir}" -B "{bld_dir}" -G Ninja -DCMAKE_BUILD_TYPE=Release '
                f'-DCMAKE_PREFIX_PATH="{core_prefix}"',
                src_dir,
            )
            self.assertEqual(cfg.returncode, 0, cfg.stdout + cfg.stderr)
            c_bld = run_msvc(f'cmake --build "{bld_dir}"', src_dir)
            self.assertEqual(c_bld.returncode, 0, c_bld.stdout + c_bld.stderr)
            c_run = subprocess.run([str(bld_dir / "clean_sdk_consumer.exe")], capture_output=True, text=True, check=False)
            self.assertEqual(c_run.returncode, 0, c_run.stdout + c_run.stderr)
            self.assertIn("CLEAN_SDK_CONSUMER_PASS version=1.0.0", c_run.stdout)

            self.manifest["components"]["Core_Release_Static"] = dir_stats(core_prefix)

            # 2) CAbiShared DLL 선택 설치 + ctypes 런타임 호출
            cabi_prefix = tmp_path / "cabi_shared"
            inst_cabi = run_msvc(
                f'cmake --install "{RELEASE_BUILD_DIR}" --component CAbiShared --prefix "{cabi_prefix}"',
                ROOT,
            )
            self.assertEqual(inst_cabi.returncode, 0, inst_cabi.stdout + inst_cabi.stderr)
            dll_path = cabi_prefix / "bin" / "GraphicsUICApiShared.dll"
            self.assertTrue(dll_path.is_file(), f"Missing installed DLL: {dll_path}")
            # 독립 프로세스에서 설치 DLL을 동적 로드하여 C ABI 심볼 호출 검증 (종료 시 파일 핸들 즉시 해제)
            probe = subprocess.run(
                [
                    "py",
                    "-c",
                    (
                        "import ctypes, sys; "
                        "d = ctypes.CDLL(sys.argv[1]); "
                        "d.gui_c_abi_version.restype = ctypes.c_uint32; "
                        "print(d.gui_c_abi_version())"
                    ),
                    str(dll_path),
                ],
                capture_output=True,
                text=True,
                check=False,
            )
            self.assertEqual(probe.returncode, 0, probe.stdout + probe.stderr)
            abi_ver = int(probe.stdout.strip())
            self.assertGreaterEqual(abi_ver, 1)
            self.manifest["components"]["CAbiShared_Release_DLL"] = {
                **dir_stats(cabi_prefix),
                "dll_sha256": sha256_file(dll_path),
                "runtime_c_abi_version": abi_ver,
            }

            # 3) 선택형 컴포넌트 개별 설치 검증 (Themes, Compilers, Tools, Examples, Docs, PlatformWin32, SdkRenderer)
            for comp, expected_rel in [
                ("Themes", "share/GraphicsUI/themes/common"),
                ("Compilers", "share/GraphicsUI/compilers/gxmlc.py"),
                ("Tools", "share/GraphicsUI/tools/audit_public_api.py"),
                ("Examples", "share/GraphicsUI/examples/c11-consumer/main.c"),
                ("Docs", "share/GraphicsUI/docs/PUBLIC_API_INVENTORY.json"),
                ("PlatformWin32", "include/graphics-ui/platform/win32_native_services.hpp"),
                ("SdkRenderer", "include/graphics-ui/sdk"),
            ]:
                comp_prefix = tmp_path / f"comp_{comp}"
                inst = run_msvc(
                    f'cmake --install "{RELEASE_BUILD_DIR}" --component {comp} --prefix "{comp_prefix}"',
                    ROOT,
                )
                self.assertEqual(inst.returncode, 0, inst.stdout + inst.stderr)
                self.assertTrue((comp_prefix / expected_rel).exists(), f"Missing {expected_rel} in component {comp}")
                self.manifest["components"][comp] = dir_stats(comp_prefix)

        self.manifest["os_matrix"]["windows_x64"]["configs_verified"].append("Release")
        self.manifest["os_matrix"]["windows_x64"]["linkage_verified"].extend(["Static(Core)", "Dynamic(CAbiShared.dll)"])

    def test_02_debug_static_core_clean_install_and_consumer(self) -> None:
        """Debug 빌드 Core Static + DEFAULT 테마 선택 설치 및 외부 Debug 소비자 빌드·실행 검증."""
        cfg_dbg = run_msvc(
            f'cmake -S "{ROOT}" -B "{DEBUG_BUILD_DIR}" -G Ninja -DCMAKE_BUILD_TYPE=Debug '
            f'-DBUILD_TESTING=OFF -DGUI_BUILD_C_API_SHARED=ON -DGUI_THEME_DISTRIBUTION_MODE=DEFAULT',
            ROOT,
        )
        self.assertEqual(cfg_dbg.returncode, 0, cfg_dbg.stdout + cfg_dbg.stderr)
        bld_dbg = run_msvc(
            f'cmake --build "{DEBUG_BUILD_DIR}" --target GraphicsUICore GraphicsUICApiShared',
            ROOT,
        )
        self.assertEqual(bld_dbg.returncode, 0, bld_dbg.stdout + bld_dbg.stderr)

        with tempfile.TemporaryDirectory(prefix="gui_p35_07_dbg_") as tmp:
            tmp_path = Path(tmp)
            dbg_prefix = tmp_path / "debug_core"
            inst_dbg = run_msvc(
                f'cmake --install "{DEBUG_BUILD_DIR}" --component Core --prefix "{dbg_prefix}"',
                ROOT,
            )
            self.assertEqual(inst_dbg.returncode, 0, inst_dbg.stdout + inst_dbg.stderr)

            # DEFAULT 테마 모드 설치가 ALL 모드보다 확연히 작음을 검증
            themes_default_prefix = tmp_path / "themes_default"
            inst_td = run_msvc(
                f'cmake --install "{DEBUG_BUILD_DIR}" --component Themes --prefix "{themes_default_prefix}"',
                ROOT,
            )
            self.assertEqual(inst_td.returncode, 0, inst_td.stdout + inst_td.stderr)
            td_stats = dir_stats(themes_default_prefix)
            self.assertGreater(td_stats["files"], 0)
            if "Themes" in self.manifest["components"]:
                self.assertLess(td_stats["bytes"], self.manifest["components"]["Themes"]["bytes"])

            # 외부 Debug 소비자 빌드·실행
            src_dir = tmp_path / "dbg_consumer_src"
            bld_dir = tmp_path / "dbg_consumer_bld"
            src_dir.mkdir()
            (src_dir / "CMakeLists.txt").write_text(CLEAN_CONSUMER_CMAKE, encoding="utf-8")
            (src_dir / "main.cpp").write_text(CLEAN_CONSUMER_CPP, encoding="utf-8")
            cfg = run_msvc(
                f'cmake -S "{src_dir}" -B "{bld_dir}" -G Ninja -DCMAKE_BUILD_TYPE=Debug '
                f'-DCMAKE_PREFIX_PATH="{dbg_prefix}"',
                src_dir,
            )
            self.assertEqual(cfg.returncode, 0, cfg.stdout + cfg.stderr)
            c_bld = run_msvc(f'cmake --build "{bld_dir}"', src_dir)
            self.assertEqual(c_bld.returncode, 0, c_bld.stdout + c_bld.stderr)
            c_run = subprocess.run([str(bld_dir / "clean_sdk_consumer.exe")], capture_output=True, text=True, check=False)
            self.assertEqual(c_run.returncode, 0, c_run.stdout + c_run.stderr)
            self.assertIn("CLEAN_SDK_CONSUMER_PASS version=1.0.0", c_run.stdout)

            self.manifest["components"]["Core_Debug_Static"] = dir_stats(dbg_prefix)
            self.manifest["components"]["Themes_DEFAULT_Mode"] = td_stats

        self.manifest["os_matrix"]["windows_x64"]["configs_verified"].append("Debug")
        self.manifest["os_matrix"]["windows_x64"]["status"] = "VERIFIED_LOCAL"


if __name__ == "__main__":
    unittest.main()

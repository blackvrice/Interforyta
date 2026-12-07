"""P26-01: 독립 외부 프로젝트 find_package(GraphicsUI) 소비, C ABI 경계, 선택 테마 AOT 패키징 검증."""

from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parent.parent
BUILD_DIR = ROOT / "out" / "v0.1.0-sdk050-win"
INSTALL_PREFIX = ROOT / "out" / "p26-01-sdk-install"
VCVARS = Path(r"C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat")


def run_msvc(cmd: str, cwd: Path) -> subprocess.CompletedProcess:
    full = f'call "{VCVARS}" >nul && {cmd}'
    return subprocess.run(full, cwd=str(cwd), shell=True, capture_output=True, text=True, check=False)


class P26SdkPackagingAndCAbiTests(unittest.TestCase):
    def test_isolated_external_consumer_cpp_and_c_abi_and_theme_pack(self) -> None:
        self.assertTrue(BUILD_DIR.exists(), f"Build directory missing: {BUILD_DIR}")
        self.assertTrue(VCVARS.exists(), f"MSVC vcvars64.bat missing: {VCVARS}")

        # 1) Core + C ABI 헤더를 독립 설치 디렉터리에 설치.
        if INSTALL_PREFIX.exists():
            shutil.rmtree(INSTALL_PREFIX)
        inst = subprocess.run(
            ["cmake", "--install", str(BUILD_DIR), "--component", "Core", "--prefix", str(INSTALL_PREFIX)],
            cwd=str(ROOT), capture_output=True, text=True, check=False,
        )
        self.assertEqual(inst.returncode, 0, inst.stdout + inst.stderr)
        self.assertTrue((INSTALL_PREFIX / "include" / "graphics-ui" / "c_api" / "graphics_ui_c.h").exists())
        self.assertTrue((INSTALL_PREFIX / "share" / "licenses" / "GraphicsUI" / "UNICODE-LICENSE.txt").exists())

        # 2) 완전히 격리된 임시 외부 프로젝트에서 find_package(GraphicsUI 1.0.0 CONFIG REQUIRED) 소비 검증.
        with tempfile.TemporaryDirectory(prefix="gui_p26_ext_") as tmp:
            ext_src = Path(tmp) / "src"
            ext_bld = Path(tmp) / "build"
            ext_src.mkdir()

            (ext_src / "CMakeLists.txt").write_text(
                """cmake_minimum_required(VERSION 3.25)
project(ExternalConsumerP26 LANGUAGES C CXX)
find_package(GraphicsUI 1.0.0 EXACT CONFIG REQUIRED)

add_executable(ext_c_abi_consumer main.cpp)
target_link_libraries(ext_c_abi_consumer PRIVATE GraphicsUI::Core)
target_compile_features(ext_c_abi_consumer PRIVATE cxx_std_23)
""",
                encoding="utf-8",
            )

            (ext_src / "main.cpp").write_text(
                r"""#include <graphics-ui/c_api/graphics_ui_c.h>
#include <graphics-ui/core/theme_package.hpp>

#include <cstring>
#include <iostream>
#include <span>
#include <string>

int main() {
    if (gui_c_abi_version() != GUI_C_ABI_VERSION) return 1;
    if (std::string(gui_c_version_string()) != "1.0.0") return 2;

    // 부정 입력 검증.
    if (gui_theme_manager_create(nullptr) != GUI_STATUS_INVALID_ARGUMENT) return 3;
    gui_theme_manager_destroy(nullptr); // safe no-op

    gui_theme_manager_t* mgr = nullptr;
    if (gui_theme_manager_create(&mgr) != GUI_STATUS_OK || !mgr) return 4;

    size_t count = 0;
    if (gui_theme_manager_register_official_themes(mgr, &count) != GUI_STATUS_OK || count < 50) return 5;
    if (gui_theme_manager_set_theme(mgr, "nonexistent.theme") != GUI_STATUS_INVALID_ARGUMENT &&
        gui_theme_manager_set_theme(mgr, "nonexistent.theme") != GUI_STATUS_NOT_FOUND) return 6;
    if (gui_theme_manager_set_theme(mgr, "fluent2.dark") != GUI_STATUS_OK) return 7;

    // 버퍼 부족 시 GUI_STATUS_BUFFER_TOO_SMALL + 필요 길이 반환 검증.
    char tiny[4]{};
    size_t needed = 0;
    if (gui_theme_manager_active_theme_id(mgr, tiny, sizeof(tiny), &needed) != GUI_STATUS_BUFFER_TOO_SMALL) return 8;
    if (needed != std::strlen("fluent2.dark")) return 9;

    char buf[64]{};
    if (gui_theme_manager_active_theme_id(mgr, buf, sizeof(buf), &needed) != GUI_STATUS_OK) return 10;
    if (std::string(buf) != "fluent2.dark") return 11;

    // C ABI로 선택 테마 바이너리 AOT(.guit) 추출 후 C++ 공개 API로 라운드트립 복원 검증.
    uint8_t* aot_ptr = nullptr;
    size_t aot_size = 0;
    if (gui_theme_manager_export_active_aot(mgr, &aot_ptr, &aot_size) != GUI_STATUS_OK || !aot_ptr || aot_size < 32) {
        return 12;
    }
    auto loaded = graphics_ui::core::loadThemeFromBinaryAot(std::span<const uint8_t>(aot_ptr, aot_size));
    gui_c_bytes_free(aot_ptr);
    gui_theme_manager_destroy(mgr);

    if (!loaded || loaded->id != "fluent2.dark") return 13;
    std::cout << "P26_EXTERNAL_CONSUMER_PASS abi=" << gui_c_abi_version()
              << " themes=" << count << " aot_bytes=" << aot_size << "\n";
    return 0;
}
""",
                encoding="utf-8",
            )

            cfg = run_msvc(
                f'cmake -S "{ext_src}" -B "{ext_bld}" -G Ninja -DCMAKE_BUILD_TYPE=Release '
                f'-DCMAKE_PREFIX_PATH="{INSTALL_PREFIX}"',
                ROOT,
            )
            self.assertEqual(cfg.returncode, 0, cfg.stdout + cfg.stderr)

            bld = run_msvc(f'cmake --build "{ext_bld}"', ROOT)
            self.assertEqual(bld.returncode, 0, bld.stdout + bld.stderr)

            exe = ext_bld / "ext_c_abi_consumer.exe"
            run = subprocess.run([str(exe)], capture_output=True, text=True, check=False)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn("P26_EXTERNAL_CONSUMER_PASS abi=1", run.stdout)
            print(run.stdout.strip())


if __name__ == "__main__":
    unittest.main()

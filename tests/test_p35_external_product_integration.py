"""P35-06: 최종 외부 제품 통합 검증 스위트.

8종 대표 애플리케이션 카테고리(Desktop, GXML, C ABI, IDE, Game, Industrial, Data,
External Sandbox Host 소비자)가 GraphicsUI 소스 트리 내부 수정·의존성 없이
설치된 공개 SDK(find_package(GraphicsUI 1.0.0 EXACT CONFIG REQUIRED))만으로
클린 외부 디렉터리에서 독립 빌드·실행됨을 검증하고 영수증 JSON을 기록한다.
"""

from __future__ import annotations

import json
from pathlib import Path
import re
import subprocess
import tempfile
import time
import unittest

ROOT = Path(__file__).resolve().parent.parent
INSTALL_PREFIX = ROOT / "out" / "p19-10-install"
INTERACTIVE_SUITE_DIR = ROOT / "examples" / "interactive-suite"
C11_CONSUMER_DIR = ROOT / "examples" / "c11-consumer"
RECEIPT_PATH = (
    ROOT
    / "benchmarks"
    / "results"
    / "phase35"
    / "2026-12-08"
    / "p35-06-external-product-integration"
    / "receipt.json"
)
VCVARS = Path(r"C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat")

FORBIDDEN_INCLUDE = re.compile(
    r'#\s*include\s*[<"](?:windows\.h|d3d12\.h|vulkan/|AppKit/|X11/|src/|graphics-ui/sdk/|graphics-ui/platform/)',
    re.IGNORECASE,
)

# 8종 대표 카테고리 → interactive-suite / c11 / external sandbox 매핑
REPRESENTATIVE_8_CATEGORIES = {
    "desktop": ["02_control_gallery", "03_theme_gallery", "06_dialog_gallery", "07_multi_window", "12_cpp_app"],
    "gxml": ["11_gxml_app", "13_hybrid_app"],
    "c_abi": ["c11-consumer", "19_c_abi_theme_pack"],
    "ide": ["08_docking", "10_code_editor", "14_designer_app"],
    "game": ["15_game_runtime_ui"],
    "industrial": ["18_industrial_dashboard"],
    "data": ["09_datagrid", "16_image_viewer", "17_data_visualization"],
    "sandbox_external_host": ["external_sandbox_host_consumer"],
}

EXTERNAL_SANDBOX_CMAKELISTS = r"""cmake_minimum_required(VERSION 3.25)
project(ExternalSandboxHostConsumer LANGUAGES CXX)

find_package(GraphicsUI 1.0.0 EXACT CONFIG REQUIRED)

add_executable(external_sandbox_host_consumer main.cpp)
target_link_libraries(external_sandbox_host_consumer PRIVATE GraphicsUI::Core)
target_compile_features(external_sandbox_host_consumer PRIVATE cxx_std_23)
if(MSVC)
  target_compile_options(external_sandbox_host_consumer PRIVATE /utf-8 /W4 /WX)
endif()

enable_testing()
add_test(NAME external_sandbox_host_consumer_run COMMAND external_sandbox_host_consumer)
"""

EXTERNAL_SANDBOX_MAIN_CPP = r"""// 외부 Sandbox/호스트 엔진 독립 제품 소비자 시뮬레이터 (공개 GraphicsUI::Core API 전용)
#include <graphics-ui/core/core.hpp>
#include <graphics-ui/core/docking.hpp>
#include <graphics-ui/core/game_runtime.hpp>
#include <graphics-ui/core/gxml_advanced.hpp>
#include <graphics-ui/core/ide_workspace.hpp>
#include <graphics-ui/core/official_themes.hpp>
#include <graphics-ui/core/property_grid.hpp>
#include <graphics-ui/core/render_policy.hpp>
#include <graphics-ui/core/theme_engine.hpp>

#include <array>
#include <iostream>

using namespace graphics_ui::core;

int main() {
    // 1. 공식 테마 등록 및 Sandbox 에디터 테마 전환
    auto tm_res = ThemeManager::create();
    if (!tm_res.has_value()) {
        std::cerr << "FAIL: ThemeManager::create\n";
        return 1;
    }
    auto& tm = *tm_res.value();
    if (!registerAllOfficialThemes(tm).has_value() || !tm.setTheme("game_editor.dark").has_value()) {
        std::cerr << "FAIL: setTheme(game_editor.dark)\n";
        return 1;
    }

    // 2. RenderPolicyController (Hybrid: 애니메이션 활성 -> 유휴 Present=0)
    RenderPolicyController policy(RenderPolicyMode::hybrid);
    policy.setActiveAnimationCount(1);
    if (!policy.beginTick()) {
        std::cerr << "FAIL: hybrid animation beginTick\n";
        return 2;
    }
    policy.recordFramePresented();
    policy.setActiveAnimationCount(0);
    if (policy.shouldRenderFrame()) {
        std::cerr << "FAIL: hybrid idle should not render\n";
        return 3;
    }

    // 3. DockLayout 4패널 구성 및 직렬화 라운드트립
    const std::array<DockPaneId, 4> panes{1, 2, 3, 4};
    auto dock_res = DockLayout::create(panes);
    if (!dock_res.has_value()) {
        std::cerr << "FAIL: DockLayout::create\n";
        return 4;
    }
    auto& dock = *dock_res.value();
    if (!dock.dock(2, 1, DockSide::right).has_value() || !dock.dock(3, 2, DockSide::right).has_value()) {
        std::cerr << "FAIL: dock panes\n";
        return 4;
    }
    const auto saved = dock.save();
    if (!saved.has_value() || saved.value().empty()) {
        std::cerr << "FAIL: dock save\n";
        return 4;
    }
    auto restored_res = DockLayout::create(panes);
    if (!restored_res.has_value() || !restored_res.value()->restore(saved.value()).has_value()) {
        std::cerr << "FAIL: dock restore\n";
        return 5;
    }

    // 4. PropertyGrid 엔티티 속성 편집
    PropertySchema schema{};
    schema.id = "entity.intensity";
    schema.label = "Light Intensity";
    schema.category = "Lighting";
    schema.kind = PropertyValueKind::floating;
    schema.min_number = 0.0;
    schema.max_number = 10.0;
    const std::array<PropertySchema, 1> schemas{schema};
    auto prop_res = PropertyGridModel::create(schemas);
    if (!prop_res.has_value()) {
        std::cerr << "FAIL: PropertyGridModel::create\n";
        return 6;
    }
    auto& prop_grid = *prop_res.value();
    PropertyTargetEntry target{};
    target.target_id = 101;
    target.values.emplace_back("entity.intensity", PropertyValue{1.5});
    const std::array<PropertyTargetId, 1> sel{101};
    if (!prop_grid.upsertTarget(target).has_value() || !prop_grid.setSelectedTargets(sel).has_value()) {
        std::cerr << "FAIL: upsert/select target\n";
        return 6;
    }
    const auto rev = prop_grid.revision();
    const std::array<PropertyWrite, 1> writes{PropertyWrite{"entity.intensity", PropertyValue{4.25}}};
    if (!prop_grid.applyWrites(rev, writes).has_value()) {
        std::cerr << "FAIL: applyWrites\n";
        return 7;
    }

    // 5. GameRuntimeHost HUD 마운트 및 레이아웃 해석
    auto game_res = GameRuntimeHost::create();
    if (!game_res.has_value()) {
        std::cerr << "FAIL: GameRuntimeHost::create\n";
        return 8;
    }
    auto& game_host = *game_res.value();
    HudDocumentSpec doc{};
    HudWidgetSpec hud{};
    hud.id = "sandbox.hud.fps";
    hud.tag = "TextBlock";
    hud.text = "FPS: 240";
    hud.anchor = HudAnchor::top_left;
    hud.width = 160.0;
    hud.height = 32.0;
    doc.widgets.push_back(hud);
    if (!game_host.mountDocument(doc).has_value()) {
        std::cerr << "FAIL: mountDocument\n";
        return 8;
    }
    HudViewportSpec vp{};
    vp.width = 1920.0;
    vp.height = 1080.0;
    const auto hud_layout = game_host.resolveLayout(vp);
    if (!hud_layout.has_value() || hud_layout.value().empty()) {
        std::cerr << "FAIL: resolveLayout\n";
        return 9;
    }

    // 6. 선언형 GXML/GCSS 런타임 파싱 및 컨트롤 빌드
    const std::string gxml =
        "<Column id=\"sandbox_root\" padding=\"8\" gap=\"6\">"
        "  <Label id=\"title\" text=\"External Sandbox Host\"/>"
        "  <Button id=\"play_btn\" text=\"Play Scene\"/>"
        "</Column>";
    const std::string gcss =
        "#play_btn { background: #3b82f6; color: #ffffff; border-radius: 6; padding: 6; }";
    const auto parsed = parseGxmlGcssRuntime(gxml, gcss);
    if (!parsed.has_value() || parsed.value().nodes.empty() || parsed.value().rules.empty()) {
        std::cerr << "FAIL: parseGxmlGcssRuntime\n";
        return 10;
    }

    // 7. IdeWorkspaceShell 생성 확인
    auto ide_res = IdeWorkspaceShell::create();
    if (!ide_res.has_value() || ide_res.value()->mode() != IdeShellMode::start_screen) {
        std::cerr << "FAIL: IdeWorkspaceShell::create\n";
        return 11;
    }

    std::cout << "EXTERNAL_SANDBOX_HOST_CONSUMER_PASS"
              << " sdk_version=" << version.major << "." << version.minor << "." << version.patch
              << " theme=" << tm.activeTheme().id
              << " dock_bytes=" << saved.value().size()
              << " hud_items=" << hud_layout.value().size()
              << "\n";
    return 0;
}
"""


def run_msvc(cmd: str, cwd: Path) -> subprocess.CompletedProcess:
    full = f'call "{VCVARS}" >nul && {cmd}'
    return subprocess.run(full, cwd=str(cwd), shell=True, capture_output=True, text=True, check=False)


class P35ExternalProductIntegrationTests(unittest.TestCase):
    receipt: dict = {}

    @classmethod
    def setUpClass(cls) -> None:
        cls.receipt = {
            "task": "P35-06",
            "sdk_install_prefix": str(INSTALL_PREFIX),
            "local_external_sandbox_repo_present": Path(r"D:\source\Sandbox").exists(),
            "categories": REPRESENTATIVE_8_CATEGORIES,
            "checks": {},
        }

    @classmethod
    def tearDownClass(cls) -> None:
        RECEIPT_PATH.parent.mkdir(parents=True, exist_ok=True)
        RECEIPT_PATH.write_text(
            json.dumps(cls.receipt, indent=2, ensure_ascii=False) + "\n",
            encoding="utf-8",
        )

    def test_01_public_api_boundary_audit(self) -> None:
        """설치 SDK 헤더 인벤토리 및 8종 외부 소비자 소스 정적 헤더 경계 감사."""
        audit = subprocess.run(
            ["py", str(ROOT / "tools" / "audit_public_api.py"), "--check"],
            cwd=str(ROOT),
            capture_output=True,
            text=True,
            check=False,
        )
        self.assertEqual(audit.returncode, 0, audit.stdout + audit.stderr)

        audited_files = 0
        for src in sorted(INTERACTIVE_SUITE_DIR.glob("*.cpp")) + sorted(INTERACTIVE_SUITE_DIR.glob("*.hpp")):
            text = src.read_text(encoding="utf-8")
            self.assertIsNone(FORBIDDEN_INCLUDE.search(text), f"Forbidden include in {src.name}")
            audited_files += 1

        c11_main = C11_CONSUMER_DIR / "main.c"
        self.assertIsNone(FORBIDDEN_INCLUDE.search(c11_main.read_text(encoding="utf-8")))
        audited_files += 1

        self.assertIsNone(FORBIDDEN_INCLUDE.search(EXTERNAL_SANDBOX_MAIN_CPP))
        audited_files += 1

        self.receipt["checks"]["public_api_boundary_audit"] = {
            "passed": True,
            "audited_consumer_files": audited_files,
            "audit_output": audit.stdout.strip(),
        }

    def test_02_clean_sdk_interactive_suite_20_apps(self) -> None:
        """Desktop/GXML/IDE/Game/Industrial/Data 포함 20종 Interactive Suite 독립 SDK 빌드·실행."""
        self.assertTrue(INSTALL_PREFIX.exists(), f"Installed SDK missing: {INSTALL_PREFIX}")
        t0 = time.perf_counter()
        with tempfile.TemporaryDirectory(prefix="gui_p35_06_interactive_") as tmp:
            bld = Path(tmp) / "build"
            cfg = run_msvc(
                f'cmake -S "{INTERACTIVE_SUITE_DIR}" -B "{bld}" -G Ninja -DCMAKE_BUILD_TYPE=Release '
                f'-DCMAKE_PREFIX_PATH="{INSTALL_PREFIX}"',
                ROOT,
            )
            self.assertEqual(cfg.returncode, 0, cfg.stdout + cfg.stderr)

            build = run_msvc(f'cmake --build "{bld}"', ROOT)
            self.assertEqual(build.returncode, 0, build.stdout + build.stderr)

            ctest = subprocess.run(
                ["ctest", "--test-dir", str(bld), "--output-on-failure"],
                capture_output=True,
                text=True,
                check=False,
            )
            self.assertEqual(ctest.returncode, 0, ctest.stdout + ctest.stderr)
            self.assertIn("100% tests passed", ctest.stdout)
            self.assertIn("out of 20", ctest.stdout)
        elapsed_s = round(time.perf_counter() - t0, 3)
        self.receipt["checks"]["interactive_suite_20_apps"] = {
            "passed": True,
            "tests_passed": 20,
            "tests_total": 20,
            "elapsed_seconds": elapsed_s,
        }

    def test_03_clean_sdk_pure_c11_consumer(self) -> None:
        """C ABI 순수 C11 소비자 독립 SDK 빌드·실행."""
        self.assertTrue(INSTALL_PREFIX.exists(), f"Installed SDK missing: {INSTALL_PREFIX}")
        t0 = time.perf_counter()
        with tempfile.TemporaryDirectory(prefix="gui_p35_06_c11_") as tmp:
            bld = Path(tmp) / "build"
            cfg = run_msvc(
                f'cmake -S "{C11_CONSUMER_DIR}" -B "{bld}" -G Ninja -DCMAKE_BUILD_TYPE=Release '
                f'-DCMAKE_PREFIX_PATH="{INSTALL_PREFIX}"',
                ROOT,
            )
            self.assertEqual(cfg.returncode, 0, cfg.stdout + cfg.stderr)

            build = run_msvc(f'cmake --build "{bld}"', ROOT)
            self.assertEqual(build.returncode, 0, build.stdout + build.stderr)

            ctest = subprocess.run(
                ["ctest", "--test-dir", str(bld), "--output-on-failure", "-V"],
                capture_output=True,
                text=True,
                check=False,
            )
            self.assertEqual(ctest.returncode, 0, ctest.stdout + ctest.stderr)
            self.assertIn("C11_GUI_CONSUMER_PASS", ctest.stdout)
        elapsed_s = round(time.perf_counter() - t0, 3)
        self.receipt["checks"]["pure_c11_consumer"] = {
            "passed": True,
            "marker": "C11_GUI_CONSUMER_PASS",
            "elapsed_seconds": elapsed_s,
        }

    def test_04_clean_sdk_external_sandbox_host_consumer(self) -> None:
        """완전 외부 임시 디렉터리에서 Sandbox 호스트 통합 소비자를 공개 SDK만으로 독립 빌드·실행."""
        self.assertTrue(INSTALL_PREFIX.exists(), f"Installed SDK missing: {INSTALL_PREFIX}")
        t0 = time.perf_counter()
        with tempfile.TemporaryDirectory(prefix="gui_p35_06_sandbox_") as tmp:
            src_dir = Path(tmp) / "external_sandbox_app"
            bld_dir = Path(tmp) / "build"
            src_dir.mkdir(parents=True, exist_ok=True)
            (src_dir / "CMakeLists.txt").write_text(EXTERNAL_SANDBOX_CMAKELISTS, encoding="utf-8")
            (src_dir / "main.cpp").write_text(EXTERNAL_SANDBOX_MAIN_CPP, encoding="utf-8")

            cfg = run_msvc(
                f'cmake -S "{src_dir}" -B "{bld_dir}" -G Ninja -DCMAKE_BUILD_TYPE=Release '
                f'-DCMAKE_PREFIX_PATH="{INSTALL_PREFIX}"',
                src_dir,
            )
            self.assertEqual(cfg.returncode, 0, cfg.stdout + cfg.stderr)

            build = run_msvc(f'cmake --build "{bld_dir}"', src_dir)
            self.assertEqual(build.returncode, 0, build.stdout + build.stderr)

            ctest = subprocess.run(
                ["ctest", "--test-dir", str(bld_dir), "--output-on-failure", "-V"],
                capture_output=True,
                text=True,
                check=False,
            )
            self.assertEqual(ctest.returncode, 0, ctest.stdout + ctest.stderr)
            self.assertIn("EXTERNAL_SANDBOX_HOST_CONSUMER_PASS", ctest.stdout)
        elapsed_s = round(time.perf_counter() - t0, 3)
        self.receipt["checks"]["external_sandbox_host_consumer"] = {
            "passed": True,
            "marker": "EXTERNAL_SANDBOX_HOST_CONSUMER_PASS",
            "elapsed_seconds": elapsed_s,
        }


if __name__ == "__main__":
    unittest.main()

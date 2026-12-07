#!/usr/bin/env python3
"""P30-05 선택형 테마 배포(크기 감소 · Core 분리 · 외부 소비자 로드) 검증 테스트."""

from __future__ import annotations

import json
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(REPO_ROOT / "tools"))
import package_themes as pt  # noqa: E402


class TestP30SelectiveThemePackaging(unittest.TestCase):
    def setUp(self) -> None:
        self.build_dir = REPO_ROOT / "out" / "v0.1.0-sdk050-win"
        self.compiler_exe = self.build_dir / "gui_resource_compiler.exe"
        self.install_core = REPO_ROOT / "out" / "p19-10-install"
        self.work_dir = Path(tempfile.mkdtemp(prefix="gui_p30_05_test_"))

    def tearDown(self) -> None:
        shutil.rmtree(self.work_dir, ignore_errors=True)

    def test_selective_modes_size_reduction_and_exclusion(self) -> None:
        self.assertTrue(self.compiler_exe.is_file(), f"Missing {self.compiler_exe}")

        m_min = pt.package_themes(REPO_ROOT, self.work_dir / "pkg_minimal", "minimal", "gcss", [], None, None)
        m_sel2 = pt.package_themes(
            REPO_ROOT, self.work_dir / "pkg_selected2", "selected", "gcss", ["fluent2.dark", "nord.dark"], None, None
        )
        m_def4 = pt.package_themes(REPO_ROOT, self.work_dir / "pkg_default4", "default", "gcss", [], None, None)
        m_all = pt.package_themes(REPO_ROOT, self.work_dir / "pkg_all57", "all", "gcss", [], None, None)
        m_aot2 = pt.package_themes(
            REPO_ROOT,
            self.work_dir / "pkg_aot2",
            "selected",
            "aot",
            ["fluent2.dark", "nord.dark"],
            None,
            self.compiler_exe,
        )
        m_cust = pt.package_themes(
            REPO_ROOT,
            self.work_dir / "pkg_custom",
            "custom",
            "gcss",
            [],
            REPO_ROOT / "themes" / "official" / "nord.dark",
            None,
        )

        # 1) 선택 테마 제외 시 실제 패키지 크기 단조 감소 확인.
        self.assertEqual(m_min["theme_count"], 0)
        self.assertEqual(m_sel2["theme_count"], 2)
        self.assertEqual(m_def4["theme_count"], 4)
        self.assertEqual(m_all["theme_count"], 57)
        self.assertEqual(m_aot2["theme_count"], 2)
        self.assertEqual(m_cust["theme_count"], 1)

        self.assertLess(m_min["total_bytes"], m_sel2["total_bytes"])
        self.assertLess(m_sel2["total_bytes"], m_def4["total_bytes"])
        self.assertLess(m_def4["total_bytes"], m_all["total_bytes"])
        # 2종 선택 시 57종 전체 대비 최소 85% 이상 크기 감소.
        self.assertLess(m_sel2["total_bytes"], m_all["total_bytes"] * 0.15)

        # 2) 미선택 테마 완전 제외 확인.
        self.assertTrue((self.work_dir / "pkg_selected2" / "official" / "fluent2.dark").is_dir())
        self.assertTrue((self.work_dir / "pkg_selected2" / "official" / "nord.dark").is_dir())
        self.assertFalse((self.work_dir / "pkg_selected2" / "official" / "dracula.dark").exists())
        self.assertFalse((self.work_dir / "pkg_selected2" / "official" / "macos.glass.dark").exists())

        # 3) AOT 전용 패키지는 .gurc 파일만 포함하고 원본 .gcss/.gxml은 0개.
        aot_dir = self.work_dir / "pkg_aot2"
        self.assertEqual(len(list(aot_dir.rglob("*.gurc"))), 2)
        self.assertEqual(len(list(aot_dir.rglob("*.gcss"))), 0)
        self.assertEqual(len(list(aot_dir.rglob("*.gxml"))), 0)

        print(
            f"[P30-05] Size verification PASS: minimal={m_min['total_bytes']}B, "
            f"selected2_gcss={m_sel2['total_bytes']}B, selected2_aot={m_aot2['total_bytes']}B, "
            f"default4={m_def4['total_bytes']}B, all57={m_all['total_bytes']}B"
        )

    def test_core_component_separation_and_external_consumer_load(self) -> None:
        self.assertTrue(self.install_core.is_dir(), f"Missing Core install at {self.install_core}")
        # Core 컴포넌트 단독 설치에는 themes 리소스가 섞이지 않음을 검증.
        self.assertFalse((self.install_core / "share" / "GraphicsUI" / "themes").exists())

        # selected2(GCSS) 및 selected2(AOT) 패키지 생성.
        sel_gcss = self.work_dir / "consumer_gcss"
        sel_aot = self.work_dir / "consumer_aot"
        pt.package_themes(REPO_ROOT, sel_gcss, "selected", "gcss", ["fluent2.dark", "nord.dark"], None, None)
        pt.package_themes(
            REPO_ROOT, sel_aot, "selected", "aot", ["fluent2.dark", "nord.dark"], None, self.compiler_exe
        )

        # 독립 외부 소비자 프로젝트 생성 및 find_package(GraphicsUI) 빌드·실행.
        consumer_src = self.work_dir / "ext_consumer"
        consumer_build = self.work_dir / "ext_consumer_build"
        consumer_src.mkdir(parents=True, exist_ok=True)
        (consumer_src / "CMakeLists.txt").write_text(
            "cmake_minimum_required(VERSION 3.24)\n"
            "project(p30_05_consumer LANGUAGES CXX)\n"
            "set(CMAKE_CXX_STANDARD 23)\n"
            "set(CMAKE_CXX_STANDARD_REQUIRED ON)\n"
            "find_package(GraphicsUI CONFIG REQUIRED)\n"
            "add_executable(p30_05_consumer main.cpp)\n"
            "target_link_libraries(p30_05_consumer PRIVATE GraphicsUI::Core)\n",
            encoding="utf-8",
        )
        (consumer_src / "main.cpp").write_text(
            "#include <graphics-ui/core/resource_compiler.hpp>\n"
            "#include <graphics-ui/core/theme_resource_loader.hpp>\n"
            "#include <fstream>\n"
            "#include <iostream>\n"
            "#include <vector>\n"
            "int main(int argc, char** argv) {\n"
            "    using namespace graphics_ui::core;\n"
            "    if (argc < 3) return 2;\n"
            "    // 1) Minimal 모드: 리소스 없이 최소 안전 테마 부팅.\n"
            "    const auto safe = makeMinimalSafeFallbackTheme(true);\n"
            "    if (safe.id.empty()) return 10;\n"
            "    // 2) Selected GCSS 모드: 2종만 로드되고 미선택 테마 미등록 확인.\n"
            "    auto mgr_res = ThemeManager::create();\n"
            "    if (!mgr_res) return 11;\n"
            "    auto& mgr = **mgr_res;\n"
            "    auto loaded = ThemeResourceLoader::loadAndRegisterAllFromDirectory(argv[1], mgr);\n"
            "    if (!loaded || *loaded != 2u) return 12;\n"
            "    if (!mgr.hasTheme(\"fluent2.dark\") || !mgr.hasTheme(\"nord.dark\")) return 13;\n"
            "    if (mgr.hasTheme(\"dracula.dark\")) return 14;\n"
            "    // 3) AOT 전용 모드: 원본 GCSS 없이 .gurc 파일에서 fluent2.dark 직접 로드.\n"
            "    std::ifstream ifs(argv[2], std::ios::binary);\n"
            "    std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());\n"
            "    auto from_aot = UnifiedAotRuntimeFactory::loadThemeFromAnyAot(bytes, mgr);\n"
            "    if (!from_aot) return 15;\n"
            "    if (from_aot->colors != mgr.getTheme(\"fluent2.dark\")->colors) return 16;\n"
            "    std::cout << \"p30_05_external_consumer PASS (minimal=true, selected_gcss=2, aot_gurc_parity=true)\\n\";\n"
            "    return 0;\n"
            "}\n",
            encoding="utf-8",
        )

        vcvars = r"C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat"
        run_bat = self.work_dir / "run_consumer.bat"
        run_bat.write_text(
            "@echo off\n"
            f'call "{vcvars}" >nul || exit /b 1\n'
            f'cmake -S "{consumer_src}" -B "{consumer_build}" -G Ninja '
            f'-DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="{self.install_core}" || exit /b 1\n'
            f'cmake --build "{consumer_build}" -j 8 || exit /b 1\n'
            f'"{consumer_build / "p30_05_consumer.exe"}" '
            f'"{sel_gcss / "official"}" "{sel_aot / "aot" / "fluent2.dark.gurc"}" || exit /b 1\n',
            encoding="utf-8",
        )
        proc = subprocess.run(["cmd", "/c", str(run_bat)], capture_output=True, text=True, check=False)
        self.assertEqual(proc.returncode, 0, f"External consumer failed:\n{proc.stdout}\n{proc.stderr}")
        self.assertIn("p30_05_external_consumer PASS", proc.stdout)
        print(proc.stdout.strip().splitlines()[-1])


if __name__ == "__main__":
    unittest.main()

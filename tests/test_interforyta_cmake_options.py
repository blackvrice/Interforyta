#!/usr/bin/env python3
"""Verify Interforyta CMake option compatibility matrix and installed consumer packages."""

from __future__ import annotations

import argparse
import pathlib
import shutil
import subprocess
import sys


def run(cmd: list[str], *, check: bool = True) -> subprocess.CompletedProcess[str]:
    proc = subprocess.run(cmd, text=True, capture_output=True)
    if check and proc.returncode != 0:
        raise RuntimeError(
            f"Command failed ({proc.returncode}): {' '.join(cmd)}\n"
            f"STDOUT:\n{proc.stdout}\nSTDERR:\n{proc.stderr}"
        )
    return proc


def test_option_matrix(source_dir: pathlib.Path, scratch_dir: pathlib.Path, graphoryta_prefix: pathlib.Path) -> None:
    matrix_root = scratch_dir / "option-matrix"
    if matrix_root.exists():
        shutil.rmtree(matrix_root)
    matrix_root.mkdir(parents=True)

    base = [
        "cmake",
        "-S", str(source_dir),
        "-G", "Visual Studio 17 2022",
        "-A", "x64",
        "-DBUILD_TESTING=OFF",
        f"-DCMAKE_PREFIX_PATH={graphoryta_prefix}",
    ]

    # 1) New options only
    b_new = matrix_root / "new-only"
    run(base + ["-B", str(b_new), "-DINTERFORYTA_BUILD_RENDERER=ON", "-DINTERFORYTA_GRAPHORYTA_MODE=PACKAGE"])
    # 1b) Cache reuse
    run(["cmake", str(b_new)])

    # 2) Legacy options only (must succeed with deprecation notice)
    b_leg = matrix_root / "legacy-only"
    p_leg = run(base + ["-B", str(b_leg), "-DGUI_BUILD_SDK_ADAPTER=ON", "-DGUI_SDK_MODE=PACKAGE"])
    combined = p_leg.stdout + p_leg.stderr
    assert "deprecated" in combined.lower(), f"Expected deprecation warning for legacy options:\n{combined}"

    # 3) Identical new and legacy options
    b_same = matrix_root / "both-same"
    run(base + [
        "-B", str(b_same),
        "-DINTERFORYTA_BUILD_RENDERER=ON", "-DGUI_BUILD_SDK_ADAPTER=ON",
        "-DINTERFORYTA_GRAPHORYTA_MODE=PACKAGE", "-DGUI_SDK_MODE=PACKAGE",
    ])

    # 4) Conflicting new and legacy options (must fail fast)
    b_conflict = matrix_root / "both-conflict"
    p_conf = run(
        base + ["-B", str(b_conflict), "-DINTERFORYTA_BUILD_RENDERER=ON", "-DGUI_BUILD_SDK_ADAPTER=OFF"],
        check=False,
    )
    assert p_conf.returncode != 0, "Expected FATAL_ERROR on conflicting INTERFORYTA_BUILD_RENDERER vs GUI_BUILD_SDK_ADAPTER"
    assert "Conflicting CMake options" in (p_conf.stdout + p_conf.stderr)
    print("OPTION_MATRIX_PASS (new-only, cache-reuse, legacy-only, both-same, both-conflict)")


def test_installed_consumers(install_prefix: pathlib.Path, graphoryta_prefix: pathlib.Path, scratch_dir: pathlib.Path) -> None:
    consumer_root = scratch_dir / "consumer-check"
    if consumer_root.exists():
        shutil.rmtree(consumer_root)
    src = consumer_root / "src"
    bld = consumer_root / "build"
    src.mkdir(parents=True)

    (src / "CMakeLists.txt").write_text(
        """cmake_minimum_required(VERSION 3.25)
project(InterforytaConsumerCheck LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Interforyta CONFIG REQUIRED COMPONENTS Renderer)
find_package(GraphicsUI CONFIG REQUIRED COMPONENTS SdkRenderer)

add_executable(consumer_new main_new.cpp)
target_link_libraries(consumer_new PRIVATE Interforyta::Renderer Graphoryta::Core)

add_executable(consumer_legacy main_legacy.cpp)
target_link_libraries(consumer_legacy PRIVATE GraphicsUI::SdkRenderer)

# Dual-link check: linking both Interforyta::Core and GraphicsUI::Core in one executable
# must resolve to the single underlying library without duplicate symbols.
add_executable(consumer_dual main_dual.cpp)
target_link_libraries(consumer_dual PRIVATE Interforyta::Renderer GraphicsUI::SdkRenderer Graphoryta::Core)
""",
        encoding="utf-8",
    )

    (src / "main_new.cpp").write_text(
        """#include <interforyta/interforyta.hpp>
#include <interforyta/sdk/renderer.hpp>
#include <graphoryta/graphoryta.hpp>
#include <array>
#include <iostream>
int main() {
    auto tree = interforyta::core::ComponentTree::create();
    if (!tree) return 1;
    const std::array<interforyta::core::ComponentSpec, 1> specs{interforyta::core::ComponentSpec{std::nullopt, 1, 1, true}};
    if (!(*tree)->commit(specs)) return 2;
    std::cout << "CONSUMER_NEW_PASS " << interforyta::core::version.major << "."
              << interforyta::core::version.minor << "." << interforyta::core::version.patch
              << " graphoryta=" << graphoryta::version << "\\n";
    return 0;
}
""",
        encoding="utf-8",
    )

    (src / "main_legacy.cpp").write_text(
        """#include <graphics-ui/core/component_tree.hpp>
#include <graphics-ui/core/version.hpp>
#include <graphics-ui/sdk/renderer.hpp>
#include <array>
#include <iostream>
int main() {
    auto tree = graphics_ui::core::ComponentTree::create();
    if (!tree) return 1;
    const std::array<graphics_ui::core::ComponentSpec, 1> specs{graphics_ui::core::ComponentSpec{std::nullopt, 1, 1, true}};
    if (!(*tree)->commit(specs)) return 2;
    std::cout << "CONSUMER_LEGACY_PASS " << GUI_VERSION_MAJOR << "." << GUI_VERSION_MINOR << "." << GUI_VERSION_PATCH << "\\n";
    return 0;
}
""",
        encoding="utf-8",
    )

    (src / "main_dual.cpp").write_text(
        """#include <interforyta/interforyta.hpp>
#include <graphics-ui/core/component_tree.hpp>
#include <interforyta/sdk/external_context.hpp>
#include <array>
#include <iostream>
#include <type_traits>
static_assert(std::is_same_v<interforyta::core::ComponentTree, graphics_ui::core::ComponentTree>);
int main() {
    auto t = interforyta::core::ComponentTree::create();
    if (!t) return 1;
    const std::array<graphics_ui::core::ComponentSpec, 1> specs{graphics_ui::core::ComponentSpec{std::nullopt, 1, 1, true}};
    if (!(*t)->commit(specs)) return 2;
    auto snap = (*t)->snapshot();
    if (!snap) return 3;
    std::cout << "CONSUMER_DUAL_PASS count=" << snap->components.size() << "\\n";
    return 0;
}
""",
        encoding="utf-8",
    )

    prefix_path = f"{install_prefix};{graphoryta_prefix}"
    run([
        "cmake", "-S", str(src), "-B", str(bld),
        "-G", "Visual Studio 17 2022", "-A", "x64",
        f"-DCMAKE_PREFIX_PATH={prefix_path}",
    ])
    run(["cmake", "--build", str(bld), "--config", "Release", "--parallel"])
    for exe in ("consumer_new.exe", "consumer_legacy.exe", "consumer_dual.exe"):
        res = run([str(bld / "Release" / exe)])
        print(res.stdout.strip())


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--source", type=pathlib.Path, required=True)
    ap.add_argument("--install", type=pathlib.Path, required=True)
    ap.add_argument("--graphoryta", type=pathlib.Path, required=True)
    ap.add_argument("--scratch", type=pathlib.Path, required=True)
    args = ap.parse_args()
    test_option_matrix(args.source, args.scratch, args.graphoryta)
    test_installed_consumers(args.install, args.graphoryta, args.scratch)
    return 0


if __name__ == "__main__":
    sys.exit(main())

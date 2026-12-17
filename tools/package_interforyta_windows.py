#!/usr/bin/env python3
"""Build, package, hash, and verify Interforyta Windows x64 MSVC binary SDK package.

Produces:
  - Interforyta-<version>-windows-x64-msvc.zip
  - Interforyta-<version>-windows-x64-msvc.zip.sha256
  - Interforyta-<version>-windows-x64-msvc.manifest.json

Includes:
  - Interforyta::Core + Interforyta::Renderer + Graphoryta::Core (Release)
  - Public headers: include/interforyta/, include/graphics-ui/, include/graphoryta/, include/graphics/
  - CMake packages: Interforyta, GraphicsUI (compat), Graphoryta, GraphicsSDK (compat)
  - Compilers: gxmlc.py, gxml_lsp.py, and supporting compiler modules
  - License & notices: LICENSE, THIRD_PARTY_NOTICES.md, package.json (no personal paths)
"""

from __future__ import annotations

import argparse
import hashlib
import json
import pathlib
import shutil
import subprocess
import sys
import zipfile


def sha256_file(path: pathlib.Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest()


def run(cmd: list[str], cwd: pathlib.Path | None = None) -> subprocess.CompletedProcess[str]:
    proc = subprocess.run(cmd, cwd=cwd, text=True, capture_output=True)
    if proc.returncode != 0:
        raise RuntimeError(
            f"Command failed ({proc.returncode}): {' '.join(cmd)}\n"
            f"STDOUT:\n{proc.stdout}\nSTDERR:\n{proc.stderr}"
        )
    return proc


def git_head(repo: pathlib.Path) -> str:
    return run(["git", "-C", str(repo), "rev-parse", "HEAD"]).stdout.strip()


def package_sdk(source_dir: pathlib.Path, graphoryta_install: pathlib.Path, out_dir: pathlib.Path, version: str) -> None:
    if out_dir.exists():
        shutil.rmtree(out_dir)
    out_dir.mkdir(parents=True)

    build_dir = out_dir / "build"
    stage_dir = out_dir / f"Interforyta-{version}-windows-x64-msvc"
    stage_dir.mkdir(parents=True)

    # 1) Copy Graphoryta installed prefix into stage_dir (single unified prefix)
    shutil.copytree(graphoryta_install, stage_dir, dirs_exist_ok=True)

    # 2) Configure, build, and install Interforyta Core + Renderer + Compilers into stage_dir
    run([
        "cmake", "-S", str(source_dir), "-B", str(build_dir),
        "-G", "Visual Studio 17 2022", "-A", "x64",
        "-DINTERFORYTA_BUILD_RENDERER=ON",
        "-DINTERFORYTA_GRAPHORYTA_MODE=PACKAGE",
        "-DBUILD_TESTING=OFF",
        f"-DCMAKE_PREFIX_PATH={graphoryta_install}",
        f"-DCMAKE_INSTALL_PREFIX={stage_dir}",
    ])
    run(["cmake", "--build", str(build_dir), "--config", "Release", "--target", "InterforytaCore", "InterforytaRenderer", "--parallel"])
    for comp in ("Core", "Renderer", "Compilers"):
        run(["cmake", "--install", str(build_dir), "--config", "Release", "--component", comp])

    # 3) Copy notices and generate sanitized package.json (no developer absolute paths)
    share_dir = stage_dir / "share" / "Interforyta"
    share_dir.mkdir(parents=True, exist_ok=True)
    for doc_name in ("LICENSE", "THIRD_PARTY_NOTICES.md"):
        src_doc = source_dir / doc_name
        if src_doc.exists():
            shutil.copy2(src_doc, share_dir / doc_name)

    pkg_meta = {
        "sdk_name": "Interforyta",
        "sdk_version": version,
        "abi_version": 1,
        "c_abi_version": 1,
        "graphoryta_version": "0.3.1",
        "graphoryta_abi_version": 3,
        "axiontela_version": None,
        "git_commit": git_head(source_dir),
        "os": "windows",
        "architecture": "x64",
        "compiler": "msvc",
        "runtime_library": "MultiThreadedDLL (/MD)",
        "enabled_modules": ["Core", "Renderer", "Compilers"],
        "enabled_backends": ["D3D12", "Vulkan"],
    }
    (share_dir / "package.json").write_text(json.dumps(pkg_meta, indent=2) + "\n", encoding="utf-8")

    # 4) Create ZIP archive and per-file SHA-256 manifest
    zip_name = f"Interforyta-{version}-windows-x64-msvc.zip"
    zip_path = out_dir / zip_name
    file_entries = []
    with zipfile.ZipFile(zip_path, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=6) as zf:
        for f in sorted(stage_dir.rglob("*")):
            if not f.is_file():
                continue
            rel = f.relative_to(stage_dir).as_posix()
            zf.write(f, arcname=rel)
            file_entries.append({
                "path": rel,
                "size": f.stat().st_size,
                "sha256": sha256_file(f),
            })

    archive_sha256 = sha256_file(zip_path)
    (out_dir / f"{zip_name}.sha256").write_text(f"{archive_sha256}  {zip_name}\n", encoding="utf-8")

    # 5) Clean external consumer verification from extracted archive (space in path)
    verify_root = out_dir / "clean verify"
    extract_dir = verify_root / "sdk"
    with zipfile.ZipFile(zip_path, "r") as zf:
        zf.extractall(extract_dir)

    c_src = verify_root / "consumer_src"
    c_bld = verify_root / "consumer_build"
    c_src.mkdir(parents=True)
    (c_src / "CMakeLists.txt").write_text(
        f"""cmake_minimum_required(VERSION 3.25)
project(InterforytaCleanConsumer LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Interforyta {version} EXACT CONFIG REQUIRED COMPONENTS Renderer)
find_package(GraphicsUI {version} EXACT CONFIG REQUIRED COMPONENTS SdkRenderer)

add_executable(app_new app_new.cpp)
target_link_libraries(app_new PRIVATE Interforyta::Renderer Graphoryta::Core)

add_executable(app_legacy app_legacy.cpp)
target_link_libraries(app_legacy PRIVATE GraphicsUI::SdkRenderer)
""",
        encoding="utf-8",
    )
    (c_src / "app_new.cpp").write_text(
        """#include <interforyta/interforyta.hpp>
#include <interforyta/sdk/renderer.hpp>
#include <graphoryta/graphoryta.hpp>
#include <iostream>
int main() {
    interforyta::core::DirtyTracker dt;
    dt.resize(16);
    dt.markDirty(0, interforyta::core::DirtyFlag::render);
    std::cout << "CLEAN_NEW_PASS interforyta=" << interforyta::core::version.major << "."
              << interforyta::core::version.minor << "." << interforyta::core::version.patch
              << " graphoryta=" << graphoryta::version << "\\n";
    return 0;
}
""",
        encoding="utf-8",
    )
    (c_src / "app_legacy.cpp").write_text(
        """#include <graphics-ui/core/version.hpp>
#include <graphics-ui/sdk/renderer.hpp>
#include <iostream>
int main() {
    std::cout << "CLEAN_LEGACY_PASS graphics_ui=" << GUI_VERSION_MAJOR << "."
              << GUI_VERSION_MINOR << "." << GUI_VERSION_PATCH << "\\n";
    return 0;
}
""",
        encoding="utf-8",
    )

    run([
        "cmake", "-S", str(c_src), "-B", str(c_bld),
        "-G", "Visual Studio 17 2022", "-A", "x64",
        f"-DCMAKE_PREFIX_PATH={extract_dir}",
    ])
    run(["cmake", "--build", str(c_bld), "--config", "Release", "--parallel"])
    out_new = run([str(c_bld / "Release" / "app_new.exe")]).stdout.strip()
    out_leg = run([str(c_bld / "Release" / "app_legacy.exe")]).stdout.strip()

    manifest = {
        **pkg_meta,
        "archive": zip_name,
        "archive_size": zip_path.stat().st_size,
        "archive_sha256": archive_sha256,
        "file_count": len(file_entries),
        "consumer_verification": {
            "new_consumer": out_new,
            "legacy_consumer": out_leg,
        },
        "files": file_entries,
    }
    (out_dir / f"Interforyta-{version}-windows-x64-msvc.manifest.json").write_text(
        json.dumps(manifest, indent=2) + "\n", encoding="utf-8"
    )
    print(f"PACKAGE_OK archive={zip_name} sha256={archive_sha256} files={len(file_entries)}")
    print(out_new)
    print(out_leg)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--source", type=pathlib.Path, required=True)
    ap.add_argument("--graphoryta", type=pathlib.Path, required=True)
    ap.add_argument("--output", type=pathlib.Path, required=True)
    ap.add_argument("--version", default="1.3.0")
    args = ap.parse_args()
    package_sdk(args.source, args.graphoryta, args.output, args.version)
    return 0


if __name__ == "__main__":
    sys.exit(main())

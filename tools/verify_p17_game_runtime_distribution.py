#!/usr/bin/env python3
"""P17-10: 경량 GameRuntime 배포 경로(P17-06) 및 Windows 게임 수용(P17-07) 검증·매니페스트 도구.

- `cmake --install --component Core` 기반 독립 설치 패키지 감사 (IDE/SDK/Research/Sandbox 의존성 0)
- 범용 게임 HUD GXML/GCSS -> `.guir` Data IR 컴파일
- 독립 외부 게임 소비자(`tests/game-runtime-consumer`) clean configure/build/CTest 실행
- Windows D3D12 3D+HUD+World-Space+Gamepad(`gui_sdk_game_hud.exe`) WARP/물리 GPU 검증 수집
- 실제 예산 한계, 백엔드 지원/미지원 명시, GCSS Game/Native/Graphics 정책 매니페스트 생성 및 검증
"""

from __future__ import annotations

import argparse
import hashlib
import json
import re
import shutil
import subprocess
import sys
from pathlib import Path
from typing import Any

REPO_ROOT = Path(__file__).resolve().parents[1]
DEFAULT_BUILD_DIR = REPO_ROOT / "out" / "p15-18-sdk-win"
DEFAULT_INSTALL_DIR = REPO_ROOT / "out" / "p17-10-core-install"
DEFAULT_CONSUMER_BUILD_DIR = REPO_ROOT / "out" / "p17-10-game-consumer-build"
DEFAULT_MANIFEST_PATH = (
    REPO_ROOT
    / "benchmarks"
    / "results"
    / "phase17"
    / "2026-12-02"
    / "win-game-runtime-dist-01"
    / "game_runtime_manifest.json"
)
VCVARS64 = Path(r"C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat")


def sha256_bytes(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(65536), b""):
            h.update(chunk)
    return h.hexdigest()


def run_cmd(cmd: list[str], cwd: Path | None = None) -> subprocess.CompletedProcess[str]:
    proc = subprocess.run(
        cmd,
        cwd=str(cwd or REPO_ROOT),
        capture_output=True,
        text=True,
        encoding="utf-8",
        errors="replace",
    )
    if proc.returncode != 0:
        raise RuntimeError(
            f"Command failed (rc={proc.returncode}): {' '.join(cmd)}\nSTDOUT:\n{proc.stdout}\nSTDERR:\n{proc.stderr}"
        )
    return proc


def run_vcvars_cmd(shell_cmd: str, cwd: Path | None = None) -> subprocess.CompletedProcess[str]:
    full = f'call "{VCVARS64}" && {shell_cmd}'
    proc = subprocess.run(
        full,
        cwd=str(cwd or REPO_ROOT),
        shell=True,
        capture_output=True,
        text=True,
        encoding="utf-8",
        errors="replace",
    )
    if proc.returncode != 0:
        raise RuntimeError(
            f"Command failed (rc={proc.returncode}): {full}\nSTDOUT:\n{proc.stdout}\nSTDERR:\n{proc.stderr}"
        )
    return proc


def audit_core_headers_for_sandbox_api(core_include_dir: Path) -> list[str]:
    """공개 Core 헤더에 Sandbox 전용 API/심볼이 노출되지 않았는지 감사한다."""
    findings: list[str] = []
    pattern = re.compile(r"\b[A-Za-z_]*Sandbox[A-Za-z0-9_]*\b")
    for hdr in sorted(core_include_dir.rglob("*.hpp")):
        text = hdr.read_text(encoding="utf-8", errors="replace")
        for idx, line in enumerate(text.splitlines(), 1):
            stripped = line.strip()
            if stripped.startswith("//") or stripped.startswith("*"):
                continue
            if pattern.search(stripped):
                findings.append(f"{hdr.name}:{idx}: {stripped}")
    return findings


def audit_installed_core_package(install_prefix: Path) -> dict[str, Any]:
    """설치된 경량 Core 패키지의 파일·타깃 의존성을 감사한다."""
    cmake_dir = install_prefix / "lib" / "cmake" / "GraphicsUI"
    targets_file = cmake_dir / "GraphicsUITargets.cmake"
    config_file = cmake_dir / "GraphicsUIConfig.cmake"
    if not targets_file.exists() or not config_file.exists():
        raise RuntimeError(f"Installed GraphicsUI CMake config missing under {cmake_dir}")

    targets_text = targets_file.read_text(encoding="utf-8", errors="replace")
    forbidden_targets = ["GraphicsSDK::Core", "GraphicsUI::Research", "GraphicsUI::SdkRenderer", "gui_sdk_ide"]
    leaked_targets = [t for t in forbidden_targets if t in targets_text]

    lib_files = sorted(p.name for p in (install_prefix / "lib").glob("*.lib"))
    core_headers = sorted(p.name for p in (install_prefix / "include" / "graphics-ui" / "core").glob("*.hpp"))
    sandbox_hits = audit_core_headers_for_sandbox_api(install_prefix / "include" / "graphics-ui" / "core")

    return {
        "install_prefix": str(install_prefix.relative_to(REPO_ROOT)).replace("\\", "/"),
        "libraries": lib_files,
        "core_header_count": len(core_headers),
        "leaked_forbidden_targets": leaked_targets,
        "sandbox_specific_api_hits": sandbox_hits,
        "ide_dependency_count": len(leaked_targets),
        "sandbox_specific_api_count": len(sandbox_hits),
    }


def build_manifest(
    build_dir: Path,
    install_dir: Path,
    consumer_build_dir: Path,
) -> dict[str, Any]:
    # 1. Clean Core install staging
    if install_dir.exists():
        shutil.rmtree(install_dir)
    run_cmd(
        [
            "cmake",
            "--install",
            str(build_dir),
            "--component",
            "Core",
            "--prefix",
            str(install_dir),
        ]
    )

    pkg_audit = audit_installed_core_package(install_dir)
    if pkg_audit["ide_dependency_count"] != 0 or pkg_audit["sandbox_specific_api_count"] != 0:
        raise RuntimeError(f"Package audit failed: {pkg_audit}")

    # 2. Validate & compile generic game HUD GXML/GCSS -> .guir Data IR
    consumer_src = REPO_ROOT / "tests" / "game-runtime-consumer"
    ir_out = install_dir / "generic_game_hud.guir"
    ir_map = install_dir / "generic_game_hud.sourcemap.json"
    run_cmd(
        [
            sys.executable,
            str(REPO_ROOT / "tools" / "gxmlc.py"),
            "--validate",
            "--markup",
            str(consumer_src / "hud.gxml"),
        ]
    )
    run_cmd(
        [
            sys.executable,
            str(REPO_ROOT / "tools" / "gxmlc.py"),
            "--compile-ir",
            "--markup",
            str(consumer_src / "hud.gxml"),
            "--style",
            str(consumer_src / "hud.gcss"),
            "--output",
            str(ir_out),
            "--source-map",
            str(ir_map),
        ]
    )
    ir_bytes = ir_out.stat().st_size
    ir_sha = sha256_file(ir_out)

    # 3. Clean external game consumer configure, build, and CTest run
    if consumer_build_dir.exists():
        shutil.rmtree(consumer_build_dir)
    configure_cmd = (
        f'cmake -G Ninja -S "{consumer_src}" -B "{consumer_build_dir}" '
        f'-DCMAKE_BUILD_TYPE=Release '
        f'-DCMAKE_PREFIX_PATH="{install_dir}" '
        f'-DGUI_GAME_HUD_IR="{ir_out}"'
    )
    run_vcvars_cmd(configure_cmd)
    run_vcvars_cmd(f'cmake --build "{consumer_build_dir}" -j 8')
    ctest_proc = run_cmd(["ctest", "--test-dir", str(consumer_build_dir), "--output-on-failure", "-V"])
    consumer_line = ""
    for line in ctest_proc.stdout.splitlines():
        if "game_runtime_consumer PASS" in line:
            consumer_line = line.strip()
            break
    if not consumer_line:
        raise RuntimeError(f"Expected game_runtime_consumer PASS line not found:\n{ctest_proc.stdout}")

    # 4. Windows D3D12 3D+HUD+World-Space+Gamepad reference captures (WARP & physical GPU)
    hud_exe = build_dir / "gui_sdk_game_hud.exe"
    warp_proc = run_cmd([str(hud_exe), "--verify", "--warp"])
    gpu_proc = run_cmd([str(hud_exe), "--verify"])
    warp_out = warp_proc.stdout.strip()
    gpu_out = gpu_proc.stdout.strip()
    if "PASS" not in warp_out or "PASS" not in gpu_out:
        raise RuntimeError(f"gui_sdk_game_hud verification failed: warp={warp_out!r}, gpu={gpu_out!r}")

    manifest: dict[str, Any] = {
        "schema_version": 1,
        "task_id": "P17-10",
        "parent_tasks": ["P17-06", "P17-07"],
        "as_of": "2026-12-02",
        "platform_scope": "Windows x64 Win32 + D3D12 + Installed GraphicsUI::Core 0.0.1 EXACT",
        "package_audit": pkg_audit,
        "data_ir": {
            "markup": "tests/game-runtime-consumer/hud.gxml",
            "style": "tests/game-runtime-consumer/hud.gcss",
            "ir_bytes": ir_bytes,
            "ir_sha256": ir_sha,
            "compiler": "tools/gxmlc.py --validate --compile-ir",
        },
        "external_consumer_verification": {
            "project": "tests/game-runtime-consumer",
            "find_package": "GraphicsUI 0.0.1 EXACT CONFIG REQUIRED",
            "clean_build_passed": True,
            "ctest_passed": True,
            "result_line": consumer_line,
            "verified_contracts": [
                "data_ir_mount_and_headless_render",
                "data_only_capability_whitelist_reject_native_fs_net_and_unauthorized_assets",
                "budget_limits_and_atomic_rollback_nodes_textures_events",
                "multi_aspect_safe_area_16_9_4_3_21_9_and_no_hidden_capture",
                "gamepad_dpad_confirm_cancel_owner_return",
                "world_space_3d_projection_depth_occlusion_back_cull_and_front_picking",
            ],
        },
        "windows_d3d12_reference_captures": {
            "executable": "gui_sdk_game_hud.exe",
            "warp_validation_on": {
                "command": "gui_sdk_game_hud.exe --verify --warp",
                "passed": True,
                "output": warp_out,
            },
            "physical_gpu_gtx_1660_super": {
                "command": "gui_sdk_game_hud.exe --verify",
                "passed": True,
                "output": gpu_out,
            },
        },
        "runtime_limits_actual": {
            "default_max_nodes": 256,
            "default_max_texture_bytes": 16 * 1024 * 1024,
            "default_max_event_queue": 64,
            "default_max_events_per_frame": 16,
            "default_max_cpu_budget_us": 2000.0,
            "consumer_test_budget": {
                "max_nodes": 8,
                "max_texture_bytes": 2 * 1024 * 1024,
                "max_event_queue": 4,
                "max_events_per_frame": 2,
                "max_cpu_budget_us": 1500.0,
            },
        },
        "backend_support_actual": {
            "windows_d3d12_win32": {
                "status": "verified",
                "details": "WARP (validation-on) and physical NVIDIA GeForce GTX 1660 SUPER verified for 3D depth viewport + Screen-Space HUD + World-Space UI + Gamepad",
            },
            "linux_vulkan_x11_wayland": {
                "status": "unverified_explicit",
                "details": "Core GameRuntimeHost is OS-independent, but Linux physical Vulkan/X11/Wayland game consumer acceptance remains deferred under parent P17-06/P17-07",
            },
            "macos_metal_appkit": {
                "status": "unverified_explicit",
                "details": "Metal renderer (P11-06) and AppKit host (P11-11) are not available on this Windows-only host; explicitly unsupported in this Windows manifest",
            },
        },
        "gcss_profile_policy": {
            "game_profile": {
                "supported": ["padding", "gap", "color", "background", "width", "height", "left", "top", "anchor/safe-area via GameRuntimeHost"],
                "explicitly_unsupported": ["arbitrary OS window chrome manipulation", "native script execution", "filesystem/network URL fetching", "unbounded GPU blur/filter chains"],
            },
            "native_profile": {
                "supported": ["Core layout/style tokens", "Light/Dark resource dictionary themes", "DPI logical scaling"],
                "explicitly_unsupported": ["OS-specific widget subclassing inside Core public API"],
            },
            "graphics_profile": {
                "supported": ["3D viewport composition via SdkRenderer", "World-Space 4x4 projection & depth occlusion"],
                "explicitly_unsupported": ["Sandbox-specific engine hooks (0 Sandbox APIs in GraphicsUI::Core)"],
            },
        },
        "preserved_parent_scope": {
            "P17-06": "planned (multi-OS packaging & selective module distribution across Linux/macOS)",
            "P17-07": "planned (multi-OS P9-07 acceptance including physical gamepad hardware & P12-11/P13-06 prerequisites)",
        },
    }

    payload_for_hash = json.dumps(manifest, sort_keys=True, ensure_ascii=False).encode("utf-8")
    manifest["manifest_sha256"] = sha256_bytes(payload_for_hash)
    return manifest


def check_manifest(manifest_path: Path) -> list[str]:
    errors: list[str] = []
    if not manifest_path.exists():
        return [f"Manifest not found: {manifest_path}"]
    data = json.loads(manifest_path.read_text(encoding="utf-8"))
    recorded_hash = data.get("manifest_sha256")
    if not isinstance(recorded_hash, str) or len(recorded_hash) != 64:
        errors.append("Missing or malformed manifest_sha256")
    else:
        copy = dict(data)
        copy.pop("manifest_sha256", None)
        actual_hash = sha256_bytes(json.dumps(copy, sort_keys=True, ensure_ascii=False).encode("utf-8"))
        if actual_hash != recorded_hash:
            errors.append(f"manifest_sha256 mismatch: expected {recorded_hash}, got {actual_hash}")

    pkg = data.get("package_audit", {})
    if pkg.get("ide_dependency_count") != 0:
        errors.append(f"IDE/forbidden dependency detected: {pkg.get('leaked_forbidden_targets')}")
    if pkg.get("sandbox_specific_api_count") != 0:
        errors.append(f"Sandbox-specific API detected: {pkg.get('sandbox_specific_api_hits')}")

    ext = data.get("external_consumer_verification", {})
    if not ext.get("clean_build_passed") or not ext.get("ctest_passed"):
        errors.append("External game consumer clean build or CTest did not pass")

    backends = data.get("backend_support_actual", {})
    if backends.get("windows_d3d12_win32", {}).get("status") != "verified":
        errors.append("windows_d3d12_win32 backend must be verified")
    if backends.get("linux_vulkan_x11_wayland", {}).get("status") != "unverified_explicit":
        errors.append("linux_vulkan_x11_wayland must explicitly record unverified_explicit")
    if backends.get("macos_metal_appkit", {}).get("status") != "unverified_explicit":
        errors.append("macos_metal_appkit must explicitly record unverified_explicit")

    policy = data.get("gcss_profile_policy", {})
    for profile in ("game_profile", "native_profile", "graphics_profile"):
        if not policy.get(profile, {}).get("explicitly_unsupported"):
            errors.append(f"gcss_profile_policy.{profile} must explicitly list unsupported features")

    return errors


def main() -> int:
    parser = argparse.ArgumentParser(description="Verify P17-10 lightweight GameRuntime distribution and manifest.")
    parser.add_argument("--write", action="store_true", help="Run full install/audit/consumer/D3D12 verify and write manifest.")
    parser.add_argument("--check", action="store_true", help="Verify sealed manifest integrity and policy fields.")
    parser.add_argument("--manifest", type=Path, default=DEFAULT_MANIFEST_PATH)
    parser.add_argument("--build-dir", type=Path, default=DEFAULT_BUILD_DIR)
    parser.add_argument("--install-dir", type=Path, default=DEFAULT_INSTALL_DIR)
    parser.add_argument("--consumer-build-dir", type=Path, default=DEFAULT_CONSUMER_BUILD_DIR)
    args = parser.parse_args()

    if not args.write and not args.check:
        args.check = True

    if args.write:
        manifest = build_manifest(args.build_dir, args.install_dir, args.consumer_build_dir)
        args.manifest.parent.mkdir(parents=True, exist_ok=True)
        args.manifest.write_text(json.dumps(manifest, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
        print(
            f"[P17-10] Manifest written: {args.manifest.relative_to(REPO_ROOT)} "
            f"(sha256={manifest['manifest_sha256'][:12]}, ir_bytes={manifest['data_ir']['ir_bytes']}, "
            f"ide_deps=0, sandbox_apis=0)"
        )

    if args.check:
        errors = check_manifest(args.manifest)
        if errors:
            for e in errors:
                print(f"[P17-10] FAIL: {e}", file=sys.stderr)
            return 1
        print(f"[P17-10] Manifest check PASS ({args.manifest.relative_to(REPO_ROOT)})")

    return 0


if __name__ == "__main__":
    raise SystemExit(main())

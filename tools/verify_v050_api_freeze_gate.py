#!/usr/bin/env python3
"""v0.5.0 (P19-14): 1.0 API/ABI Freeze 초안, 크로스 플랫폼 경계 감사 및 Windows 안정성 게이트 검증기."""

from __future__ import annotations

import argparse
import hashlib
import json
import re
import subprocess
import sys
from pathlib import Path
from typing import Any

REPO_ROOT = Path(__file__).resolve().parents[1]
DEFAULT_BUILD_DIR = REPO_ROOT / "out" / "v0.1.0-sdk050-win"
DEFAULT_MANIFEST_PATH = (
    REPO_ROOT
    / "benchmarks"
    / "results"
    / "phase19"
    / "2026-12-03"
    / "v050-api-freeze-gate-01"
    / "v050_freeze_manifest.json"
)


def sha256_bytes(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def run_cmd(cmd: list[str]) -> subprocess.CompletedProcess[str]:
    proc = subprocess.run(
        cmd,
        cwd=str(REPO_ROOT),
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


def build_manifest(build_dir: Path, soak_sec: int) -> dict[str, Any]:
    # 1. Public API & CP949 & OS/GPU boundary audit
    api_proc = run_cmd([sys.executable, str(REPO_ROOT / "tools" / "audit_public_api.py"), "--check"])
    api_line = api_proc.stdout.strip().splitlines()[-1]

    # 2. Offline docs & link integrity
    docs_proc = run_cmd([sys.executable, str(REPO_ROOT / "tools" / "generate_api_docs.py"), "--check"])
    docs_line = docs_proc.stdout.strip().splitlines()[-1]

    # 3. Core ABI probe + all 15 SDK adapter WARP tests (including v0.2.0 modern RHI & v0.3.0 stencil/concurrent)
    ctest_regex = "^(core_api_compat_probe|sdk_adapter_warp_)"
    ctest_proc = run_cmd(["ctest", "--test-dir", str(build_dir), "-R", ctest_regex, "--output-on-failure"])
    passed_lines = [ln.strip() for ln in ctest_proc.stdout.splitlines() if "Passed" in ln]
    if len(passed_lines) < 15:
        raise RuntimeError(f"Expected >=15 Core+SDK WARP CTests to pass:\n{ctest_proc.stdout}")

    # 4. Physical GPU (GTX 1660 SUPER) swapchain soak on GraphicsSDK 0.5.0
    soak_proc = run_cmd([str(build_dir / "gui_sdk_game_hud.exe"), "--soak-sec", str(soak_sec)])
    soak_line = ""
    for ln in soak_proc.stdout.splitlines():
        if "SOAK_BENCH PASS" in ln:
            soak_line = ln.strip()
            break
    if not soak_line:
        raise RuntimeError(f"SOAK_BENCH PASS line missing:\n{soak_proc.stdout}")

    m_drift = re.search(r"ws_drift_mib=([-\d.]+)", soak_line)
    m_gdi = re.search(r"gdi_start=(\d+)\s+gdi_end=(\d+)", soak_line)
    m_user = re.search(r"user_start=(\d+)\s+user_end=(\d+)", soak_line)
    ws_drift_mib = float(m_drift.group(1)) if m_drift else 999.0
    gdi_delta = (int(m_gdi.group(2)) - int(m_gdi.group(1))) if m_gdi else 999
    user_delta = (int(m_user.group(2)) - int(m_user.group(1))) if m_user else 999
    if ws_drift_mib > 32.0 or abs(gdi_delta) > 2 or abs(user_delta) > 2:
        raise RuntimeError(f"Soak stability threshold exceeded: drift={ws_drift_mib}, gdi={gdi_delta}, user={user_delta}")

    manifest: dict[str, Any] = {
        "schema_version": 1,
        "task_id": "P19-14",
        "version": "0.5.0",
        "api_freeze_stage": "0.5.0-freeze-draft",
        "sdk_version": "0.5.0",
        "as_of": "2026-12-03",
        "public_api_audit": {
            "passed": True,
            "summary": api_line,
            "os_gpu_boundary_violations": 0,
        },
        "offline_docs_audit": {
            "passed": True,
            "summary": docs_line,
        },
        "core_and_sdk_warp_ctest": {
            "passed_count": len(passed_lines),
            "passed_tests": passed_lines,
        },
        "windows_physical_gpu_soak": {
            "executable": "gui_sdk_game_hud.exe",
            "soak_sec": soak_sec,
            "passed": True,
            "ws_drift_mib": ws_drift_mib,
            "gdi_delta": gdi_delta,
            "user_delta": user_delta,
            "output": soak_line,
            "historical_300s_reference": "P11-09 (preserved immutable)",
        },
        "cross_platform_extension_boundaries": {
            "v1_0_0_ga_target": "Windows x64 (Win32 + D3D12)",
            "v1_1_0_deferred": "Linux (Vulkan + X11/Wayland + PangoFT2/XIM)",
            "v1_2_0_deferred": "macOS (Metal + AppKit) + 3-OS CI matrix",
            "core_abi_os_independent": True,
        },
    }
    manifest["manifest_sha256"] = sha256_bytes(json.dumps(manifest, sort_keys=True, ensure_ascii=False).encode("utf-8"))
    return manifest


def check_manifest(manifest_path: Path) -> list[str]:
    if not manifest_path.exists():
        return [f"Manifest not found: {manifest_path}"]
    data = json.loads(manifest_path.read_text(encoding="utf-8"))
    rec = data.get("manifest_sha256", "")
    copy = dict(data)
    copy.pop("manifest_sha256", None)
    actual = sha256_bytes(json.dumps(copy, sort_keys=True, ensure_ascii=False).encode("utf-8"))
    errors: list[str] = []
    if rec != actual:
        errors.append(f"manifest_sha256 mismatch: expected {rec}, got {actual}")
    if data.get("api_freeze_stage") != "0.5.0-freeze-draft":
        errors.append("api_freeze_stage must be 0.5.0-freeze-draft")
    if data.get("public_api_audit", {}).get("os_gpu_boundary_violations") != 0:
        errors.append("OS/GPU boundary violations must be 0")
    if data.get("core_and_sdk_warp_ctest", {}).get("passed_count", 0) < 15:
        errors.append("Expected >=15 Core+SDK WARP CTests")
    if not data.get("windows_physical_gpu_soak", {}).get("passed"):
        errors.append("Windows physical GPU soak must pass")
    return errors


def main() -> int:
    parser = argparse.ArgumentParser(description="Verify v0.5.0 API freeze and stability gate.")
    parser.add_argument("--write", action="store_true")
    parser.add_argument("--check", action="store_true")
    parser.add_argument("--build-dir", type=Path, default=DEFAULT_BUILD_DIR)
    parser.add_argument("--manifest", type=Path, default=DEFAULT_MANIFEST_PATH)
    parser.add_argument("--soak-sec", type=int, default=10)
    args = parser.parse_args()
    if not args.write and not args.check:
        args.check = True

    if args.write:
        manifest = build_manifest(args.build_dir, args.soak_sec)
        args.manifest.parent.mkdir(parents=True, exist_ok=True)
        args.manifest.write_text(json.dumps(manifest, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
        print(
            f"[v0.5.0] Freeze gate manifest written: {args.manifest.relative_to(REPO_ROOT)} "
            f"(sha256={manifest['manifest_sha256'][:12]}, ctests={manifest['core_and_sdk_warp_ctest']['passed_count']}, "
            f"ws_drift_mib={manifest['windows_physical_gpu_soak']['ws_drift_mib']})"
        )
    if args.check:
        errors = check_manifest(args.manifest)
        if errors:
            for e in errors:
                print(f"[v0.5.0] FAIL: {e}", file=sys.stderr)
            return 1
        print(f"[v0.5.0] Freeze gate manifest check PASS ({args.manifest.relative_to(REPO_ROOT)})")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

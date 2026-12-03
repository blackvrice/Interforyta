#!/usr/bin/env python3
"""v0.4.0 (P11-25): 5종 Windows 제품군 통합 검증 및 IDE<->Designer AOT IR 왕복 검증기.

- 5종 제품 앱 WARP CTest 및 물리 GPU(NVIDIA GeForce GTX 1660 SUPER) 직접 검증
- IDE 자체 시작 화면(examples/ide/screens/start_screen.{gxml,gcss})의
  Designer D3D12 편집·검증(--verify-file) + gxmlc.py 오프라인 AOT IR 컴파일 E2E
- 불변 매니페스트(v040_suite_manifest.json) SHA-256 봉인 및 --check 검증
"""

from __future__ import annotations

import argparse
import hashlib
import json
import subprocess
import sys
import tempfile
from pathlib import Path
from typing import Any

REPO_ROOT = Path(__file__).resolve().parents[1]
DEFAULT_BUILD_DIR = REPO_ROOT / "out" / "v0.1.0-sdk050-win"
DEFAULT_MANIFEST_PATH = (
    REPO_ROOT
    / "benchmarks"
    / "results"
    / "phase11"
    / "2026-12-03"
    / "v040-product-suite-01"
    / "v040_suite_manifest.json"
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


def build_manifest(build_dir: Path) -> dict[str, Any]:
    # 1. CTest WARP suite covering all 5 apps + Core ABI probe
    ctest_regex = "^(core_api_compat_probe|sdk_ide_(mvp|lsp_e2e)_warp|sdk_designer_(mvp|ide_start_screen)_warp|sdk_game_hud_warp|sdk_controls_gallery_warp|sdk_code_editor_warp)$"
    ctest_proc = run_cmd(["ctest", "--test-dir", str(build_dir), "-R", ctest_regex, "--output-on-failure"])
    passed_lines = [ln.strip() for ln in ctest_proc.stdout.splitlines() if "Passed" in ln]
    if len(passed_lines) < 7:
        raise RuntimeError(f"Expected >=7 WARP product suite CTests to pass:\n{ctest_proc.stdout}")

    # 2. Physical GPU (NVIDIA GeForce GTX 1660 SUPER) direct runs for all 5 product apps
    gpu_runs: dict[str, str] = {}
    gpu_cmds = {
        "gui_sdk_ide": [str(build_dir / "gui_sdk_ide.exe"), "--verify"],
        "gui_sdk_designer": [str(build_dir / "gui_sdk_designer.exe"), "--verify"],
        "gui_sdk_game_hud": [str(build_dir / "gui_sdk_game_hud.exe"), "--verify"],
        "gui_sdk_controls_gallery": [str(build_dir / "gui_sdk_controls_gallery.exe"), "--verify"],
        "gui_sdk_code_editor": [str(build_dir / "gui_sdk_code_editor.exe"), "--verify"],
    }
    for name, cmd in gpu_cmds.items():
        p = run_cmd(cmd)
        out = p.stdout.strip().splitlines()[-1] if p.stdout.strip() else ""
        if "PASS" not in out:
            raise RuntimeError(f"Physical GPU run for {name} did not print PASS: {p.stdout}")
        gpu_runs[name] = out

    # 3. IDE <-> Designer start_screen GXML/GCSS round-trip + gxmlc.py AOT IR E2E
    gxml = REPO_ROOT / "examples" / "ide" / "screens" / "start_screen.gxml"
    gcss = REPO_ROOT / "examples" / "ide" / "screens" / "start_screen.gcss"
    model = REPO_ROOT / "examples" / "ide" / "screens" / "start_screen.model.json"
    designer_screen = run_cmd([str(build_dir / "gui_sdk_designer.exe"), "--verify-file", str(gxml), str(gcss)])
    designer_screen_out = designer_screen.stdout.strip().splitlines()[-1]

    with tempfile.TemporaryDirectory(prefix="v040_aot_") as tmp:
        ir_out = Path(tmp) / "start_screen.guir"
        map_out = Path(tmp) / "start_screen.sourcemap.json"
        run_cmd([sys.executable, str(REPO_ROOT / "tools" / "gxmlc.py"), "--validate", "--markup", str(gxml), "--model", str(model)])
        run_cmd(
            [
                sys.executable,
                str(REPO_ROOT / "tools" / "gxmlc.py"),
                "--compile-ir",
                "--markup",
                str(gxml),
                "--style",
                str(gcss),
                "--model",
                str(model),
                "--output",
                str(ir_out),
                "--source-map",
                str(map_out),
            ]
        )
        ir_bytes = ir_out.stat().st_size
        map_bytes = map_out.stat().st_size

    manifest: dict[str, Any] = {
        "schema_version": 1,
        "task_id": "P11-25",
        "version": "0.4.0",
        "sdk_version": "0.5.0",
        "as_of": "2026-12-03",
        "warp_product_ctest": {
            "passed_count": len(passed_lines),
            "passed_tests": passed_lines,
        },
        "physical_gpu_product_suite": {
            "app_count": len(gpu_runs),
            "results": gpu_runs,
        },
        "ide_designer_aot_roundtrip": {
            "markup": "examples/ide/screens/start_screen.gxml",
            "style": "examples/ide/screens/start_screen.gcss",
            "designer_gpu_result": designer_screen_out,
            "aot_ir_bytes": ir_bytes,
            "source_map_bytes": map_bytes,
        },
    }
    manifest["manifest_sha256"] = sha256_bytes(json.dumps(manifest, sort_keys=True, ensure_ascii=False).encode("utf-8"))
    return manifest


def check_manifest(manifest_path: Path) -> list[str]:
    if not manifest_path.exists():
        return [f"Manifest missing: {manifest_path}"]
    data = json.loads(manifest_path.read_text(encoding="utf-8"))
    rec = data.get("manifest_sha256", "")
    copy = dict(data)
    copy.pop("manifest_sha256", None)
    actual = sha256_bytes(json.dumps(copy, sort_keys=True, ensure_ascii=False).encode("utf-8"))
    errors: list[str] = []
    if rec != actual:
        errors.append(f"manifest_sha256 mismatch: expected {rec}, got {actual}")
    if data.get("physical_gpu_product_suite", {}).get("app_count") != 5:
        errors.append("Expected 5 physical GPU product suite runs")
    if data.get("warp_product_ctest", {}).get("passed_count", 0) < 7:
        errors.append("Expected >=7 WARP product CTests")
    return errors


def main() -> int:
    parser = argparse.ArgumentParser(description="Verify v0.4.0 5-app Windows product suite.")
    parser.add_argument("--write", action="store_true")
    parser.add_argument("--check", action="store_true")
    parser.add_argument("--build-dir", type=Path, default=DEFAULT_BUILD_DIR)
    parser.add_argument("--manifest", type=Path, default=DEFAULT_MANIFEST_PATH)
    args = parser.parse_args()
    if not args.write and not args.check:
        args.check = True

    if args.write:
        manifest = build_manifest(args.build_dir)
        args.manifest.parent.mkdir(parents=True, exist_ok=True)
        args.manifest.write_text(json.dumps(manifest, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
        print(
            f"[v0.4.0] Suite manifest written: {args.manifest.relative_to(REPO_ROOT)} "
            f"(sha256={manifest['manifest_sha256'][:12]}, warp_ctests={manifest['warp_product_ctest']['passed_count']}, "
            f"gpu_apps=5/5, aot_ir={manifest['ide_designer_aot_roundtrip']['aot_ir_bytes']}B)"
        )
    if args.check:
        errors = check_manifest(args.manifest)
        if errors:
            for e in errors:
                print(f"[v0.4.0] FAIL: {e}", file=sys.stderr)
            return 1
        print(f"[v0.4.0] Suite manifest check PASS ({args.manifest.relative_to(REPO_ROOT)})")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

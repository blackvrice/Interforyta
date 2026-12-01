#!/usr/bin/env python3
"""P18-10: Windows D3D12 신규 제품 3종(IDE, Visual Designer, Game Runtime HUD) 통합 성능 기준선 러너.

각 워크로드를 독립 프로세스로 직렬 반복 실행해 정확성(exit 0 + PASS)과 wall-clock P50/P95/P99/Max(ms)를
물리 GPU(hardware)와 WARP(software, validation-on)로 분리 측정하고 JSON/Markdown 증거를 저장한다.
미측정 GPU 타임스탬프·VRAM 필드는 null 정책을 준수한다.
"""

from __future__ import annotations

import argparse
import datetime as dt
import json
import math
import platform
import subprocess
import sys
import time
from pathlib import Path


def percentile(sorted_vals: list[float], ratio: float) -> float:
    if not sorted_vals:
        return 0.0
    idx = max(0, min(len(sorted_vals) - 1, math.ceil(ratio * len(sorted_vals)) - 1))
    return round(sorted_vals[idx], 3)


def git_head_sha(repo_root: Path) -> str:
    try:
        r = subprocess.run(
            ["git", "rev-parse", "HEAD"],
            cwd=repo_root,
            capture_output=True,
            text=True,
            timeout=10,
            check=True,
        )
        return r.stdout.strip()
    except Exception:
        return "unknown"


def run_workload(
    name: str,
    cmd: list[str],
    cwd: Path,
    warmup: int,
    repeats: int,
) -> dict:
    total_runs = warmup + repeats
    measured_ms: list[float] = []
    pass_count = 0
    sample_stdout = ""
    failures: list[dict] = []

    for i in range(total_runs):
        t0 = time.perf_counter()
        proc = subprocess.run(
            cmd,
            cwd=cwd,
            capture_output=True,
            text=True,
            encoding="utf-8",
            errors="replace",
            timeout=120,
        )
        elapsed_ms = (time.perf_counter() - t0) * 1000.0
        ok = proc.returncode == 0 and ("PASS" in proc.stdout)
        if i >= warmup:
            if ok:
                pass_count += 1
                measured_ms.append(elapsed_ms)
                if not sample_stdout:
                    sample_stdout = proc.stdout.strip()
            else:
                failures.append(
                    {
                        "run_index": i - warmup,
                        "returncode": proc.returncode,
                        "stdout": proc.stdout.strip()[:400],
                        "stderr": proc.stderr.strip()[:400],
                    }
                )

    sorted_ms = sorted(measured_ms)
    return {
        "workload": name,
        "command": cmd,
        "warmup_runs": warmup,
        "measured_runs": repeats,
        "passed_runs": pass_count,
        "correctness_pass": pass_count == repeats and len(failures) == 0,
        "process_wall_ms": {
            "p50": percentile(sorted_ms, 0.50) if sorted_ms else None,
            "p95": percentile(sorted_ms, 0.95) if sorted_ms else None,
            "p99": percentile(sorted_ms, 0.99) if sorted_ms else None,
            "max": round(sorted_ms[-1], 3) if sorted_ms else None,
            "samples": [round(x, 3) for x in measured_ms],
        },
        "gpu_timestamp_ms": None,
        "vram_dedicated_bytes": None,
        "sample_stdout": sample_stdout,
        "failures": failures,
    }


def main() -> int:
    parser = argparse.ArgumentParser(description="Run P18-10 Windows D3D12 new-product baseline benchmarks")
    parser.add_argument("--build-dir", default="out/p15-18-sdk-win", help="Built SDK examples directory")
    parser.add_argument(
        "--out-dir",
        default="benchmarks/results/phase18/2026-12-01/win-d3d12-baseline-01",
        help="Output evidence directory",
    )
    parser.add_argument("--warmup", type=int, default=1)
    parser.add_argument("--repeats", type=int, default=5)
    args = parser.parse_args()

    repo_root = Path(__file__).resolve().parent.parent
    build_dir = (repo_root / args.build_dir).resolve()
    out_dir = (repo_root / args.out_dir).resolve()
    out_dir.mkdir(parents=True, exist_ok=True)

    ide_exe = str(build_dir / "gui_sdk_ide.exe")
    dsg_exe = str(build_dir / "gui_sdk_designer.exe")
    hud_exe = str(build_dir / "gui_sdk_game_hud.exe")
    start_gxml = str(repo_root / "examples/ide/screens/start_screen.gxml")
    start_gcss = str(repo_root / "examples/ide/screens/start_screen.gcss")

    matrix = [
        ("ide_d3d12_hardware", [ide_exe, "--verify"]),
        ("ide_d3d12_warp_validation", [ide_exe, "--verify", "--warp"]),
        ("designer_start_screen_d3d12_hardware", [dsg_exe, "--verify-file", start_gxml, start_gcss]),
        ("designer_start_screen_d3d12_warp_validation", [dsg_exe, "--verify-file", start_gxml, start_gcss, "--warp"]),
        ("game_hud_3d_d3d12_hardware", [hud_exe, "--verify"]),
        ("game_hud_3d_d3d12_warp_validation", [hud_exe, "--verify", "--warp"]),
    ]

    results = []
    all_ok = True
    for name, cmd in matrix:
        res = run_workload(name, cmd, repo_root, args.warmup, args.repeats)
        results.append(res)
        if not res["correctness_pass"]:
            all_ok = False
        print(
            f"[{name}] pass={res['passed_runs']}/{res['measured_runs']} "
            f"p50={res['process_wall_ms']['p50']}ms p95={res['process_wall_ms']['p95']}ms "
            f"max={res['process_wall_ms']['max']}ms"
        )

    manifest = {
        "task_id": "P18-10",
        "parent_task_id": "P18-01",
        "timestamp_utc": dt.datetime.now(dt.timezone.utc).isoformat(),
        "git_head": git_head_sha(repo_root),
        "environment": {
            "os": platform.platform(),
            "machine": platform.machine(),
            "python": sys.version.split()[0],
            "build_dir": str(args.build_dir),
            "execution_policy": "serial_independent_process_offscreen",
        },
        "all_correctness_passed": all_ok,
        "workloads": results,
    }

    manifest_path = out_dir / "baseline_manifest.json"
    manifest_path.write_text(json.dumps(manifest, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")

    lines = [
        "# P18-10 Windows D3D12 신규 제품 3종 통합 성능 기준선",
        "",
        f"- **Git HEAD:** `{manifest['git_head']}`",
        f"- **환경:** `{manifest['environment']['os']}` (`{args.build_dir}`, 직렬 독립 프로세스, 오프스크린)",
        f"- **전체 정확성:** `{'PASS' if all_ok else 'FAIL'}` (warmup {args.warmup}회 + 측정 {args.repeats}회)",
        "",
        "| 워크로드 | 정확성 | Wall P50 (ms) | Wall P95 (ms) | Wall P99 (ms) | Wall Max (ms) | GPU Timestamp | VRAM |",
        "| --- | --- | ---: | ---: | ---: | ---: | --- | --- |",
    ]
    for r in results:
        w = r["process_wall_ms"]
        lines.append(
            f"| `{r['workload']}` | {r['passed_runs']}/{r['measured_runs']} PASS | "
            f"{w['p50']} | {w['p95']} | {w['p99']} | {w['max']} | `null` | `null` |"
        )
    (out_dir / "SUMMARY.md").write_text("\n".join(lines) + "\n", encoding="utf-8")
    return 0 if all_ok else 1


if __name__ == "__main__":
    raise SystemExit(main())

#!/usr/bin/env python3
"""P18-11: Windows D3D12 신규 제품 3종(IDE, Visual Designer, Game Runtime HUD)
Startup 단계별 계측 및 유휴(Idle) 전/후 쌍(Paired Before/After) 벤치마크 러너.

각 앱을 숨김 HWND 격리 환경에서 직렬 실행하여:
- Before(`--legacy-poll-loop`, 기존 PeekMessageW + Sleep 폴링 루프)
- After(기본값, GetMessageW 완전 이벤트 구동 + dirty-only present)
에 대해 반복 기동(Startup) 및 20초 유휴(20s Idle) 구간의
startup 단계 시간, idle CPU(ms), idle present 횟수, loop wakeups, Working Set(bytes)을 비교 기록한다.
"""

from __future__ import annotations

import argparse
import datetime as dt
import json
import math
import platform
import subprocess
import sys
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


def parse_bench_line(stdout: str) -> dict | None:
    for line in stdout.splitlines():
        if "STARTUP_IDLE_BENCH PASS" not in line:
            continue
        parsed: dict[str, object] = {}
        for tok in line.strip().split():
            if "=" not in tok:
                continue
            k, v = tok.split("=", 1)
            if k in ("app", "mode", "backend"):
                parsed[k] = v
            elif k in ("idle_presents", "loop_wakeups", "working_set_bytes"):
                parsed[k] = int(v)
            else:
                parsed[k] = float(v)
        return parsed
    return None


def summarize_metric(samples: list[float]) -> dict:
    s = sorted(samples)
    if not s:
        return {"p50": None, "p95": None, "max": None, "samples": []}
    return {
        "p50": percentile(s, 0.50),
        "p95": percentile(s, 0.95),
        "max": round(s[-1], 3),
        "samples": [round(x, 3) for x in samples],
    }


def run_series(
    label: str,
    cmd: list[str],
    cwd: Path,
    warmup: int,
    repeats: int,
    timeout_sec: int,
) -> dict:
    total = warmup + repeats
    records: list[dict] = []
    failures: list[dict] = []

    for i in range(total):
        proc = subprocess.run(
            cmd,
            cwd=cwd,
            capture_output=True,
            text=True,
            encoding="utf-8",
            errors="replace",
            timeout=timeout_sec,
        )
        parsed = parse_bench_line(proc.stdout)
        ok = proc.returncode == 0 and parsed is not None
        if i >= warmup:
            if ok and parsed is not None:
                records.append(parsed)
            else:
                failures.append(
                    {
                        "run_index": i - warmup,
                        "returncode": proc.returncode,
                        "stdout": proc.stdout.strip()[:400],
                        "stderr": proc.stderr.strip()[:400],
                    }
                )

    return {
        "label": label,
        "command": cmd,
        "warmup_runs": warmup,
        "measured_runs": repeats,
        "passed_runs": len(records),
        "correctness_pass": len(records) == repeats and len(failures) == 0,
        "app_init_ms": summarize_metric([float(r["app_init_ms"]) for r in records]),
        "window_surface_ms": summarize_metric([float(r["window_surface_ms"]) for r in records]),
        "first_present_ms": summarize_metric([float(r["first_present_ms"]) for r in records]),
        "startup_total_ms": summarize_metric([float(r["startup_total_ms"]) for r in records]),
        "idle_wall_ms": summarize_metric([float(r["idle_wall_ms"]) for r in records]),
        "idle_cpu_ms": summarize_metric([float(r["idle_cpu_ms"]) for r in records]),
        "idle_presents": summarize_metric([float(r["idle_presents"]) for r in records]),
        "loop_wakeups": summarize_metric([float(r["loop_wakeups"]) for r in records]),
        "working_set_bytes": summarize_metric([float(r["working_set_bytes"]) for r in records]),
        "gpu_timestamp_ms": None,
        "vram_dedicated_bytes": None,
        "failures": failures,
    }


def main() -> int:
    parser = argparse.ArgumentParser(description="Run P18-11 Windows D3D12 startup/idle before/after benchmarks")
    parser.add_argument("--build-dir", default="out/p15-18-sdk-win")
    parser.add_argument("--out-dir", default="benchmarks/results/phase18/2026-12-01/win-d3d12-startup-idle-01")
    parser.add_argument("--startup-warmup", type=int, default=1)
    parser.add_argument("--startup-repeats", type=int, default=3)
    parser.add_argument("--short-idle-ms", type=int, default=2000)
    parser.add_argument("--long-idle-ms", type=int, default=20000)
    args = parser.parse_args()

    repo_root = Path(__file__).resolve().parent.parent
    build_dir = (repo_root / args.build_dir).resolve()
    out_dir = (repo_root / args.out_dir).resolve()
    out_dir.mkdir(parents=True, exist_ok=True)

    ide_exe = str(build_dir / "gui_sdk_ide.exe")
    designer_exe = str(build_dir / "gui_sdk_designer.exe")
    game_hud_exe = str(build_dir / "gui_sdk_game_hud.exe")
    ide_workspace = str(repo_root / "examples/ide/screens")
    start_gxml = str(repo_root / "examples/ide/screens/start_screen.gxml")
    start_gcss = str(repo_root / "examples/ide/screens/start_screen.gcss")

    apps = [
        ("ide", [ide_exe, ide_workspace]),
        ("designer", [designer_exe, start_gxml, start_gcss]),
        ("game_hud", [game_hud_exe]),
    ]

    startup_results: list[dict] = []
    long_idle_results: list[dict] = []

    for app_name, base_cmd in apps:
        for mode_name, extra in [("before_legacy_poll", ["--legacy-poll-loop"]), ("after_event_driven", [])]:
            label = f"{app_name}_startup_{mode_name}"
            cmd = base_cmd + ["--bench-idle-ms", str(args.short_idle_ms)] + extra
            print(f"[P18-11] Running {label} (warmup={args.startup_warmup}, repeats={args.startup_repeats})...", flush=True)
            res = run_series(label, cmd, repo_root, args.startup_warmup, args.startup_repeats, timeout_sec=60)
            startup_results.append(res)
            print(
                f"  -> pass={res['passed_runs']}/{res['measured_runs']} "
                f"startup_p50={res['startup_total_ms']['p50']}ms "
                f"idle_cpu_p50={res['idle_cpu_ms']['p50']}ms "
                f"wakeups_p50={res['loop_wakeups']['p50']} "
                f"presents_p50={res['idle_presents']['p50']}",
                flush=True,
            )

    for app_name, base_cmd in apps:
        for mode_name, extra in [("before_legacy_poll", ["--legacy-poll-loop"]), ("after_event_driven", [])]:
            label = f"{app_name}_idle20s_{mode_name}"
            cmd = base_cmd + ["--bench-idle-ms", str(args.long_idle_ms)] + extra
            print(f"[P18-11] Running {label} (idle={args.long_idle_ms}ms, repeats=1)...", flush=True)
            res = run_series(label, cmd, repo_root, warmup=0, repeats=1, timeout_sec=90)
            long_idle_results.append(res)
            print(
                f"  -> pass={res['passed_runs']}/{res['measured_runs']} "
                f"idle_wall={res['idle_wall_ms']['p50']}ms "
                f"idle_cpu={res['idle_cpu_ms']['p50']}ms "
                f"wakeups={res['loop_wakeups']['p50']} "
                f"presents={res['idle_presents']['p50']} "
                f"ws_mib={round((res['working_set_bytes']['p50'] or 0.0) / (1024*1024), 2)}",
                flush=True,
            )

    all_passed = all(r["correctness_pass"] for r in startup_results + long_idle_results)
    manifest = {
        "schema_version": 1,
        "task_id": "P18-11",
        "parent_task_id": "P18-02",
        "recorded_at_utc": dt.datetime.now(dt.timezone.utc).isoformat(),
        "git_head": git_head_sha(repo_root),
        "environment": {
            "os": platform.platform(),
            "machine": platform.machine(),
            "python": sys.version.split()[0],
            "build_dir": args.build_dir,
            "window_mode": "hidden_hwnd_d3d12_hardware",
            "execution_policy": "serial_isolated_processes",
        },
        "null_policy": "gpu_timestamp_ms and vram_dedicated_bytes are null because GPU timestamp/VRAM counters were not instrumented in this run.",
        "all_correctness_passed": all_passed,
        "startup_short_idle_results": startup_results,
        "long_idle_20s_results": long_idle_results,
    }

    manifest_path = out_dir / "startup_idle_manifest.json"
    manifest_path.write_text(json.dumps(manifest, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")

    lines = [
        "# P18-11 Windows D3D12 신규 제품 3종 Startup / 20s Idle 전·후 쌍 벤치마크 요약",
        "",
        f"- **기록 시각(UTC):** `{manifest['recorded_at_utc']}`",
        f"- **Git HEAD:** `{manifest['git_head']}`",
        f"- **환경:** `{manifest['environment']['os']}` (`{args.build_dir}`, 숨김 HWND + D3D12 물리 GPU, 직렬 실행)",
        f"- **정확성 전체 통과:** `{'PASS' if all_passed else 'FAIL'}`",
        "",
        "## 1. 반복 기동(Startup) + 2초 유휴 (Warmup 1 + Measured 3)",
        "",
        "| 워크로드 | PASS | Startup Total P50 (ms) | App Init P50 (ms) | Surface P50 (ms) | First Present P50 (ms) | Idle CPU P50 (ms) | Idle Presents P50 | Loop Wakeups P50 | Working Set P50 (MiB) |",
        "|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|",
    ]
    for r in startup_results:
        ws_mib = round((r["working_set_bytes"]["p50"] or 0.0) / (1024 * 1024), 2)
        lines.append(
            f"| `{r['label']}` | {r['passed_runs']}/{r['measured_runs']} | "
            f"{r['startup_total_ms']['p50']} | {r['app_init_ms']['p50']} | "
            f"{r['window_surface_ms']['p50']} | {r['first_present_ms']['p50']} | "
            f"{r['idle_cpu_ms']['p50']} | {r['idle_presents']['p50']} | "
            f"{r['loop_wakeups']['p50']} | {ws_mib} |"
        )

    lines.extend(
        [
            "",
            "## 2. 20초 장시간 유휴(20s Idle) 전·후 비교",
            "",
            "| 워크로드 | PASS | Idle Wall (ms) | Idle CPU (ms) | Idle Presents | Loop Wakeups | Working Set (MiB) | GPU Timestamp | Dedicated VRAM |",
            "|---|---:|---:|---:|---:|---:|---:|---:|---:|",
        ]
    )
    for r in long_idle_results:
        ws_mib = round((r["working_set_bytes"]["p50"] or 0.0) / (1024 * 1024), 2)
        lines.append(
            f"| `{r['label']}` | {r['passed_runs']}/{r['measured_runs']} | "
            f"{r['idle_wall_ms']['p50']} | {r['idle_cpu_ms']['p50']} | "
            f"{r['idle_presents']['p50']} | {r['loop_wakeups']['p50']} | "
            f"{ws_mib} | `null` | `null` |"
        )

    summary_path = out_dir / "SUMMARY.md"
    summary_path.write_text("\n".join(lines) + "\n", encoding="utf-8")
    print(f"[P18-11] Wrote {manifest_path} and {summary_path}", flush=True)
    return 0 if all_passed else 1


if __name__ == "__main__":
    raise SystemExit(main())

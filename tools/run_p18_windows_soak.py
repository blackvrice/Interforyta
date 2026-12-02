#!/usr/bin/env python3
"""P18-15: Windows D3D12 신규 제품 3종(IDE, Visual Designer, Game Runtime HUD)
장시간(60초 Soak + 10초 유휴 정리) 메모리(Working Set)·GDI/USER 핸들·지연시간 안정성 실측 러너.
"""

from __future__ import annotations

import argparse
import datetime as dt
import json
import platform
import subprocess
from pathlib import Path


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


def parse_soak_line(stdout: str) -> dict | None:
    for line in stdout.splitlines():
        if "SOAK_BENCH PASS" not in line:
            continue
        rec: dict[str, object] = {}
        for tok in line.strip().split():
            if "=" not in tok:
                continue
            k, v = tok.split("=", 1)
            if k in ("app", "backend"):
                rec[k] = v
            elif k in ("soak_sec", "frames", "gdi_start", "gdi_end", "user_start", "user_end", "idle_wakeups"):
                rec[k] = int(v)
            else:
                rec[k] = float(v)
        return rec
    return None


def main() -> int:
    parser = argparse.ArgumentParser(description="Run P18-15 Windows D3D12 3-app long-run soak suite")
    parser.add_argument("--build-dir", default="out/p15-18-sdk-win")
    parser.add_argument("--out-dir", default="benchmarks/results/phase18/2026-12-02/win-d3d12-soak-01")
    parser.add_argument("--soak-sec", type=int, default=60)
    args = parser.parse_args()

    repo_root = Path(__file__).resolve().parent.parent
    build_dir = (repo_root / args.build_dir).resolve()
    out_dir = (repo_root / args.out_dir).resolve()
    out_dir.mkdir(parents=True, exist_ok=True)

    workloads = [
        ("ide", [str(build_dir / "gui_sdk_ide.exe"), str(repo_root / "examples/ide/screens"), "--soak-sec", str(args.soak_sec)]),
        (
            "designer",
            [
                str(build_dir / "gui_sdk_designer.exe"),
                str(repo_root / "examples/ide/screens/start_screen.gxml"),
                str(repo_root / "examples/ide/screens/start_screen.gcss"),
                "--soak-sec",
                str(args.soak_sec),
            ],
        ),
        ("game_hud", [str(build_dir / "gui_sdk_game_hud.exe"), "--soak-sec", str(args.soak_sec)]),
    ]

    results: list[dict] = []
    for name, cmd in workloads:
        print(f"[P18-15] Running {name} ({args.soak_sec}s soak + 10s idle cleanup, D3D12 hardware)...", flush=True)
        proc = subprocess.run(
            cmd,
            cwd=repo_root,
            capture_output=True,
            text=True,
            encoding="utf-8",
            errors="replace",
            timeout=args.soak_sec + 90,
        )
        parsed = parse_soak_line(proc.stdout)
        ok = proc.returncode == 0 and parsed is not None
        entry = {
            "workload": name,
            "command": cmd,
            "returncode": proc.returncode,
            "pass": ok,
            "metrics": parsed,
            "gpu_timestamp_ms": None,
            "vram_dedicated_bytes": None,
            "stderr_tail": proc.stderr.strip()[-300:],
        }
        results.append(entry)
        if ok and parsed is not None:
            print(
                f"  -> PASS frames={parsed['frames']} p50={parsed['frame_p50_ms']}ms "
                f"p99={parsed['frame_p99_ms']}ms ws={parsed['ws_start_mib']}->{parsed['ws_after_idle_mib']}MiB "
                f"(drift={parsed['ws_drift_mib']:+.3f}MiB) "
                f"gdi={parsed['gdi_start']}->{parsed['gdi_end']} user={parsed['user_start']}->{parsed['user_end']}",
                flush=True,
            )
        else:
            print(f"  -> FAIL rc={proc.returncode} stderr={entry['stderr_tail']}", flush=True)

    all_passed = all(r["pass"] for r in results)
    manifest = {
        "schema_version": 1,
        "task_id": "P18-15",
        "parent_task_id": "P18-08",
        "recorded_at_utc": dt.datetime.now(dt.timezone.utc).isoformat(),
        "git_head": git_head_sha(repo_root),
        "environment": {
            "os": platform.platform(),
            "machine": platform.machine(),
            "build_dir": args.build_dir,
            "window_mode": "hidden_hwnd_d3d12_hardware",
            "soak_sec": args.soak_sec,
            "idle_cleanup_sec": 10,
        },
        "null_policy": "gpu_timestamp_ms and vram_dedicated_bytes are null because GPU timestamp/VRAM counters were not instrumented.",
        "all_passed": all_passed,
        "workloads": results,
    }

    manifest_path = out_dir / "soak_manifest.json"
    manifest_path.write_text(json.dumps(manifest, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")

    lines = [
        f"# P18-15 Windows D3D12 신규 제품 3종 장시간 Soak({args.soak_sec}초 + 10초 유휴 정리) 실측 요약",
        "",
        f"- **기록 시각(UTC):** `{manifest['recorded_at_utc']}`",
        f"- **Git HEAD:** `{manifest['git_head']}`",
        f"- **환경:** `{manifest['environment']['os']}` (`{args.build_dir}`, 숨김 HWND + D3D12 물리 GPU, 직렬 실행)",
        f"- **전체 통과:** `{'PASS' if all_passed else 'FAIL'}`",
        "",
        "| 제품 | PASS | 프레임 수 | Frame P50 (ms) | Frame P95 (ms) | Frame P99 (ms) | WS Start→End→Idle (MiB) | WS Drift (MiB) | GDI 핸들 | USER 핸들 | Idle Wakeups |",
        "|---|---:|---:|---:|---:|---:|---|---:|---|---|---:|",
    ]
    for r in results:
        m = r["metrics"] or {}
        if r["pass"]:
            lines.append(
                f"| `{r['workload']}` | PASS | {m['frames']} | {m['frame_p50_ms']:.3f} | "
                f"{m['frame_p95_ms']:.3f} | {m['frame_p99_ms']:.3f} | "
                f"{m['ws_start_mib']:.2f} → {m['ws_end_mib']:.2f} → {m['ws_after_idle_mib']:.2f} | "
                f"{m['ws_drift_mib']:+.3f} | {m['gdi_start']}→{m['gdi_end']} | "
                f"{m['user_start']}→{m['user_end']} | {m['idle_wakeups']} |"
            )
        else:
            lines.append(f"| `{r['workload']}` | FAIL | - | - | - | - | - | - | - | - | - |")

    summary_path = out_dir / "SUMMARY.md"
    summary_path.write_text("\n".join(lines) + "\n", encoding="utf-8")
    print(f"[P18-15] Wrote {manifest_path} and {summary_path}", flush=True)
    return 0 if all_passed else 1


if __name__ == "__main__":
    raise SystemExit(main())

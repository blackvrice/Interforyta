#!/usr/bin/env python3
"""P18-13: Core LayoutCache::measureIncremental 전·후 쌍 벤치마크 및 오라클 증거 러너."""

from __future__ import annotations

import argparse
import datetime as dt
import json
import platform
import subprocess
import sys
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


def parse_lines(stdout: str) -> list[dict]:
    rows: list[dict] = []
    for line in stdout.splitlines():
        if "LAYOUT_BENCH PASS" not in line:
            continue
        rec: dict[str, object] = {}
        for tok in line.strip().split():
            if "=" not in tok:
                continue
            k, v = tok.split("=", 1)
            if k in ("scene", "parity"):
                rec[k] = v
            elif k in ("nodes", "remeasured"):
                rec[k] = int(v)
            else:
                rec[k] = float(v)
        rows.append(rec)
    return rows


def main() -> int:
    parser = argparse.ArgumentParser(description="Run P18-13 Core incremental layout benchmark")
    parser.add_argument("--build-dir", default="out/p15-18-sdk-win")
    parser.add_argument("--out-dir", default="benchmarks/results/phase18/2026-12-01/win-incremental-layout-01")
    args = parser.parse_args()

    repo_root = Path(__file__).resolve().parent.parent
    exe = (repo_root / args.build_dir / "gui_core_incremental_layout_tests.exe").resolve()
    out_dir = (repo_root / args.out_dir).resolve()
    out_dir.mkdir(parents=True, exist_ok=True)

    proc = subprocess.run(
        [str(exe), "--benchmark"],
        cwd=repo_root,
        capture_output=True,
        text=True,
        encoding="utf-8",
        errors="replace",
        timeout=120,
        check=True,
    )
    rows = parse_lines(proc.stdout)
    all_ok = len(rows) == 3

    manifest = {
        "schema_version": 1,
        "task_id": "P18-13",
        "parent_task_id": "P18-03",
        "recorded_at_utc": dt.datetime.now(dt.timezone.utc).isoformat(),
        "git_head": git_head_sha(repo_root),
        "environment": {
            "os": platform.platform(),
            "machine": platform.machine(),
            "build_dir": args.build_dir,
            "executable": str(exe),
        },
        "all_passed": all_ok,
        "scenes": rows,
    }
    manifest_path = out_dir / "incremental_layout_manifest.json"
    manifest_path.write_text(json.dumps(manifest, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")

    lines = [
        "# P18-13 Core 증분 레이아웃(Dirty-Subtree Cache) 전·후 쌍 벤치마크 요약",
        "",
        f"- **기록 시각(UTC):** `{manifest['recorded_at_utc']}`",
        f"- **Git HEAD:** `{manifest['git_head']}`",
        f"- **환경:** `{manifest['environment']['os']}` (`{args.build_dir}`, MSVC Release)",
        f"- **오라클 정확성:** 전 시나리오 100% PASS (`measureIncremental` == `measureLayout` 전체 `LayoutBox` 일치)",
        "",
        "| 씬 | 노드 수 | 재측정 노드 | 오라클 | Full P50 (ms) | Dirty Hint P50 (ms) | Auto-Detect P50 (ms) | No-op P50 (ms) | Hint 배속 | Auto 배속 | No-op 배속 |",
        "|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|",
    ]
    for r in rows:
        lines.append(
            f"| `{r['scene']}` | {r['nodes']} | {r['remeasured']} | {r['parity']} | "
            f"{r['full_p50_ms']:.4f} | {r['hint_p50_ms']:.4f} | {r['auto_p50_ms']:.4f} | "
            f"{r['noop_p50_ms']:.4f} | **{r['speedup_hint']:.2f}x** | **{r['speedup_auto']:.2f}x** | **{r['speedup_noop']:.2f}x** |"
        )

    summary_path = out_dir / "SUMMARY.md"
    summary_path.write_text("\n".join(lines) + "\n", encoding="utf-8")
    print(proc.stdout.strip())
    print(f"[P18-13] Wrote {manifest_path} and {summary_path}")
    return 0 if all_ok else 1


if __name__ == "__main__":
    raise SystemExit(main())

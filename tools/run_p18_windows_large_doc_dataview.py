#!/usr/bin/env python3
"""P18-14: 1/10/100 MiB 대용량 문서(CodeEditorModel) 및 100k 행 데이터 뷰(VirtualCanvasModel + MultiSelectionModel)
성능·가시 가상화·메모리 실측 러너.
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


def parse_kv(line: str) -> dict:
    rec: dict[str, object] = {}
    for tok in line.strip().split():
        if "=" not in tok:
            continue
        k, v = tok.split("=", 1)
        if k in ("size_mib", "total_lines", "max_realized_lines", "rows", "max_realized_rows"):
            rec[k] = int(v)
        else:
            rec[k] = float(v)
    return rec


def main() -> int:
    parser = argparse.ArgumentParser(description="Run P18-14 large document & 100k dataview benchmark")
    parser.add_argument("--build-dir", default="out/p15-18-sdk-win")
    parser.add_argument("--out-dir", default="benchmarks/results/phase18/2026-12-02/win-large-doc-dataview-01")
    args = parser.parse_args()

    repo_root = Path(__file__).resolve().parent.parent
    exe = (repo_root / args.build_dir / "gui_core_large_doc_dataview_bench.exe").resolve()
    out_dir = (repo_root / args.out_dir).resolve()
    out_dir.mkdir(parents=True, exist_ok=True)

    proc = subprocess.run(
        [str(exe), "--benchmark"],
        cwd=repo_root,
        capture_output=True,
        text=True,
        encoding="utf-8",
        errors="replace",
        timeout=180,
        check=True,
    )

    doc_rows: list[dict] = []
    dataview_row: dict | None = None
    for line in proc.stdout.splitlines():
        if "DOC_BENCH PASS" in line:
            doc_rows.append(parse_kv(line))
        elif "DATAVIEW_BENCH PASS" in line:
            dataview_row = parse_kv(line)

    all_ok = len(doc_rows) == 3 and dataview_row is not None
    manifest = {
        "schema_version": 1,
        "task_id": "P18-14",
        "parent_task_id": "P18-06",
        "recorded_at_utc": dt.datetime.now(dt.timezone.utc).isoformat(),
        "git_head": git_head_sha(repo_root),
        "environment": {
            "os": platform.platform(),
            "machine": platform.machine(),
            "build_dir": args.build_dir,
            "executable": str(exe),
        },
        "all_passed": all_ok,
        "documents": doc_rows,
        "dataview_100k": dataview_row,
    }

    manifest_path = out_dir / "large_doc_dataview_manifest.json"
    manifest_path.write_text(json.dumps(manifest, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")

    lines = [
        "# P18-14 대용량 문서(1/10/100 MiB) 및 100k 행 데이터 뷰 성능·가상화 실측 요약",
        "",
        f"- **기록 시각(UTC):** `{manifest['recorded_at_utc']}`",
        f"- **Git HEAD:** `{manifest['git_head']}`",
        f"- **환경:** `{manifest['environment']['os']}` (`{args.build_dir}`, MSVC Release)",
        "",
        "## 1. 대용량 문서 (`TextDocument` + `CodeEditorModel`, 분산 편집 50회 + 스크롤 + 클리핑)",
        "",
        "| 문서 크기 | 전체 행 수 | 최대 실체화 행 | 로드 (ms) | 편집 P50 (µs) | 편집 P95 (µs) | 편집 P99 (µs) | 스크롤+레이아웃 P50 (µs) | 스크롤+레이아웃 P99 (µs) | 클리핑 빌드 P50 (µs) | Working Set (MiB) |",
        "|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|",
    ]
    for r in doc_rows:
        lines.append(
            f"| {r['size_mib']} MiB | {r['total_lines']:,} | **{r['max_realized_lines']}** | "
            f"{r['load_ms']:.2f} | {r['edit_p50_us']:.2f} | {r['edit_p95_us']:.2f} | {r['edit_p99_us']:.2f} | "
            f"{r['scroll_layout_p50_us']:.2f} | {r['scroll_layout_p99_us']:.2f} | "
            f"{r['clipped_cmd_p50_us']:.2f} | {r['ws_mib']:.2f} |"
        )

    if dataview_row:
        d = dataview_row
        lines.extend(
            [
                "",
                "## 2. 100,000행 데이터 뷰 (`VirtualCanvasModel` + `MultiSelectionModel`, 스크롤/히트 200회)",
                "",
                "| 전체 행 수 | 최대 실체화 행 | 초기화 (ms) | 50k 범위 선택 (ms) | 50k 역순+필터 (ms) | 스크롤+실체화 P50 (µs) | 스크롤+실체화 P99 (µs) | 히트테스트 P50 (µs) | 히트테스트 P99 (µs) | Working Set (MiB) |",
                "|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|",
                f"| {d['rows']:,} | **{d['max_realized_rows']}** | {d['init_ms']:.2f} | "
                f"{d['range_select_50k_ms']:.2f} | {d['reverse_filter_50k_ms']:.2f} | "
                f"{d['scroll_realize_p50_us']:.2f} | {d['scroll_realize_p99_us']:.2f} | "
                f"{d['hit_p50_us']:.2f} | {d['hit_p99_us']:.2f} | {d['ws_mib']:.2f} |",
            ]
        )

    summary_path = out_dir / "SUMMARY.md"
    summary_path.write_text("\n".join(lines) + "\n", encoding="utf-8")
    print(proc.stdout.strip())
    print(f"[P18-14] Wrote {manifest_path} and {summary_path}")
    return 0 if all_ok else 1


if __name__ == "__main__":
    raise SystemExit(main())

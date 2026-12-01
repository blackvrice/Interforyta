#!/usr/bin/env python3
"""P18-12: Windows GXML/GCSS 증분 AOT 빌드 및 Hot Reload 비용 전·후 쌍 벤치마크 러너.

Clean CLI, Cached CLI(--cache-dir), 상주 증분 워커(--serve-jsonl) 3가지 경로에 대해:
- No-op 빌드
- 스타일(.gcss) 반복 변경
- 마크업(.gxml) 반복 변경
- 스키마/모델(.model.json) 반복 변경
- 잘못된 소스(invalid source) 입력 시 last good 보존
의 P50/P95/Max 지연시간(ms), 출력 SHA-256 바이트 동치성, 상주 워커 Working Set(MiB)을 실측한다.
"""

from __future__ import annotations

import argparse
import ctypes
import datetime as dt
import hashlib
import json
import math
import platform
import subprocess
import sys
import tempfile
import time
from pathlib import Path


def percentile(sorted_vals: list[float], ratio: float) -> float:
    if not sorted_vals:
        return 0.0
    idx = max(0, min(len(sorted_vals) - 1, math.ceil(ratio * len(sorted_vals)) - 1))
    return round(sorted_vals[idx], 3)


def summarize(samples: list[float]) -> dict:
    s = sorted(samples)
    if not s:
        return {"p50": None, "p95": None, "max": None, "samples": []}
    return {
        "p50": percentile(s, 0.50),
        "p95": percentile(s, 0.95),
        "max": round(s[-1], 3),
        "samples": [round(x, 3) for x in samples],
    }


def sha256_file(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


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


def query_pid_working_set_bytes(pid: int) -> int | None:
    if sys.platform != "win32":
        return None
    try:
        class PROCESS_MEMORY_COUNTERS(ctypes.Structure):
            _fields_ = [
                ("cb", ctypes.c_uint32),
                ("PageFaultCount", ctypes.c_uint32),
                ("PeakWorkingSetSize", ctypes.c_size_t),
                ("WorkingSetSize", ctypes.c_size_t),
                ("QuotaPeakPagedPoolUsage", ctypes.c_size_t),
                ("QuotaPagedPoolUsage", ctypes.c_size_t),
                ("QuotaPeakNonPagedPoolUsage", ctypes.c_size_t),
                ("QuotaNonPagedPoolUsage", ctypes.c_size_t),
                ("PagefileUsage", ctypes.c_size_t),
                ("PeakPagefileUsage", ctypes.c_size_t),
            ]

        PROCESS_QUERY_LIMITED_INFORMATION = 0x1000
        PROCESS_VM_READ = 0x0010
        handle = ctypes.windll.kernel32.OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_VM_READ, False, pid)
        if not handle:
            return None
        try:
            pmc = PROCESS_MEMORY_COUNTERS()
            pmc.cb = ctypes.sizeof(pmc)
            ok = ctypes.windll.psapi.GetProcessMemoryInfo(handle, ctypes.byref(pmc), pmc.cb)
            return int(pmc.WorkingSetSize) if ok else None
        finally:
            ctypes.windll.kernel32.CloseHandle(handle)
    except Exception:
        return None


def main() -> int:
    parser = argparse.ArgumentParser(description="Run P18-12 Windows AOT / Hot Reload cost benchmarks")
    parser.add_argument("--out-dir", default="benchmarks/results/phase18/2026-12-01/win-aot-hot-reload-01")
    parser.add_argument("--warmup", type=int, default=3)
    parser.add_argument("--repeats", type=int, default=15)
    args = parser.parse_args()

    repo_root = Path(__file__).resolve().parent.parent
    out_dir = (repo_root / args.out_dir).resolve()
    out_dir.mkdir(parents=True, exist_ok=True)

    gxmlc = repo_root / "tools" / "gxmlc.py"
    src_gxml = (repo_root / "examples" / "ide" / "screens" / "start_screen.gxml").read_bytes()
    src_gcss = (repo_root / "examples" / "ide" / "screens" / "start_screen.gcss").read_bytes()
    src_model = (repo_root / "examples" / "ide" / "screens" / "start_screen.model.json").read_bytes()

    total_iters = args.warmup + args.repeats
    scenarios = ["noop_build", "style_change", "markup_change", "schema_model_change", "invalid_source_rollback"]
    results: dict[str, dict[str, dict]] = {sc: {} for sc in scenarios}
    parity_checks = 0
    parity_passed = 0
    last_good_checks = 0
    last_good_passed = 0
    worker_ws_bytes: int | None = None

    with tempfile.TemporaryDirectory() as tmp:
        work = Path(tmp)
        gxml = work / "start_screen.gxml"
        gcss = work / "start_screen.gcss"
        model = work / "start_screen.model.json"
        out_clean = work / "clean.guir"
        map_clean = work / "clean.sourcemap.json"
        out_cached = work / "cached.guir"
        map_cached = work / "cached.sourcemap.json"
        out_worker = work / "worker.guir"
        map_worker = work / "worker.sourcemap.json"
        cache_cli_dir = work / "cache_cli"
        cache_worker_dir = work / "cache_worker"

        def reset_sources() -> None:
            gxml.write_bytes(src_gxml)
            gcss.write_bytes(src_gcss)
            model.write_bytes(src_model)

        def mutate_source(scenario: str, idx: int) -> None:
            reset_sources()
            if scenario == "style_change":
                color = f"#2563{idx % 90 + 10:02d}".encode("ascii")
                gcss.write_bytes(src_gcss.replace(b"#2563EB", color, 1))
            elif scenario == "markup_change":
                tag = f"Open Project #{idx}".encode("ascii")
                gxml.write_bytes(src_gxml.replace(b"Open Project", tag, 1))
            elif scenario == "schema_model_change":
                obj = json.loads(src_model.decode("utf-8"))
                obj["fields"][f"extra_field_{idx}"] = {"type": "text"}
                model.write_bytes((json.dumps(obj, indent=2) + "\n").encode("utf-8"))
            elif scenario == "invalid_source_rollback":
                if idx % 2 == 0:
                    gxml.write_bytes(b'<Column id="broken"><Label text="unclosed"')
                else:
                    gcss.write_bytes(b"#open-project { invalid_prop: ??? }")

        def run_cli(output: Path, smap: Path, cache_dir: Path | None) -> tuple[bool, float]:
            cmd = [
                sys.executable,
                str(gxmlc),
                "--compile-ir",
                "--markup",
                str(gxml),
                "--style",
                str(gcss),
                "--model",
                str(model),
                "--output",
                str(output),
                "--source-map",
                str(smap),
            ]
            if cache_dir is not None:
                cmd += ["--cache-dir", str(cache_dir)]
            t0 = time.perf_counter()
            proc = subprocess.run(cmd, capture_output=True, text=True, timeout=30)
            return proc.returncode == 0, (time.perf_counter() - t0) * 1000.0

        worker = subprocess.Popen(
            [sys.executable, str(gxmlc), "--serve-jsonl"],
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            text=True,
            encoding="utf-8",
        )
        assert worker.stdin is not None and worker.stdout is not None
        req_seq = 0

        def run_worker(output: Path, smap: Path, cache_dir: Path) -> tuple[bool, float, str]:
            nonlocal req_seq
            req_seq += 1
            payload = {
                "id": req_seq,
                "mode": "binary",
                "markup": str(gxml),
                "style": str(gcss),
                "model": str(model),
                "output": str(output),
                "source_map": str(smap),
                "cache_dir": str(cache_dir),
            }
            t0 = time.perf_counter()
            worker.stdin.write(json.dumps(payload) + "\n")
            worker.stdin.flush()
            resp = json.loads(worker.stdout.readline())
            elapsed = (time.perf_counter() - t0) * 1000.0
            return bool(resp.get("ok")), elapsed, str(resp.get("cache_status", "error"))

        try:
            # 사전 정상 빌드(last good 확보 및 noop/cache 프라이밍)
            reset_sources()
            ok_c, _ = run_cli(out_clean, map_clean, None)
            ok_ca, _ = run_cli(out_cached, map_cached, cache_cli_dir)
            ok_w, _, _ = run_worker(out_worker, map_worker, cache_worker_dir)
            assert ok_c and ok_ca and ok_w

            for sc in scenarios:
                clean_ms: list[float] = []
                cached_ms: list[float] = []
                worker_ms: list[float] = []
                worker_hits = 0

                if sc == "invalid_source_rollback":
                    reset_sources()
                    run_cli(out_clean, map_clean, None)
                    run_cli(out_cached, map_cached, cache_cli_dir)
                    run_worker(out_worker, map_worker, cache_worker_dir)
                    lg_clean = (out_clean.read_bytes(), out_clean.stat().st_mtime_ns)
                    lg_cached = (out_cached.read_bytes(), out_cached.stat().st_mtime_ns)
                    lg_worker = (out_worker.read_bytes(), out_worker.stat().st_mtime_ns)

                for i in range(total_iters):
                    mutate_source(sc, i)
                    ok1, t1 = run_cli(out_clean, map_clean, None)
                    ok2, t2 = run_cli(out_cached, map_cached, cache_cli_dir)
                    ok3, t3, cstat = run_worker(out_worker, map_worker, cache_worker_dir)

                    if sc == "invalid_source_rollback":
                        last_good_checks += 1
                        preserved = (
                            (not ok1)
                            and (not ok2)
                            and (not ok3)
                            and (out_clean.read_bytes(), out_clean.stat().st_mtime_ns) == lg_clean
                            and (out_cached.read_bytes(), out_cached.stat().st_mtime_ns) == lg_cached
                            and (out_worker.read_bytes(), out_worker.stat().st_mtime_ns) == lg_worker
                        )
                        if preserved:
                            last_good_passed += 1
                    else:
                        parity_checks += 1
                        same = ok1 and ok2 and ok3 and (
                            sha256_file(out_clean) == sha256_file(out_cached) == sha256_file(out_worker)
                        )
                        if same:
                            parity_passed += 1

                    if i >= args.warmup:
                        clean_ms.append(t1)
                        cached_ms.append(t2)
                        worker_ms.append(t3)
                        if cstat == "hit":
                            worker_hits += 1

                results[sc] = {
                    "clean_cli_ms": summarize(clean_ms),
                    "cached_cli_ms": summarize(cached_ms),
                    "persistent_worker_ms": summarize(worker_ms),
                    "worker_cache_hits": worker_hits,
                    "speedup_clean_vs_worker_p50": round(
                        (summarize(clean_ms)["p50"] or 0.0) / max(0.001, summarize(worker_ms)["p50"] or 0.001), 2
                    ),
                }
                print(
                    f"[P18-12] {sc}: clean P50={results[sc]['clean_cli_ms']['p50']}ms | "
                    f"cached CLI P50={results[sc]['cached_cli_ms']['p50']}ms | "
                    f"worker P50={results[sc]['persistent_worker_ms']['p50']}ms "
                    f"({results[sc]['speedup_clean_vs_worker_p50']}x)",
                    flush=True,
                )

            worker_ws_bytes = query_pid_working_set_bytes(worker.pid)
            worker.stdin.write(json.dumps({"id": req_seq + 1, "cmd": "shutdown"}) + "\n")
            worker.stdin.flush()
            worker.stdout.readline()
        finally:
            if worker.stdin:
                worker.stdin.close()
            if worker.stdout:
                worker.stdout.close()
            if worker.stderr:
                worker.stderr.close()
            worker.wait(timeout=10)

    all_passed = (parity_checks == parity_passed) and (last_good_checks == last_good_passed)
    manifest = {
        "schema_version": 1,
        "task_id": "P18-12",
        "parent_task_id": "P18-07",
        "recorded_at_utc": dt.datetime.now(dt.timezone.utc).isoformat(),
        "git_head": git_head_sha(repo_root),
        "environment": {
            "os": platform.platform(),
            "machine": platform.machine(),
            "python": sys.version.split()[0],
            "source_fixture": "examples/ide/screens/start_screen.{gxml,gcss,model.json}",
            "warmup_runs": args.warmup,
            "measured_runs": args.repeats,
        },
        "correctness": {
            "output_parity_passed": parity_passed,
            "output_parity_total": parity_checks,
            "invalid_source_last_good_passed": last_good_passed,
            "invalid_source_last_good_total": last_good_checks,
            "all_passed": all_passed,
        },
        "persistent_worker_working_set_bytes": worker_ws_bytes,
        "scenarios": results,
    }

    manifest_path = out_dir / "aot_hot_reload_manifest.json"
    manifest_path.write_text(json.dumps(manifest, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")

    ws_mib = round(worker_ws_bytes / (1024 * 1024), 2) if worker_ws_bytes else None
    lines = [
        "# P18-12 Windows GXML/GCSS 증분 AOT 빌드 및 Hot Reload 비용 실측 요약",
        "",
        f"- **기록 시각(UTC):** `{manifest['recorded_at_utc']}`",
        f"- **Git HEAD:** `{manifest['git_head']}`",
        f"- **환경:** `{manifest['environment']['os']}` / Python `{manifest['environment']['python']}` (warmup {args.warmup} + measured {args.repeats})",
        f"- **정확성 동치성:** `{parity_passed}/{parity_checks}` PASS · **Invalid Source Last-Good 보존:** `{last_good_passed}/{last_good_checks}` PASS",
        f"- **상주 워커 Working Set:** `{ws_mib} MiB` (`{worker_ws_bytes}` bytes)",
        "",
        "| 시나리오 | Clean CLI P50 (ms) | Cached CLI P50 (ms) | 상주 워커 P50 (ms) | 상주 워커 P95 (ms) | Clean 대비 배속 |",
        "|---|---:|---:|---:|---:|---:|",
    ]
    for sc in scenarios:
        r = results[sc]
        lines.append(
            f"| `{sc}` | {r['clean_cli_ms']['p50']} | {r['cached_cli_ms']['p50']} | "
            f"{r['persistent_worker_ms']['p50']} | {r['persistent_worker_ms']['p95']} | "
            f"**{r['speedup_clean_vs_worker_p50']}x** |"
        )

    summary_path = out_dir / "SUMMARY.md"
    summary_path.write_text("\n".join(lines) + "\n", encoding="utf-8")
    print(f"[P18-12] Wrote {manifest_path} and {summary_path} (all_passed={all_passed})", flush=True)
    return 0 if all_passed else 1


if __name__ == "__main__":
    raise SystemExit(main())

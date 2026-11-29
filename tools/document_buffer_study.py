#!/usr/bin/env python3
"""Run fresh, serial, exact-oracle P13-01 buffer comparisons with raw receipts."""
from __future__ import annotations

import argparse
import json
import math
from pathlib import Path
import platform
import statistics
import subprocess
import sys

CANDIDATES = ("flat", "gap", "rope", "piece")
SIZES = (1, 10, 100)
SEEDS = (0x12345678, 0x9E3779B9, 0xD1B54A32)
COUNTS = {"local_edit": 128, "distributed_edit": 128, "read": 256, "undo": 64, "redo": 32}
MIB = 1 << 20


def nearest_rank(values: list[int], percentile: int) -> int:
    return sorted(values)[(len(values) * percentile + 99) // 100 - 1]


def validate(row: dict, candidate: str, size: int, seed: int) -> None:
    if (row["candidate"], row["size_bytes"], row["seed"], row["status"]) != (
        candidate, size * MIB, seed, "pass"
    ):
        raise ValueError("run identity/status mismatch")
    oracle = row["oracle"]
    if (oracle["checkpoints"], oracle["edit_probes"], oracle["timed_reads"]) != (3, 352, 256):
        raise ValueError("oracle coverage mismatch")
    if oracle["exact_bytes"] < size * MIB * 3 - MIB:
        raise ValueError("full exact checkpoints missing")
    if row["memory"]["retired_bytes"] != 0 or row["memory"]["combined_peak_bytes"] < row["memory"]["document_live_bytes"]:
        raise ValueError("memory receipt mismatch")
    if set(row["latency_ns"]) != set(COUNTS):
        raise ValueError("operation set mismatch")
    for name, count in COUNTS.items():
        stat = row["latency_ns"][name]
        values = stat["samples"]
        if stat["count"] != count or len(values) != count or any(
            not isinstance(value, int) or value <= 0 for value in values
        ):
            raise ValueError(f"invalid sample count/value: {name}")
        for p in (50, 95, 99):
            if stat[f"p{p}"] != nearest_rank(values, p):
                raise ValueError(f"invalid percentile: {name} p{p}")


def summarize(rows: list[dict], label: str) -> dict:
    expected = {(c, s * MIB, seed) for c in CANDIDATES for s in SIZES for seed in SEEDS}
    identities = {(r["candidate"], r["size_bytes"], r["seed"]) for r in rows}
    if len(rows) != len(expected) or identities != expected:
        raise ValueError("incomplete or duplicate run matrix")
    identities_by_trace = {}
    for size in SIZES:
        for seed in SEEDS:
            subset = [r for r in rows if r["size_bytes"] == size * MIB and r["seed"] == seed]
            fingerprints = {
                (r["trace_fingerprint"], r["final_fingerprint"], r["oracle"]["exact_bytes"])
                for r in subset
            }
            if len(fingerprints) != 1:
                raise ValueError("candidate traces or exact oracle receipts differ")
            identities_by_trace[f"{size}:{seed}"] = list(next(iter(fingerprints)))
    candidates = {}
    for candidate in CANDIDATES:
        cells = {}
        eligible = True
        for size in SIZES:
            subset = [r for r in rows if r["candidate"] == candidate and r["size_bytes"] == size * MIB]
            limits = [r["memory"]["combined_peak_bytes"] for r in subset]
            # Predeclared resource gate: every run must fit 3.5x input + 1 MiB.
            eligible &= max(limits) <= (7 * size * MIB // 2 + MIB)
            cells[str(size)] = {
                "latency_ns": {
                    kind: {
                        f"p{p}": statistics.median(r["latency_ns"][kind][f"p{p}"] for r in subset)
                        for p in (50, 95, 99)
                    } for kind in COUNTS
                },
                "init_ns_median": statistics.median(r["init_ns"] for r in subset),
                "document_live_bytes_median": statistics.median(r["memory"]["document_live_bytes"] for r in subset),
                "history_live_bytes_median": statistics.median(r["memory"]["history_live_bytes"] for r in subset),
                "combined_peak_bytes_median": statistics.median(limits),
                "combined_peak_bytes_max": max(limits),
                "elements_median": statistics.median(r["structure"]["elements"] for r in subset),
                "depth_max": max(r["structure"]["depth"] for r in subset),
            }
        candidates[candidate] = {"eligible": eligible, "sizes": cells}
    return {"platform": label, "seeds": list(SEEDS), "sizes_mib": list(SIZES),
            "run_count": len(rows), "trace_identities": identities_by_trace, "candidates": candidates}


def select(summaries: list[dict]) -> dict:
    """Equal weight per platform, size, operation P95, and memory peak cell."""
    if not summaries or any(s["trace_identities"] != summaries[0]["trace_identities"] for s in summaries):
        raise ValueError("cross-platform trace identities differ")
    eligible = [c for c in CANDIDATES if all(s["candidates"][c]["eligible"] for s in summaries)]
    if not eligible:
        return {"selected": None, "reason": "no candidate met memory/correctness gate", "scores": {}}
    ratios = {c: [] for c in eligible}
    for summary in summaries:
        for size in SIZES:
            def cell(c: str) -> dict:
                return summary["candidates"][c]["sizes"][str(size)]
            for op in COUNTS:
                fastest = min(cell(c)["latency_ns"][op]["p95"] for c in eligible)
                for c in eligible:
                    ratios[c].append(cell(c)["latency_ns"][op]["p95"] / fastest)
            smallest = min(cell(c)["combined_peak_bytes_median"] for c in eligible)
            for c in eligible:
                ratios[c].append(cell(c)["combined_peak_bytes_median"] / smallest)
    scores = {c: math.exp(statistics.mean(math.log(x) for x in values)) for c, values in ratios.items()}
    best = min(scores.values())
    tied = [c for c in eligible if scores[c] <= best * 1.05]
    # For near ties, lower 100 MiB peak ratio (relative to input) wins.
    memory = {
        c: statistics.mean(s["candidates"][c]["sizes"]["100"]["combined_peak_bytes_median"] / (100 * MIB)
                           for s in summaries) for c in tied
    }
    winner = min(tied, key=lambda c: (memory[c], scores[c], CANDIDATES.index(c)))
    return {"selected": winner, "scores": scores, "eligible": eligible, "within_5_percent": tied,
            "platforms": [s["platform"] for s in summaries],
            "policy": "geomean of ratio to fastest median per-run P95 and smallest median combined peak; each cell equal; <=5% tie uses lower 100MiB peak"}


def write_json(path: Path, value: object) -> None:
    with path.open("x", encoding="utf-8", newline="\n") as stream:
        json.dump(value, stream, indent=2, ensure_ascii=False, allow_nan=False)
        stream.write("\n")


def matrix(exe: Path, output: Path, label: str) -> None:
    output.mkdir(parents=True, exist_ok=False)
    write_json(output / "environment.json", {"platform_label": label, "platform": platform.platform(),
                                              "machine": platform.machine(), "python": sys.version,
                                              "exe": str(exe), "seeds": SEEDS, "sizes_mib": SIZES})
    rows = []
    receipts = []
    # Rotate candidate order per size/round to reduce warm-cache/order effects.
    for round_index, seed in enumerate(SEEDS):
        for size_index, size in enumerate(SIZES):
            rotation = (round_index + size_index) % len(CANDIDATES)
            order = CANDIDATES[rotation:] + CANDIDATES[:rotation]
            for candidate in order:
                identifier = f"r{round_index + 1}-{size:03d}mib-{candidate}"
                command = [str(exe), "--benchmark", candidate, str(size), str(seed)]
                print(identifier, flush=True)
                receipt = {"id": identifier, "command": command}
                try:
                    process = subprocess.run(command, capture_output=True, timeout=180, check=False)
                    (output / f"{identifier}.stdout.json").write_bytes(process.stdout)
                    (output / f"{identifier}.stderr.log").write_bytes(process.stderr)
                    receipt["returncode"] = process.returncode
                    if process.returncode:
                        raise ValueError(f"candidate returned {process.returncode}")
                    row = json.loads(process.stdout)
                    validate(row, candidate, size, seed)
                    rows.append(row)
                    receipt["status"] = "pass"
                except (subprocess.TimeoutExpired, KeyError, TypeError, ValueError, OSError) as error:
                    if isinstance(error, subprocess.TimeoutExpired):
                        (output / f"{identifier}.stdout.json").write_bytes(error.stdout or b"")
                        (output / f"{identifier}.stderr.log").write_bytes(error.stderr or b"")
                    receipt.update(status="failed", error=str(error))
                    print(f"{identifier}: {error}", file=sys.stderr, flush=True)
                receipts.append(receipt)
    write_json(output / "receipts.json", receipts)
    if any(r["status"] != "pass" for r in receipts):
        raise SystemExit("matrix failed; raw products preserved, no selection")
    for row in rows:
        validate(row, row["candidate"], row["size_bytes"] // MIB, row["seed"])
    summary = summarize(rows, label)
    summary["selection"] = select([summary])
    write_json(output / "summary.json", summary)
    print(json.dumps(summary["selection"]), flush=True)


def main() -> None:
    parser = argparse.ArgumentParser()
    sub = parser.add_subparsers(dest="command", required=True)
    run = sub.add_parser("run")
    run.add_argument("--exe", required=True, type=Path)
    run.add_argument("--output", required=True, type=Path)
    run.add_argument("--platform", required=True)
    combine = sub.add_parser("combine")
    combine.add_argument("--summaries", nargs="+", required=True, type=Path)
    combine.add_argument("--output", required=True, type=Path)
    args = parser.parse_args()
    if args.command == "run":
        matrix(args.exe.resolve(strict=True), args.output, args.platform)
    else:
        summaries = [json.loads(p.read_text(encoding="utf-8")) for p in args.summaries]
        if len({s["platform"] for s in summaries}) != len(summaries):
            raise ValueError("duplicate platform")
        result = select(summaries)
        write_json(args.output, result)
        print(json.dumps(result))


if __name__ == "__main__":
    main()

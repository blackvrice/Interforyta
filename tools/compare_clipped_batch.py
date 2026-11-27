"""Replay the fixed clipped-text microbenchmark without treating it as product acceptance."""
import argparse
import json
from pathlib import Path
import statistics
import sys

import run_product_baseline as base


POLICY = {"pairs": 4, "frames_per_mode": 40, "warmup": 8, "min_gtx_submit_improvement_percent": 15,
          "min_improved_pairs": 3, "max_complete_regression_percent": 10, "max_private_added_bytes": 32 * 1024 * 1024,
          "native_delta": 0, "min_draw_reduction_percent": 50}


def replay(path, adapter):
    rows = base.rows(path.read_text(encoding="utf-8"))
    header = rows[0]
    base.require(header["batch_benchmark"] == "header" and header["pairs"] == POLICY["pairs"] and
                 header["frames"] == POLICY["frames_per_mode"] and header["warmup"] == POLICY["warmup"] and
                 header["validation"] is False and (header["adapter"] == "Microsoft Basic Render Driver") == (adapter == "warp"),
                 "Wrong clipped-text benchmark identity")
    base.require(rows[-1] == {"batch_benchmark": "complete", "correctness": True}, "Incomplete pixel comparison")
    index, pairs = 1, []
    for pair in range(1, POLICY["pairs"] + 1):
        modes = {}
        for reuse in ((False, True) if pair % 2 else (True, False)):
            frames = rows[index:index + POLICY["frames_per_mode"]]
            index += POLICY["frames_per_mode"]
            checkpoint = rows[index]
            index += 1
            base.require(checkpoint["batch_benchmark"] == "checkpoint" and checkpoint["pair"] == pair and
                         checkpoint["reuse"] is reuse and checkpoint["pending"] == 0, "Undrained or misordered batch checkpoint")
            base.require(len(frames) == POLICY["frames_per_mode"] and all(
                row["batch_benchmark"] == "frame" and row["pair"] == pair and row["reuse"] is reuse and row["index"] == i and
                row["pixels"] == header["width"] * header["height"] and (row["clipped"] > 0 if reuse else row["clipped"] == 0) and
                base.finite(row["submit_ms"]) and base.finite(row["complete_ms"]) for i, row in enumerate(frames, 1)),
                "Batch frame sequence, counters or timings differ")
            modes[reuse] = {"submit": base.distribution([f["submit_ms"] for f in frames]),
                "complete": base.distribution([f["complete_ms"] for f in frames]),
                "draws": sum(f["draws"] for f in frames), "scissors": sum(f["scissors"] for f in frames),
                "clipped": sum(f["clipped"] for f in frames), "bytes": sum(f["geometry_bytes"] for f in frames),
                "pixels": sum(f["pixels"] for f in frames), "checkpoint": checkpoint}
        fresh, reuse = modes[False], modes[True]
        base.require(fresh["bytes"] == reuse["bytes"] and fresh["pixels"] == reuse["pixels"] and reuse["scissors"] == 0,
                     "Clipped batching compared different pixels or geometry bytes")
        def change(key):
            return 100 * (reuse[key]["p50"] - fresh[key]["p50"]) / fresh[key]["p50"]
        pairs.append({"pair": pair, "fresh": fresh, "reuse": reuse, "submit_change_percent": change("submit"),
            "complete_change_percent": change("complete"), "draw_reduction_percent": 100 * (fresh["draws"] - reuse["draws"]) / fresh["draws"],
            "native_delta": reuse["checkpoint"]["native_bytes"] - fresh["checkpoint"]["native_bytes"],
            "native_count_delta": reuse["checkpoint"]["native_resources"] - fresh["checkpoint"]["native_resources"],
            "private_delta": reuse["checkpoint"]["private_bytes"] - fresh["checkpoint"]["private_bytes"]})
    base.require(index == len(rows) - 1, "Unexpected batch result records")
    return {"header": header, "pairs": pairs,
            "submit_median_change_percent": statistics.median(p["submit_change_percent"] for p in pairs),
            "complete_median_change_percent": statistics.median(p["complete_change_percent"] for p in pairs)}


def summarize(directory):
    groups = {adapter: replay(directory / f"{adapter}-batch.jsonl", adapter) for adapter in ("warp", "hardware")}
    all_pairs = [p for g in groups.values() for p in g["pairs"]]
    hardware = groups["hardware"]
    checks = {"draw_reduction": all(p["draw_reduction_percent"] >= POLICY["min_draw_reduction_percent"] for p in all_pairs),
        "gtx_submit": hardware["submit_median_change_percent"] <= -POLICY["min_gtx_submit_improvement_percent"] and
            sum(p["submit_change_percent"] < 0 for p in hardware["pairs"]) >= POLICY["min_improved_pairs"],
        "complete_no_regression": all(g["complete_median_change_percent"] <= POLICY["max_complete_regression_percent"] for g in groups.values()),
        "bounded_memory_cost": all(p["native_delta"] == p["native_count_delta"] == POLICY["native_delta"] and
            p["private_delta"] <= POLICY["max_private_added_bytes"] for p in all_pairs)}
    return {"policy": POLICY, "groups": groups, "checks": checks,
            "decision": "isolated_candidate_passed" if all(checks.values()) else "isolated_candidate_not_adopted",
            "product_decision": "diagnostic_only"}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--input", type=Path, required=True, help="Directory containing warp-batch.jsonl and hardware-batch.jsonl")
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    try:
        report = summarize(args.input)
        base.write(args.output, report)
        print(json.dumps(report["checks"]))
        return 0
    except (ValueError, OSError, KeyError, TypeError, IndexError, ZeroDivisionError) as error:
        print(error, file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())

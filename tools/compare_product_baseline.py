"""Pair the same product baseline with one isolated renderer reuse candidate."""
import argparse
import math
from pathlib import Path
import statistics
import subprocess
import sys

import run_product_baseline as base
import run_experiment as runner

MODES = ("fresh", "reuse")
METRICS = ("cpu_frame_ms", "record_ms", "gpu_pass_ms", "completion_wait_ms")
POLICY = {"min_pairs": 4, "gtx_record_min_improvement_percent": 15.0, "gtx_cpu_min_improvement_percent": 10.0,
          "gtx_cpu_min_workloads_improved": 2, "max_median_cpu_regression_percent": 10.0,
          "max_warp_p95_cpu_regression_percent": 20.0, "max_native_added_bytes": 8 * 1024 * 1024,
          "max_private_peak_added_bytes": 32 * 1024 * 1024}


UPLOAD_METRICS = (*METRICS, "upload_ms")
UPLOAD_POLICY = {"min_pairs": 4, "gtx_upload_min_improvement_percent": 15.0, "gtx_cpu_min_improvement_percent": 5.0,
                 "max_cpu_p50_regression_percent": 10.0, "max_warp_cpu_p95_regression_percent": 20.0,
                 "max_native_added_bytes": 18 * 1024 * 1024, "max_private_peak_added_bytes": 32 * 1024 * 1024,
                 "min_workload_reuse_percent": 50.0}

COMMAND_POLICY = {"min_pairs": 4, "gtx_record_min_improvement_percent": 15.0, "gtx_cpu_min_improvement_percent": 5.0,
                  "max_cpu_p50_regression_percent": 10.0, "max_warp_cpu_p95_regression_percent": 20.0,
                  "max_cycle_p50_regression_percent": 10.0, "max_process_cpu_mean_regression_percent": 10.0,
                  "min_workload_reuse_percent": 50.0,
                  "max_native_added_bytes": 8 * 1024 * 1024, "max_private_peak_added_bytes": 32 * 1024 * 1024}

BATCH_POLICY = {"purpose": "product diagnostic only; clipped-screen comparison is independent"}
GEOMETRY_POLICY = {"min_pairs": 4, "min_stage_improvement_percent": 25.0, "min_cpu_improvement_percent": 5.0,
                   "min_reuse_percent": 50.0, "max_cpu_p50_regression_percent": 10.0, "max_cpu_p95_regression_percent": 20.0,
                   "max_cycle_regression_percent": 10.0, "max_private_peak_added_bytes": 32 * 1024 * 1024}
LAYOUT_POLICY = {"min_pairs": 4, "min_stage_improvement_percent": 20.0, "min_stage_improvement_ms": 0.002,
                 "min_reuse_percent": 90.0, "max_cpu_p50_regression_percent": 10.0, "max_cpu_p95_regression_percent": 20.0,
                 "max_cycle_regression_percent": 10.0, "max_private_peak_added_bytes": 16 * 1024 * 1024}


def compare_pair(fresh, reuse, metrics=METRICS):
    base.require(fresh["frame_count"] == reuse["frame_count"] and fresh["compared_pixels"] == reuse["compared_pixels"],
                 "Compared workload counts or pixels differ")
    base.require(fresh["workloads_ms"].keys() == reuse["workloads_ms"].keys(), "Compared workload labels differ")
    changes = {}
    for workload in fresh["workloads_ms"]:
        a, b = fresh["workloads_ms"][workload], reuse["workloads_ms"][workload]
        changes[workload] = {}
        for metric in metrics:
            changes[workload][metric] = {}
            for q in ("p50", "p95", "p99"):
                old, new = a[metric][q], b[metric][q]
                changes[workload][metric][q] = {"fresh": old, "reuse": new,
                    "change_percent": 100 * (new - old) / old if old is not None and new is not None and old > 0 else None}
    memory = {key: reuse["memory"][key]["peak"] - fresh["memory"][key]["peak"]
              for key in ("private_bytes", "native_resource_bytes", "native_resources")}
    return {"workloads": changes, "memory_peak_delta": memory}


def aggregate(pairs):
    first = pairs[0]["workloads"]
    result = {}
    for label, metrics in first.items():
        result[label] = {}
        for metric, quantiles in metrics.items():
            result[label][metric] = {}
            for q in quantiles:
                values = [pair["workloads"][label][metric][q]["change_percent"] for pair in pairs]
                valid = [v for v in values if v is not None]
                result[label][metric][q] = {"pair_changes_percent": values,
                    "median_change_percent": statistics.median(valid) if valid else None,
                    "improved_pairs": sum(v < 0 for v in valid)}
    return result


def decision(groups, pairs):
    if pairs < POLICY["min_pairs"] or not {"settings-warp", "settings-hardware"}.issubset(groups):
        return {"status": "diagnostic_only", "checks": {}}
    hardware, warp = groups["settings-hardware"], groups["settings-warp"]
    checks = {}
    enough = math.ceil(pairs * .75)
    def median(group, label, metric, q): return group["paired_aggregate"][label][metric][q]["median_change_percent"]
    labels = hardware["paired_aggregate"].keys()
    checks["gtx_record_all_workloads"] = all(median(hardware, label, "record_ms", "p50") <= -POLICY["gtx_record_min_improvement_percent"] and
        hardware["paired_aggregate"][label]["record_ms"]["p50"]["improved_pairs"] >= enough for label in labels)
    checks["gtx_cpu_improves"] = sum(median(hardware, label, "cpu_frame_ms", "p50") <= -POLICY["gtx_cpu_min_improvement_percent"] and
        hardware["paired_aggregate"][label]["cpu_frame_ms"]["p50"]["improved_pairs"] >= enough for label in labels) >= POLICY["gtx_cpu_min_workloads_improved"]
    checks["gtx_cpu_no_regression"] = all(median(hardware, label, "cpu_frame_ms", "p50") <= POLICY["max_median_cpu_regression_percent"] for label in labels)
    checks["warp_cpu_no_regression"] = all(median(warp, label, "cpu_frame_ms", "p50") <= POLICY["max_median_cpu_regression_percent"] and
        median(warp, label, "cpu_frame_ms", "p95") <= POLICY["max_warp_p95_cpu_regression_percent"] for label in labels)
    checks["bounded_memory_cost"] = all(0 < pair["memory_peak_delta"]["native_resource_bytes"] <= POLICY["max_native_added_bytes"] and
        pair["memory_peak_delta"]["native_resources"] == 3 and pair["memory_peak_delta"]["private_bytes"] <= POLICY["max_private_peak_added_bytes"]
        for group in (hardware, warp) for pair in group["pairs"])
    return {"status": "adopt_opt_in" if all(checks.values()) else "not_adopted", "checks": checks}


def upload_pair(fresh, reuse):
    result = compare_pair(fresh, reuse, UPLOAD_METRICS)
    a, b = fresh["upload_workload_buffers"], reuse["upload_workload_buffers"]
    base.require(sum(a.values()) == sum(b.values()) and a["total_upload_reused"] == 0, "Upload workload differs between modes")
    base.require(sum(a.values()) > 0, "Upload workload did not stage any data")
    result["upload_workload"] = {"fresh": a, "reuse": b, "reuse_percent": 100 * b["total_upload_reused"] / sum(b.values()),
        "retained": reuse["upload_working_set"]}
    return result


def upload_decision(groups, pairs):
    reports = {}
    for app in base.APPS:
        tags = {f"{app}-warp", f"{app}-hardware"}
        if not tags.issubset(groups): continue
        if pairs < UPLOAD_POLICY["min_pairs"]:
            reports[app] = {"status": "diagnostic_only", "checks": {}}
            continue
        hw, warp = groups[f"{app}-hardware"], groups[f"{app}-warp"]
        labels = hw["paired_aggregate"].keys()
        needed = math.ceil(pairs * .75)
        def eligible(group, label, metric, threshold):
            stat = group["paired_aggregate"][label][metric]["p50"]
            return stat["median_change_percent"] <= -threshold and stat["improved_pairs"] >= needed
        def change(group, label, metric, q): return group["paired_aggregate"][label][metric][q]["median_change_percent"]
        checks = {
            "gtx_upload_all_workloads": all(eligible(hw, label, "upload_ms", UPLOAD_POLICY["gtx_upload_min_improvement_percent"]) for label in labels),
            "gtx_cpu_improves": sum(eligible(hw, label, "cpu_frame_ms", UPLOAD_POLICY["gtx_cpu_min_improvement_percent"]) for label in labels) >= math.ceil(len(labels) * 2 / 3),
            "gtx_cpu_no_regression": all(change(hw, label, "cpu_frame_ms", "p50") <= UPLOAD_POLICY["max_cpu_p50_regression_percent"] for label in labels),
            "warp_cpu_no_regression": all(change(warp, label, "cpu_frame_ms", "p50") <= UPLOAD_POLICY["max_cpu_p50_regression_percent"] and
                change(warp, label, "cpu_frame_ms", "p95") <= UPLOAD_POLICY["max_warp_cpu_p95_regression_percent"] for label in labels),
            "actual_reuse": all(p["upload_workload"]["reuse_percent"] >= UPLOAD_POLICY["min_workload_reuse_percent"] for g in (hw, warp) for p in g["pairs"]),
            "bounded_memory_cost": all(0 < p["memory_peak_delta"]["native_resource_bytes"] <= UPLOAD_POLICY["max_native_added_bytes"] and
                p["memory_peak_delta"]["private_bytes"] <= UPLOAD_POLICY["max_private_peak_added_bytes"] and
                0 < p["upload_workload"]["retained"]["retained_upload_buffers"] <= 16 and
                p["upload_workload"]["retained"]["retained_upload_bytes"] <= 16 * 1024 * 1024 for g in (hw, warp) for p in g["pairs"]),
        }
        reports[app] = {"status": "adopt_opt_in" if all(checks.values()) else "not_adopted", "checks": checks}
    overall = "adopt_opt_in" if any(r["status"] == "adopt_opt_in" for r in reports.values()) else ("not_adopted" if any(r["status"] == "not_adopted" for r in reports.values()) else "diagnostic_only")
    return {"status": overall, "apps": reports}


def cycle_scope(fresh, reuse):
    result = {}
    for key in ("cycle_wall_ms", "process_cpu_ms_per_cycle"):
        # Process CPU ticks are quantized on Windows; many short cycles have zero
        # P50. The mean covers total measured process CPU ticks over all cycles.
        statistic = "p50" if key == "cycle_wall_ms" else "mean"
        old, new = fresh[key][statistic], reuse[key][statistic]
        result[key] = {"statistic": statistic, "fresh": old, "reuse": new, "change_percent": 100 * (new - old) / old if old > 0 else None}
    return result


def command_pair(fresh, reuse):
    result = compare_pair(fresh, reuse)
    a, b = fresh["command_workload_lists"], reuse["command_workload_lists"]
    base.require(sum(a.values()) == sum(b.values()) and a["total_command_reused"] == 0 and sum(a.values()) > 0,
                 "Command list workload differs between modes")
    result["command_workload"] = {"fresh": a, "reuse": b, "reuse_percent": 100 * b["total_command_reused"] / sum(b.values()),
                                  "retained": reuse["retained_command_lists"]}
    result["cycle_scope"] = cycle_scope(fresh, reuse)
    return result


def command_decision(groups, pairs):
    reports = {}
    for app in base.APPS:
        tags = {f"{app}-warp", f"{app}-hardware"}
        if not tags.issubset(groups): continue
        if pairs < COMMAND_POLICY["min_pairs"]:
            reports[app] = {"status": "diagnostic_only", "checks": {}}
            continue
        hw, warp = groups[f"{app}-hardware"], groups[f"{app}-warp"]
        labels = hw["paired_aggregate"].keys()
        needed = math.ceil(pairs * .75)
        def eligible(group, label, metric, threshold):
            stat = group["paired_aggregate"][label][metric]["p50"]
            return stat["median_change_percent"] <= -threshold and stat["improved_pairs"] >= needed
        def change(group, label, metric, q): return group["paired_aggregate"][label][metric][q]["median_change_percent"]
        def cycle_ok(group, key):
            values = [p["cycle_scope"][key]["change_percent"] for p in group["pairs"]]
            threshold = "max_cycle_p50_regression_percent" if key == "cycle_wall_ms" else "max_process_cpu_mean_regression_percent"
            return all(v is not None for v in values) and statistics.median(values) <= COMMAND_POLICY[threshold]
        checks = {
            "gtx_record_all_workloads": all(eligible(hw, label, "record_ms", COMMAND_POLICY["gtx_record_min_improvement_percent"]) for label in labels),
            "gtx_cpu_improves": sum(eligible(hw, label, "cpu_frame_ms", COMMAND_POLICY["gtx_cpu_min_improvement_percent"]) for label in labels) >= math.ceil(len(labels) * 2 / 3),
            "gtx_cpu_no_regression": all(change(hw, label, "cpu_frame_ms", "p50") <= COMMAND_POLICY["max_cpu_p50_regression_percent"] for label in labels),
            "warp_cpu_no_regression": all(change(warp, label, "cpu_frame_ms", "p50") <= COMMAND_POLICY["max_cpu_p50_regression_percent"] and
                change(warp, label, "cpu_frame_ms", "p95") <= COMMAND_POLICY["max_warp_cpu_p95_regression_percent"] for label in labels),
            "actual_reuse": all(p["command_workload"]["reuse_percent"] >= COMMAND_POLICY["min_workload_reuse_percent"] for g in (hw, warp) for p in g["pairs"]),
            "bounded_memory_cost": all(p["memory_peak_delta"]["native_resources"] == 1 and
                0 < p["memory_peak_delta"]["native_resource_bytes"] <= COMMAND_POLICY["max_native_added_bytes"] and
                p["memory_peak_delta"]["private_bytes"] <= COMMAND_POLICY["max_private_peak_added_bytes"] and
                p["command_workload"]["retained"] == 1 for g in (hw, warp) for p in g["pairs"]),
            "whole_cycle_cost": all(cycle_ok(g, key) for g in (hw, warp) for key in ("cycle_wall_ms", "process_cpu_ms_per_cycle")),
        }
        reports[app] = {"status": "adopt_opt_in" if all(checks.values()) else "not_adopted", "checks": checks}
    overall = "adopt_opt_in" if any(r["status"] == "adopt_opt_in" for r in reports.values()) else ("not_adopted" if any(r["status"] == "not_adopted" for r in reports.values()) else "diagnostic_only")
    return {"status": overall, "apps": reports}


def preparation_pair(fresh, reuse, candidate):
    result = compare_pair(fresh, reuse, (*METRICS, "prepare_ms", "layout_ms"))
    a, b = fresh["preparation"], reuse["preparation"]
    base.require(a["layout_frames"] == b["layout_frames"], "Layout workload differs")
    for key, value in a["workload_counters"].items():
        new = b["workload_counters"][key]
        base.require(new <= value if candidate == "batch" and key in ("draw_calls", "scissor_calls") else new == value,
                     "Preparation compared different workload counters")
    denominator = b["layout_frames"] if candidate == "layout" else reuse["frame_count"]
    hits = b["layout_cache_hit"] if candidate == "layout" else b["prepared_geometry_reused"]
    result["preparation"] = {"fresh": a, "reuse": b, "reuse_percent": 100 * hits / denominator if denominator else 0}
    result["cycle_scope"] = cycle_scope(fresh, reuse)
    return result


def preparation_decision(groups, pairs, candidate):
    reports = {}
    policy = LAYOUT_POLICY if candidate == "layout" else GEOMETRY_POLICY
    for app in base.APPS:
        if not {f"{app}-warp", f"{app}-hardware"}.issubset(groups): continue
        if candidate == "batch" or pairs < policy["min_pairs"]:
            reports[app] = {"status": "diagnostic_only", "checks": {}}
            continue
        hw, warp = groups[f"{app}-hardware"], groups[f"{app}-warp"]
        labels = list(hw["paired_aggregate"])
        stage = "layout_ms" if candidate == "layout" else "prepare_ms"
        stage_labels = [l for l in labels if l != "steady"] if candidate == "layout" else labels
        needed = math.ceil(pairs * .75)
        def change(g, l, metric, q): return g["paired_aggregate"][l][metric][q]["median_change_percent"]
        def eligible(g, l, metric, threshold): return change(g,l,metric,"p50") <= -threshold and g["paired_aggregate"][l][metric]["p50"]["improved_pairs"] >= needed
        def cycle_ok(g, key):
            values = [p["cycle_scope"][key]["change_percent"] for p in g["pairs"]]
            return all(v is not None for v in values) and statistics.median(values) <= policy["max_cycle_regression_percent"]
        def bounded(p):
            working = p["preparation"]["reuse"]["working_set"]
            return p["memory_peak_delta"]["native_resources"] == p["memory_peak_delta"]["native_resource_bytes"] == 0 and \
                p["memory_peak_delta"]["private_bytes"] <= policy["max_private_peak_added_bytes"] and \
                (0 < working["retained_layout_entries"] <= 2 if candidate == "layout" else
                 0 < working["retained_geometry_entries"] <= 2 and 0 < working["retained_geometry_bytes"] <= 4 * 1024 * 1024)
        checks = {
            "gtx_stage_improvement": all(eligible(hw,l,stage,policy["min_stage_improvement_percent"]) for l in stage_labels),
            "cpu_no_regression": all(change(g,l,"cpu_frame_ms","p50") <= policy["max_cpu_p50_regression_percent"] and
                change(g,l,"cpu_frame_ms","p95") <= policy["max_cpu_p95_regression_percent"] for g in (hw,warp) for l in labels),
            "actual_reuse": all(p["preparation"]["reuse_percent"] >= policy["min_reuse_percent"] for g in (hw,warp) for p in g["pairs"]),
            "bounded_memory_cost": all(bounded(p) for g in (hw,warp) for p in g["pairs"]),
            "whole_cycle_cost": all(cycle_ok(g,key) for g in (hw,warp) for key in ("cycle_wall_ms","process_cpu_ms_per_cycle")),
        }
        if candidate == "layout":
            checks["gtx_layout_absolute_saving"] = all(statistics.median(p["workloads"][l][stage]["p50"]["fresh"] - p["workloads"][l][stage]["p50"]["reuse"] for p in hw["pairs"]) >= policy["min_stage_improvement_ms"] for l in stage_labels)
        else:
            checks["gtx_cpu_improves"] = sum(eligible(hw,l,"cpu_frame_ms",policy["min_cpu_improvement_percent"]) for l in labels) >= math.ceil(len(labels)*2/3)
        reports[app] = {"status": "adopt_opt_in" if all(checks.values()) else "not_adopted", "checks": checks}
    overall = "adopt_opt_in" if any(r["status"] == "adopt_opt_in" for r in reports.values()) else ("not_adopted" if any(r["status"] == "not_adopted" for r in reports.values()) else "diagnostic_only")
    return {"status": overall, "apps": reports}


def run(args):
    base.require(args.candidate != "layout" or args.app == "settings", "Layout candidate applies only to Settings")
    root = args.output.resolve(); root.mkdir(parents=True, exist_ok=False)
    executables = {"settings": args.build_dir / args.config / "gui_sdk_settings.exe"}
    executables.update({app: args.build_dir / "examples" / f"{app}-editor" / args.config / f"gui_{app}_editor_win32.exe" for app in base.APPS[1:]})
    upload = args.candidate == "upload"
    commands = args.candidate == "command"
    preparation = args.candidate in ("batch", "geometry", "layout")
    policy, candidate_key, decide, compare = {
        "composition": (POLICY, "composition_reuse", decision, compare_pair),
        "upload": (UPLOAD_POLICY, "upload_reuse", upload_decision, upload_pair),
        "command": (COMMAND_POLICY, "command_reuse", command_decision, command_pair),
        "batch": (BATCH_POLICY, "batch_glyphs", lambda g,p: preparation_decision(g,p,"batch"), lambda a,b: preparation_pair(a,b,"batch")),
        "geometry": (GEOMETRY_POLICY, "geometry_reuse", lambda g,p: preparation_decision(g,p,"geometry"), lambda a,b: preparation_pair(a,b,"geometry")),
        "layout": (LAYOUT_POLICY, "layout_reuse", lambda g,p: preparation_decision(g,p,"layout"), lambda a,b: preparation_pair(a,b,"layout")),
    }[args.candidate]
    def candidate_flags(mode):
        return tuple(mode == "reuse" and args.candidate == name for name in ("composition", "upload", "command", "batch", "geometry", "layout"))
    base.write(root / "policy.json", policy)
    groups = {}
    for adapter in ("warp", "hardware"):
        if args.adapter not in ("all", adapter): continue
        for app in base.APPS:
            if args.app not in ("all", app): continue
            executable = executables[app].resolve(strict=True)
            folder = root / f"{app}-{adapter}"; folder.mkdir()
            proofs = {}
            for mode in MODES:
                path = folder / f"correctness-{mode}"
                print(f"Correctness {app}/{adapter}/{mode}", flush=True)
                proof = base.gate(base.collect(path, executable, base.command_for(app, executable, path, adapter, None, *candidate_flags(mode))), app, adapter)
                base.write(path / "summary.json", proof); proofs[mode] = proof
            all_pairs = []; identity = None
            for index in range(1, args.rounds + 1):
                pair = folder / f"pair-{index:02d}"; pair.mkdir()
                order = MODES if index % 2 else tuple(reversed(MODES))
                summaries = {}
                for mode in order:
                    path = pair / mode
                    print(f"{app}/{adapter} pair {index} {mode}", flush=True)
                    flags = candidate_flags(mode)
                    header, frames, checkpoints = base.validate(base.collect(path, executable,
                        base.command_for(app, executable, path, adapter, args.cycles, *flags)), app, adapter, args.cycles, *flags)
                    base.require("composition_reuse" in header and all("composition_targets_created" in row for row in frames), "Candidate counters missing")
                    base.require(app == "settings" or header.get("gui_handles_sampled") is True, "Current editor comparison must report GDI/USER handles")
                    if upload:
                        base.require("upload_reuse" in header and all("upload_buffers_created" in row for row in frames), "Upload candidate counters missing")
                    if commands:
                        base.require("command_reuse" in header and all("command_lists_created" in row for row in frames), "Command list candidate counters missing")
                    if preparation:
                        base.require(candidate_key in header and all("clipped_glyph_quads" in row for row in frames), "Preparation candidate counters missing")
                    stable = {k: v for k, v in header.items() if k != candidate_key}
                    base.require(identity is None or identity == stable, "Reference image, extent or executable environment changed between A/B rounds")
                    base.require(header["adapter"] == proofs[mode]["adapter"], "Correctness adapter differs from timing")
                    identity = stable
                    report = base.summarize(frames, checkpoints)
                    base.write(path / "summary.json", report); summaries[mode] = report
                compared = compare(summaries["fresh"], summaries["reuse"])
                compared["order"] = list(order)
                base.write(pair / "comparison.json", compared); all_pairs.append(compared)
            groups[folder.name] = {"header": identity, "pairs": all_pairs, "paired_aggregate": aggregate(all_pairs)}
    hashes = {p.relative_to(root).as_posix(): runner.sha256(p) for p in sorted(root.rglob("*")) if p.is_file()}
    base.write(root / "summary.json", {"source_base_commit": runner.git(base.ROOT, "rev-parse", "HEAD"), "environment": base.environment(),
        "rounds": args.rounds, "cycles": args.cycles, "policy": policy, "groups": groups, "decision": decide(groups, args.rounds), "artifact_sha256": hashes, "candidate": args.candidate})
    print(decide(groups, args.rounds), flush=True)
    return 0


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-dir", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--config", default="Release")
    parser.add_argument("--adapter", choices=("all", "warp", "hardware"), default="all")
    parser.add_argument("--app", choices=("all", *base.APPS), default="settings")
    parser.add_argument("--candidate", choices=("composition", "upload", "command", "batch", "geometry", "layout"), default="composition")
    parser.add_argument("--rounds", type=base.positive, default=4)
    parser.add_argument("--cycles", type=base.positive, default=40)
    try:
        return run(parser.parse_args())
    except (ValueError, OSError, KeyError, TypeError, subprocess.TimeoutExpired) as error:
        print(error, file=sys.stderr); return 1


if __name__ == "__main__":
    raise SystemExit(main())

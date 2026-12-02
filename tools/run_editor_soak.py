"""Run Media/Game Editor integration workloads serially and validate their raw checkpoints."""

import argparse
import json
import platform
from pathlib import Path
import subprocess
import sys
import time

import run_experiment as runner


ROOT = Path(__file__).resolve().parents[1]
MIB = 1024 * 1024


def require(condition, message):
    if not condition:
        raise ValueError(message)


def write(path, value):
    path.write_text(json.dumps(value, indent=2) + "\n", encoding="utf-8", newline="\n")


def median(values):
    return sorted(values)[len(values) // 2]


def validate(raw, editor, adapter, active, idle, warmup, fixed_surface=False, dual_gate_release_churn=False):
    rows = [json.loads(line) for line in raw.splitlines() if line.startswith("{")]
    require(len(rows) >= 4, "Missing workload checkpoints")
    summary = rows[-1]
    samples = rows[:-1]
    if dual_gate_release_churn:
        require(summary["editor_soak"] == "passed" and summary["editor"] == editor and (not summary["validation"]),
                "Dual-gate release-churn workload did not pass with validation=false")
    else:
        require(summary["editor_soak"] == "passed" and summary["editor"] == editor and summary["validation"],
                "Workload did not pass with validation")
    require(summary.get("surface_churn", True) is not fixed_surface, "Workload surface scope differs from the requested profile")
    require(summary["adapter"] and ((summary["adapter"] == "Microsoft Basic Render Driver") == (adapter == "warp")), "Unexpected adapter class")
    require(summary["active_seconds"] >= active and summary["idle_seconds"] >= idle and summary["warmup_cycles"] == warmup, "Workload duration is incomplete")
    require(summary["cycles"] > 0 and summary["compared_pixels"] > 0 and summary["native_resources_stable"] and summary["handles_stable"] and summary["close"], "Workload did not verify lifetimes and pixels")
    require(samples[0]["phase"] == "baseline" and samples[-2]["phase"] == "active_end" and samples[-1]["phase"] == "idle_end", "Incorrect checkpoint phases")
    baseline, active_end, idle_end = samples[0], samples[-2], samples[-1]
    require(all(row["editor_soak"] == "sample" and row["editor"] == editor for row in samples), "Unexpected sample type")
    for left, right in zip(samples, samples[1:]):
        require(right["seconds"] >= left["seconds"] and right["cycles"] >= left["cycles"] and right["presents"] >= left["presents"], "Nonmonotonic sample sequence")
    for row in samples:
        if dual_gate_release_churn:
            require(all(row[key] == baseline[key] for key in ("native_resources", "native_resource_bytes", "gdi", "device_generation")),
                    "Settled native resource or GDI handle drift")
            require(baseline["user"] <= row["user"] <= baseline["user"] + 1,
                    f"USER handle drift exceeded +1 bound: baseline={baseline['user']} observed={row['user']}")
        else:
            require(all(row[key] == baseline[key] for key in ("native_resources", "native_resource_bytes", "gdi", "user", "device_generation")),
                    "Settled native resource drift")
        require(row["logical_pending"] == row["native_pending"] == 0, "Pending GPU work at checkpoint")
    require(active_end["cycles"] == idle_end["cycles"] == summary["cycles"], "Inconsistent cycle count")
    require(active_end["presents"] - baseline["presents"] == summary["active_presents"] > 0, "Active presentation count differs")
    require(idle_end["presents"] == active_end["presents"] and summary["idle_presents"] == 0, "Idle presentations occurred")
    private = [row["private_bytes"] for row in samples[:-1]]
    quarter = max(1, len(private) // 4)
    peak = max(private) - private[0]
    tail = median(private[-quarter:]) - median(private[:quarter])
    final = idle_end["private_bytes"] - private[0]
    require(peak == summary["private_peak_growth_bytes"] <= 64 * MIB, "Private memory peak differs or exceeds budget")
    require(tail == summary["private_tail_growth_bytes"] <= 16 * MIB, "Private memory tail differs or exceeds budget")
    require(final == summary["private_final_growth_bytes"] <= 32 * MIB, "Final private memory differs or exceeds budget")
    cpu = (idle_end["cpu_ticks_100ns"] - active_end["cpu_ticks_100ns"]) / (100_000 * summary["idle_seconds"])
    require(0 <= cpu <= 5.0 and abs(cpu - summary["idle_cpu_percent_one_core"]) <= .005, "Idle CPU calculation differs or exceeds budget")
    return summary


def collect(executable, folder, editor, adapter, active, idle, warmup, fixed_surface=False, dual_gate_release_churn=False):
    folder.mkdir()
    command = [str(executable), "--soak-video" if editor == "media" else "--soak-3d", str(folder / "fixture"),
               "--active-seconds", str(active), "--idle-seconds", str(idle), "--warmup", str(warmup)]
    if not dual_gate_release_churn:
        command.append("--validation")
    else:
        command.append("--allow-driver-user-plus-one")
    if adapter == "warp":
        command.append("--warp")
    if fixed_surface:
        command.append("--fixed-surface-diagnostic")
    identity = runner.sha256(executable)
    write(folder / "launch.json", {"command": command, "executable_sha256": identity, "active_seconds": active, "idle_seconds": idle, "warmup_cycles": warmup, "dual_gate_release_churn": dual_gate_release_churn})
    print(f"Start {editor}/{adapter}: {active}s active, {idle}s idle", flush=True)
    start = time.monotonic()
    with (folder / "run.jsonl").open("wb") as log:
        try:
            result = subprocess.run(command, cwd=ROOT, stdout=log, stderr=subprocess.STDOUT, timeout=active + idle + warmup * 5 + 90)
        except subprocess.TimeoutExpired:
            write(folder / "process.json", {"status": "timeout", "wall_seconds": time.monotonic() - start})
            raise
    write(folder / "process.json", {"exit_code": result.returncode, "wall_seconds": time.monotonic() - start})
    require(result.returncode == 0, f"Workload failed: {folder / 'run.jsonl'}")
    require(runner.sha256(executable) == identity, "Executable changed during workload")
    summary = validate((folder / "run.jsonl").read_text(encoding="utf-8", errors="replace"), editor, adapter, active, idle, warmup, fixed_surface, dual_gate_release_churn)
    write(folder / "summary.json", summary)
    print(json.dumps(summary), flush=True)
    return summary


def run(args):
    if args.fixed_surface_diagnostic and args.dual_gate_release_churn:
        raise ValueError("--fixed-surface-diagnostic and --dual-gate-release-churn are mutually exclusive")
    output = args.output.resolve()
    executables = {editor: (args.build_dir / "examples" / f"{editor}-editor" / args.config / f"gui_{editor}_editor_win32.exe").resolve(strict=True)
                   for editor in ("media", "game")}
    output.mkdir(parents=True, exist_ok=False)
    selections = {"warp": args.warp_active_seconds, "hardware": args.hardware_active_seconds}
    summaries = {}
    for adapter, seconds in selections.items():
        if args.adapter not in ("all", adapter):
            continue
        for editor, executable in executables.items():
            tag = f"{editor}-{adapter}"
            summaries[tag] = collect(executable, output / tag, editor, adapter, seconds, args.idle_seconds, args.warmup, args.fixed_surface_diagnostic, args.dual_gate_release_churn)
        require(summaries[f"media-{adapter}"]["adapter"] == summaries[f"game-{adapter}"]["adapter"], "Adapter changed between editors")
    sdk_ids = {record["sdk_fingerprint"] for record in summaries.values()}
    require(len(sdk_ids) == 1, "SDK fingerprint differs between editors")
    hashes = {path.relative_to(output).as_posix(): runner.sha256(path) for path in sorted(output.rglob("*")) if path.is_file()}
    status = "diagnostic_passed" if args.fixed_surface_diagnostic else ("dual_gate_churn_passed" if args.dual_gate_release_churn else "passed")
    write(output / "summary.json", {"status": status,
        "surface_churn": not args.fixed_surface_diagnostic,
        "dual_gate_release_churn": args.dual_gate_release_churn,
        "source_base_commit": runner.git(ROOT, "rev-parse", "HEAD"),
        "os": platform.platform(), "runs_serial": summaries, "artifact_sha256": hashes})
    return 0


def positive(value):
    number = int(value)
    if not 1 <= number <= 3600:
        raise argparse.ArgumentTypeError("must be 1..3600")
    return number


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-dir", type=Path, required=True)
    parser.add_argument("--config", default="Release")
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--adapter", choices=("all", "warp", "hardware"), default="all")
    parser.add_argument("--warp-active-seconds", type=positive, default=60)
    parser.add_argument("--hardware-active-seconds", type=positive, default=300)
    parser.add_argument("--idle-seconds", type=positive, default=20)
    parser.add_argument("--warmup", type=positive, default=24)
    parser.add_argument("--fixed-surface-diagnostic", action="store_true", help="Exclude resize/detach/re-dock only; not P9-06 acceptance")
    parser.add_argument("--dual-gate-release-churn", action="store_true", help="P11-09 approved dual-gate: physical GPU full-churn with validation=off paired with Full GBV fixed-surface evidence")
    try:
        return run(parser.parse_args())
    except (OSError, ValueError, KeyError, TypeError, subprocess.TimeoutExpired) as error:
        print(str(error), file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())

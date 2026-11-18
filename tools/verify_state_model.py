"""Verify the state model matrix against a reference and archive the timing comparison."""

import argparse
from collections import defaultdict
import csv
import json
from pathlib import Path
import statistics
import subprocess

import run_experiment as runner


ROOT = Path(__file__).resolve().parents[1]
MODES = ("explicit", "observable", "computed", "signal")
SIZES = (32, 256, 1024)
REPETITIONS = 3
WARMUPS = 2
MEASURED = 5
COMMANDS = (
    ("mount", None), ("inactive", [(1, 23)]), ("local", [(4, 9)]), ("active", [(0, 14)]),
    ("gate", [(2, 1), (1, 19), (1, 21), (0, 31), (4, -2), (4, 7)]), ("old_branch", [(0, 45)]),
    ("equal_result", [(1, 23), (4, 6)]), ("noop", [(4, 8), (4, 6)]), ("reject", [(1, 44), (-1, 0)]),
    ("unmount", None), ("detached", [(4, -4)]), ("remount", None), ("swap_branch", [(2, 0)]),
    ("bulk_release", None), ("unowned_update", [(0, 7)]),
)


def require(passed, reason):
    if not passed:
        raise ValueError(reason)


def digest(values):
    state = 14695981039346656037
    for value in values:
        state = ((state ^ (value & 0xFFFFFFFF)) * 1099511628211) & 0xFFFFFFFFFFFFFFFF
    return f"{state:016x}"


def work_count(mode, rows, changed, before, after):
    if not changed:
        return 0, 0, 0
    if mode == "explicit":
        return len(rows), 2 * len(rows), 2 * len(rows)
    if mode == "signal":
        routed = len(rows) if changed & {2, after[2]} else len(changed & {3 + row for row in rows})
        return routed, routed, 2 * routed
    notifications = [len(changed & ({0, 1, 2, 3 + row} if mode == "observable" else {2, before[2], 3 + row}))
                     for row in rows]
    touched = sum(count > 0 for count in notifications)
    multiplier = 2 if mode == "observable" else 1
    return multiplier * sum(notifications), multiplier * touched, 2 * touched


def oracle(mode, size):
    """Rescan a plain model after each edit and derive expected policy counts algebraically."""
    values = [2, 11, 0, *(r % 7 for r in range(size))]
    visible = set()
    previous = {}
    links = {"explicit": (1, 0), "observable": (8, 0), "computed": (3, 2), "signal": (0, 2)}[mode]
    for name, edits in COMMANDS:
        status, counts = "changed", (0, 0, 0)
        before = values.copy()
        if edits is not None:
            if any(not (0 <= field < len(values)) or not (-1024 <= value <= 1024) or
                   (field == 2 and value not in (0, 1)) for field, value in edits):
                status = "invalid"
            else:
                for field, value in edits:
                    values[field] = value
                changed = {i for i, (left, right) in enumerate(zip(before, values, strict=True)) if left != right}
                status = "changed" if changed else "unchanged"
                counts = work_count(mode, visible, changed, before, values)
        elif name in ("mount", "remount"):
            added = set(range(size)) if name == "mount" else {1}
            visible.update(added)
            counts = (0, len(added) * (2 if mode in ("explicit", "observable") else 1), 2 * len(added))
        elif name == "unmount":
            visible.remove(1)
        elif name == "bulk_release":
            visible.clear()

        current, delivered = {}, []
        for row in sorted(visible):
            value = values[values[2]] + 2 * values[3 + row]
            for slot, rendered in enumerate((value, 3 * value + 1)):
                if previous.get((row, slot)) != rendered:
                    delivered.append([row, slot, rendered])
                current[row, slot] = rendered
        previous = current
        yield dict(event=name, status=status, values=digest(values), notice_count=len(delivered),
                   notice_hash=digest(value for item in delivered for value in item),
                   connections=[len(visible) * each for each in links], notices=delivered,
                   counts=[*counts, len(delivered)])


def async_oracle():
    def item(status, *notices):
        return dict(status=status, notices=list(notices))

    return dict(deliveries=[
        item("stale"), item("changed"), item("changed", [0, 0, 10], [0, 1, 31], [1, 0, 12], [1, 1, 37]),
        item("invalid"), item("changed", [1, 0, 28], [1, 1, 85]), item("invalid"),
        item("changed", [0, 0, 27], [0, 1, 82], [1, 0, 45], [1, 1, 136]),
    ], final_values=[12, 27, 1, 0, 9, 2, 3], queued=64, drained=64, changed=1, dropped_on_close=1,
        owner_guard=True, overflow_rejected=True, after_close_rejected=True, after_destroy_rejected=True, fifo_isolated=True,
        foreign_rejected=True, close_releases_links=True, posts_during_drain_deferred=True)


def validate(record, mode, size, kind):
    require((record.get("schema_version"), record.get("mode"), record.get("size"), record.get("kind")) ==
            (1, mode, size, kind), "Unexpected state model record header")
    counted = kind == "counts"
    require(record["warmup_cycles"] == (0 if counted else WARMUPS), "State model warmup count changed")
    require(len(record["cycles"]) == (1 if counted else MEASURED), "Missing state model cycles")
    reference = list(oracle(mode, size))
    for cycle in record["cycles"]:
        for actual, expect in zip(cycle, reference, strict=True):
            where = f"{kind}/{mode}/{size}/{expect['event']}"
            for key in ("event", "status", "values", "notice_count", "notice_hash", "connections"):
                require(actual[key] == expect[key], f"{where} {key}: {actual[key]} != {expect[key]}")
            require(actual["notices"] == (expect["notices"] if counted and size == 32 else None), f"{where} notice order differs")
            require(actual["counts"] == (expect["counts"] if counted else None),
                    f"{where} counts: {actual['counts']} != {expect['counts']}")
            require(actual["elapsed_ns"] is None if counted else type(actual["elapsed_ns"]) is int and actual["elapsed_ns"] >= 0,
                    f"{where} unexpected duration")
    require(record["async"] == (async_oracle() if counted else None), f"{kind}/{mode}/{size} failed worker FIFO or lifetime")


def rotated(values, step):
    split = step % len(values)
    return values[split:] + values[:split]


def archive_matrix(counts, timing, output):
    output.mkdir(parents=True, exist_ok=False)
    source = runner.source_manifest(ROOT)
    commit = runner.git(ROOT, "rev-parse", "HEAD")
    paths = {"counts": counts, "timing": timing}
    binaries = {kind: runner.sha256(path) for kind, path in paths.items()}
    receipts = {}
    summaries = {}
    samples = defaultdict(dict)
    order = []

    def collect(kind, mode, size, repetition):
        name = f"{kind}-{size}-{mode}-{repetition:02d}"
        file = output / (name + ".json")
        result = runner.main(["--id", "p2-07-" + name, "--framework", "graphics-ui", "--configuration", "Release",
                              "--workload", "state-model-study", "--output", str(file), "--timeout", "30", "--",
                              str(paths[kind]), mode, str(size)])
        require(result == 0, f"{name} failed")
        receipt = json.loads(file.read_text(encoding="utf-8"))
        require(receipt["source_sha256"] == source and receipt["source_commit"] == commit and not receipt["stderr"] and
                receipt["executable"]["sha256"] == binaries[kind] and not receipt["source_changed_during_run"] and
                not receipt["executable_changed_during_run"], f"{name} source or process differs")
        record = json.loads(receipt["stdout"])
        validate(record, mode, size, kind)
        receipts[file.name] = runner.sha256(file)
        order.append(name)
        if kind == "counts":
            summaries[f"{size}/{mode}"] = {r["event"]: {"counts": r["counts"], "connections": r["connections"]}
                                            for r in record["cycles"][0]}
        else:
            for event in zip(*record["cycles"], strict=True):
                samples[size, mode, event[0]["event"]][repetition] = [row["elapsed_ns"] for row in event]

    for size in SIZES:
        for mode in MODES:
            collect("counts", mode, size, 1)
    for repetition in range(1, REPETITIONS + 1):
        for offset, size in enumerate(rotated(SIZES, repetition - 1)):
            for mode in rotated(MODES, repetition - 1 + offset):
                collect("timing", mode, size, repetition)

    stats_file = output / "event_stats.csv"
    with stats_file.open("x", encoding="utf-8", newline="") as stream:
        writer = csv.writer(stream, lineterminator="\n")
        writer.writerow(["size", "mode", "event", "samples", "process1_median_ns", "process2_median_ns",
                         "process3_median_ns", "median_ns", "min_process_median_ns", "max_process_median_ns"])
        for (size, mode, event), grouped in sorted(samples.items()):
            per_process = [statistics.median(grouped[i]) for i in range(1, REPETITIONS + 1)]
            writer.writerow([size, mode, event, sum(map(len, grouped.values())), *per_process,
                             statistics.median(per_process), min(per_process), max(per_process)])
    require(source == runner.source_manifest(ROOT), "State model sources changed during archive")
    report = dict(status="passed", source_commit=commit, binary_sha256=binaries, receipts_sha256=receipts,
                  run_order=order, counts=summaries, stats_rows=len(samples), counts_processes=len(summaries),
                  timing_processes=len(receipts) - len(summaries), warmup_cycles=WARMUPS, measured_cycles=MEASURED,
                  timing_samples=sum(len(s) for runs in samples.values() for s in runs.values()),
                  stats_sha256=runner.sha256(stats_file))
    with (output / "summary.json").open("x", encoding="utf-8", newline="\n") as stream:
        json.dump(report, stream, indent=2)
        stream.write("\n")
    print(f"Verified {report['counts_processes']} count processes and {report['timing_samples']} timed events")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--counts", type=Path, required=True)
    parser.add_argument("--timing", type=Path, required=True)
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    counts, timing = (path.resolve(strict=True) for path in (args.counts, args.timing))
    if args.output:
        archive_matrix(counts, timing, args.output.resolve())
        return
    for kind, path, sizes in (("counts", counts, SIZES), ("timing", timing, (32,))):
        for size in sizes:
            for mode in MODES:
                result = subprocess.run([str(path), mode, str(size)], capture_output=True, timeout=15)
                require(result.returncode == 0 and not result.stderr, result.stderr.decode("utf-8", "replace"))
                validate(json.loads(result.stdout), mode, size, kind)
    print("Verified four state models, exact output order, dependency counts and worker FIFO")


if __name__ == "__main__":
    main()

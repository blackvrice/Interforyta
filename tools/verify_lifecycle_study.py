"""Compare lifecycle output with an independent value model and archive native measurements."""

import argparse
from collections import defaultdict
import csv
from dataclasses import dataclass, replace
import json
from pathlib import Path
import statistics
import subprocess

import run_experiment as runner


ROOT = Path(__file__).resolve().parents[1]
MODES = ("retained", "immediate")
SIZES = (32, 128, 512)
PHASES = ("prepare", "commit", "frame")
WARMUP, CYCLES, REPETITIONS = 2, 5, 3


def require(passed, reason):
    if not passed:
        raise ValueError(reason)


@dataclass(frozen=True)
class Spec:
    kind: int
    key: int
    initial: int = 0
    props: int = 0
    children: tuple = ()
    visible: bool = True
    present: bool = True


def card(key, initial):
    return Spec(2, key, initial, key % 13, (Spec(3, 0, 2, 7),))


def mutate(root, address, transform):
    if not address:
        return transform(root)
    index, *tail = address
    return replace(root, children=tuple(mutate(child, tail, transform) if i == index else child
                                        for i, child in enumerate(root.children)))


def commands(size):
    groups = tuple(Spec(1, 10 + g, -g, g, tuple(card(100 + g * (size // 4) + j, (g * 17 + j) % 53)
                                               for j in range(size // 4))) for g in range(4))
    root = Spec(0, 0, children=groups)
    yield "initial", "committed", root
    yield "idle", "committed", root
    root = mutate(root, (0, 1), lambda item: replace(item, props=item.props + 55))
    yield "props", "committed", root
    root = mutate(root, (0,), lambda item: replace(item, visible=False))
    yield "hide", "committed", root
    root = mutate(root, (0,), lambda item: replace(item, visible=True))
    yield "show", "committed", root
    root = mutate(root, (1,), lambda item: replace(item, children=(*item.children, card(1000, -2))))
    yield "insert", "committed", root
    root = mutate(root, (1,), lambda item: replace(item, children=item.children[::-1]))
    yield "reorder", "committed", root
    root = mutate(root, (1,), lambda item: replace(item, children=tuple(c for c in item.children if c.key != 1000)))
    yield "remove", "committed", root
    root = mutate(root, (1,), lambda item: replace(item, children=(*item.children, card(1000, 9))))
    yield "reinsert", "committed", root
    moved = root.children[2].children[0]
    root = mutate(root, (2,), lambda item: replace(item, children=item.children[1:]))
    root = mutate(root, (3,), lambda item: replace(item, children=(*item.children, moved)))
    yield "reparent", "committed", root
    root = mutate(root, (0, 0), lambda item: replace(item, kind=4))
    yield "retype", "committed", root
    root = mutate(root, (2,), lambda item: replace(item, present=False))
    yield "presence_off", "committed", root
    root = mutate(root, (2,), lambda item: replace(item, present=True))
    yield "presence_on", "committed", root
    yield "invalid", "invalid", None
    root = mutate(root, (0,), lambda item: replace(item, children=(*item.children, card(2000, 5))))
    yield "rollback", "rollback", root
    yield "retry", "committed", root
    yield "clear", "committed", None


def flatten(root, path=(), visible=True):
    if root is None or not root.present:
        return
    path += ((root.kind, root.key),)
    visible = visible and root.visible
    yield path, root, visible
    for child in root.children:
        yield from flatten(child, path, visible)


def work(mode, previous, staged):
    if mode == "immediate":
        return [len(staged), len(staged), 0]
    reused_paths = set()
    new_nodes = 0
    for path, declaration, _ in staged:
        if any(path[:depth] in reused_paths for depth in range(1, len(path))):
            continue
        if previous.get(path) is declaration:
            reused_paths.add(path)
        else:
            new_nodes += 1
    return [new_nodes + len(reused_paths), new_nodes, len(reused_paths)]


def frame_hash(revision, cells):
    seq = [revision, len(cells), len(cells)]
    for path, initial, props, value, source, generation, notices, visible in cells:
        seq += [len(path), *(i for key in path for i in key), *(i & 0xFFFFFFFF for i in (initial, props, value, source)),
                generation, notices, int(visible)]
    value = 14695981039346656037
    for item in seq:
        value = ((value ^ item) * 1099511628211) & 0xFFFFFFFFFFFFFFFF
    return f"{value:016x}"


def oracle(mode, size):
    states = {}
    previous = {}
    current = []
    generation = revision = source = 0
    for name, status, next_tree in commands(size):
        if name == "idle":
            source = 9
            increments = {((0, 0), (1, 10 + g), (2, 100 + g * (size // 4))): 71 + g for g in range(3)}
            states = {path: (value + increments.get(path, 0), generation_id, source, 1)
                      for path, (value, generation_id, _, _) in states.items()}
        staged = list(flatten(next_tree))
        shape = work(mode, previous, staged)
        mounted = released = 0
        if status == "committed":
            paths = {path for path, _, _ in staged}
            released = len(states.keys() - paths)
            states = {path: states[path] for path in states.keys() & paths}
            for path, decl, _ in staged:
                if path not in states:
                    generation += 1
                    mounted += 1
                    states[path] = (decl.initial, generation, source, 0)
            current = staged
            previous = {path: decl for path, decl, _ in current}
            revision += 1
        frame = []
        for path, decl, visible in current:
            value, generation_id, last_source, notices = states[path]
            frame.append([[list(key) for key in path], decl.initial, decl.props, value, last_source, generation_id, notices, visible])
        yield dict(event=name, status=status, revision=revision, subscriptions=len(frame), live=len(frame),
                   visible=sum(cell[-1] for cell in frame), mounted=mounted, released=released,
                   frame_hash=frame_hash(revision, frame), shape_work=shape, cells=frame)


def validate(record, mode, size, kind):
    counted = kind == "counts"
    require((record["schema_version"], record["mode"], record["size"], record["kind"], record["warmup_cycles"]) ==
            (1, mode, size, kind, 0 if counted else WARMUP), "Unexpected lifecycle record header")
    expect = list(oracle(mode, size))
    require(len(record["cycles"]) == (1 if counted else CYCLES), "Cycle count differs")
    for cycle in record["cycles"]:
        for item, row in zip(cycle, expect, strict=True):
            at = f"{mode}/{size}/{kind}/{row['event']}"
            for field in ("event", "status", "revision", "subscriptions", "live", "visible", "mounted", "released", "frame_hash"):
                require(item[field] == row[field], f"{at}: {field} differs: {item[field]} != {row[field]}")
            require(item["shape_work"] == (row["shape_work"] if counted else None), f"{at} structural work differs")
            require(item["cells"] == (row["cells"] if counted and size == 32 else None), f"{at} full snapshot differs")
            if counted:
                require(item["ns"] is None, f"{at} timing reported by counts binary")
            else:
                require(len(item["ns"]) == len(PHASES), f"{at} missing timing phases")
                for phase, duration in zip(PHASES, item["ns"], strict=True):
                    if row["status"] == "invalid" and phase == "commit":
                        require(duration is None, f"{at} invalid input reached commit")
                    else:
                        require(type(duration) is int and duration >= 0, f"{at} missing phase time")
        require(sum(item["mounted"] for item in cycle) == sum(item["released"] for item in cycle), "Lifecycle balances do not close")
    lifetime = record["lifetime"]
    if not counted:
        require(lifetime is None, "Timing probe ran worker canary")
        return
    expected = dict(fifo=[["stale", 3], ["invalid", 3], ["applied", 8], ["stale", 8], ["stale", 8], ["applied", 12], ["stale", 0]],
                    mounts=21, queue_accepted=32, queue_applied=1, dropped=1, old_generation=3, restored_generation=22,
                    worker_stop=True, cross_owner=True, direct_denied=True, hidden_valid=True, injected_preserves=True,
                    removal_stops=True, old_frame_stable=True, overflow_rejected=True, all_released=True,
                    close_stops=True, expired_sender=True, stage_rejected=True, stop_observes_commit=True, destructor_releases=True)
    require(lifetime == expected, f"Worker or lease witness differs: {lifetime}")


def archive(counts, timing, output):
    output.mkdir(parents=True, exist_ok=False)
    source = runner.source_manifest(ROOT)
    commit = runner.git(ROOT, "rev-parse", "HEAD")
    paths = {"counts": counts, "timing": timing}
    binaries = {kind: runner.sha256(exe) for kind, exe in paths.items()}
    hashes, structures = {}, {}
    records = defaultdict(dict)

    def run(kind, mode, size, repetition):
        name = f"{kind}-{size}-{mode}-{repetition:02d}"
        receipt = output / f"{name}.json"
        require(runner.main(["--id", f"p2-06-{name}", "--framework", "graphics-ui", "--configuration", "Release",
                             "--workload", "lifecycle-study", "--output", str(receipt), "--timeout", "45", "--",
                             str(paths[kind]), mode, str(size)]) == 0, f"Lifecycle run failed {name}")
        result = json.loads(receipt.read_text(encoding="utf-8"))
        require(result["source_commit"] == commit and result["source_sha256"] == source and not result["stderr"] and
                result["executable"]["sha256"] == binaries[kind] and not result["source_changed_during_run"] and
                not result["executable_changed_during_run"], f"Changed source, executable or diagnostics in {name}")
        data = json.loads(result["stdout"])
        validate(data, mode, size, kind)
        hashes[receipt.name] = runner.sha256(receipt)
        if kind == "counts":
            structures[f"{size}/{mode}"] = [{key: row[key] for key in ("event", "mounted", "released", "visible", "live", "shape_work")}
                                             for row in data["cycles"][0]]
        else:
            for group in zip(*data["cycles"], strict=True):
                for index, phase in enumerate(PHASES):
                    samples = [row["ns"][index] for row in group]
                    if samples[0] is not None:
                        records[size, mode, group[0]["event"], phase][repetition] = samples

    for size in SIZES:
        for mode in MODES:
            run("counts", mode, size, 1)
    for repetition in range(1, REPETITIONS + 1):
        offset = repetition - 1
        for size in SIZES[offset:] + SIZES[:offset]:
            for mode in MODES if repetition % 2 else reversed(MODES):
                run("timing", mode, size, repetition)

    csv_file = output / "phase_stats.csv"
    with csv_file.open("x", encoding="utf-8", newline="") as stream:
        csv_rows = csv.writer(stream, lineterminator="\n")
        csv_rows.writerow(["size", "mode", "event", "phase", "sample_count", "process1_median_ns", "process2_median_ns",
                           "process3_median_ns", "median_ns", "min_process_median_ns", "max_process_median_ns"])
        for (size, mode, event, phase), grouped in sorted(records.items()):
            medians = [statistics.median(grouped[i]) for i in range(1, REPETITIONS + 1)]
            csv_rows.writerow([size, mode, event, phase, sum(map(len, grouped.values())), *medians,
                               statistics.median(medians), min(medians), max(medians)])
    require(source == runner.source_manifest(ROOT), "Lifecycle sources changed during matrix")
    summary = dict(status="passed", source_commit=commit, binary_sha256=binaries, receipts_sha256=hashes,
                   counts_processes=len(structures), timing_processes=len(hashes) - len(structures), warmup_cycles=WARMUP,
                   measured_cycles=CYCLES, structural_events=17, stats_rows=len(records), counts=structures,
                   phase_samples=sum(len(sample) for runs in records.values() for sample in runs.values()),
                   stats_sha256=runner.sha256(csv_file))
    with (output / "summary.json").open("x", encoding="utf-8", newline="\n") as stream:
        json.dump(summary, stream, indent=2)
        stream.write("\n")
    print(f"Verified {summary['counts_processes']} count runs, {summary['timing_processes']} timing runs and {summary['phase_samples']} timing samples")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--counts", type=Path, required=True)
    parser.add_argument("--timing", type=Path, required=True)
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    counts, timing = (path.resolve(strict=True) for path in (args.counts, args.timing))
    if args.output:
        archive(counts, timing, args.output.resolve())
        return
    for kind, executable, sizes in (("counts", counts, SIZES), ("timing", timing, (32,))):
        for size in sizes:
            for mode in MODES:
                result = subprocess.run([str(executable), mode, str(size)], capture_output=True, timeout=30)
                require(result.returncode == 0 and not result.stderr, result.stderr.decode("utf-8", "replace"))
                validate(json.loads(result.stdout), mode, size, kind)
    print("Verified retained/immediate state, frame order, subscriptions, effects and worker FIFO")


if __name__ == "__main__":
    main()

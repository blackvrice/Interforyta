"""Verify native Flex/DirectWrite geometry and collect paired, counter-free samples."""

import argparse
import json
import math
from pathlib import Path
import random
import statistics
import subprocess
from fractions import Fraction

import run_experiment as runner
from verify_authoring_candidate import validate_process


ROOT = Path(__file__).resolve().parents[1]
SIZES = (16, 64, 256)
POLICIES = ("full", "cached")
EVENTS = (
    "initial", "idle", "idle_again", "text", "hide", "show", "reorder", "resize", "grid",
    "font_style", "font_generation", "remove", "reinsert", "replace_same_id", "reject_edit", "reject_font", "retry",
)
FIXED = {
    "grow": [[0, 0, 200, 80], [10, 30, 50, 20], [70, 25, 63, 30], [143, 20, 47, 40]],
    "shrink": [[0, 0, 100, 50], [0, 0, 55, 20], [60, 0, 20, 25], [85, 0, 15, 30]],
    "wrap": [[0, 0, 110, 60], [40, 0, 70, 20], [0, 30, 50, 30], [60, 45, 50, 15]],
    "percent": [[0, 0, 120, 200], [10, 10, 50, 50], [10, 65, 30, 70]],
    "grid": [[0, 0, 101, 43], [3, 3, 47, 10], [52, 3, 46, 20], [3, 25, 47, 15]],
    "nested": [[0, 0, 150, 100], [5, 5, 70, 90], [7, 7, 66, 20], [7, 30, 66, 63], [79, 85, 50, 10]],
    "overflow": [[0, 0, 50, 30], [0, 0, 80, 40], [27, 0, 23, 12]],
    "space": [[0, 0, 57, 20], [0, 0, 10, 5], [24, 0, 10, 5], [47, 0, 10, 5]],
    "text_limit": [[0, 0, 0, 0], [0, 0, 12, 10]],
}


def require(condition, message):
    if not condition:
        raise ValueError(message)


def reference_tracks(space, tracks):
    """Invert a capped piecewise-linear function of one rational multiplier."""
    values = [min(high, max(low, base)) for base, low, high, _, _ in tracks]
    delta = space - sum(values)
    grow = delta > 0
    caps = [high - v if grow else v - low for (_, low, high, _, _), v in zip(tracks, values, strict=True)]
    weights = [g if grow else s * b for b, _, _, g, s in tracks]
    breaks = sorted({Fraction(cap, w) for cap, w in zip(caps, weights, strict=True) if w})

    def transfer(level):
        return [min(cap, w * level) for cap, w in zip(caps, weights, strict=True)]

    target = min(abs(delta), sum(cap for cap, w in zip(caps, weights, strict=True) if w))
    before = Fraction(0)
    exact = transfer(before)
    for point in breaks:
        after = transfer(point)
        if sum(after) >= target:
            rise = sum(after) - sum(exact)
            level = before + (point - before) * Fraction(target - sum(exact), rise) if rise else before
            exact = transfer(level)
            break
        before, exact = point, after
    whole = [int(n) for n in exact]
    order = sorted(range(len(tracks)), key=lambda i: (whole[i] - exact[i], i))
    for i in order[: target - sum(whole)]:
        whole[i] += 1
    return [v + transfer_value if grow else v - transfer_value for v, transfer_value in zip(values, whole, strict=True)]


def track_gate(executable):
    rng = random.Random(208)
    requests = [
        (1, [(0, 0, 100, 1, 1)] * 3),
        (3, [(10, 2, 10, 0, 1)] * 3),
        (0, [(9, 2, 15, 0, 0), (10, 5, 30, 0, 1)]),
        (32768, [(32768, 1, 32768, 64, 64)] * 64),
    ]
    for _ in range(512):
        tracks = []
        for _ in range(rng.randint(1, 14)):
            low = rng.randint(0, 25)
            tracks.append((rng.randint(0, 130), low, rng.randint(low, 150), rng.randint(0, 4), rng.randint(0, 4)))
        requests.append((rng.randint(0, 700), tracks))
    command_input = "".join(f"{space} {len(tracks)} " + " ".join(str(v) for track in tracks for v in track) + "\n" for space, tracks in requests)
    result = subprocess.run([executable, "--tracks"], input=command_input, encoding="utf-8", capture_output=True, check=True, timeout=20)
    expected = [reference_tracks(space, tracks) for space, tracks in requests]
    require(json.loads(result.stdout) == expected, "Native tracks differ from rational reference")
    return {"track_cases": len(requests), "seed": 208, "executable_sha256": runner.sha256(executable)}


def digest(boxes):
    result = 14695981039346656037
    for identity, *dimensions in boxes:
        raw = identity.encode() + b"\0" + b"".join(value.to_bytes(4, "little", signed=True) for value in dimensions)
        for byte in raw:
            result = ((result ^ byte) * 1099511628211) & ((1 << 64) - 1)
    return format(result, "x")


def validate_profile(profile, policy, size, instrumented, check):
    require(profile["instrumented"] is instrumented and profile["policy"] == policy and profile["size"] == size, "Profile identity differs")
    cycles = profile["cycles"]
    require(len(cycles) == (1 if check else 8), "Invalid number of cycles")
    if check:
        require(profile["fixed"].keys() == FIXED.keys(), "Fixed geometry missing")
        for name, rectangles in FIXED.items():
            ids = ["root", "inner", "a", "b", "c"] if name == "nested" else ["root", "a", "b", "c"][:len(rectangles)]
            actual = profile["fixed"][name]
            require([b[0] for b in actual] == ids and [b[1:5] for b in actual] == rectangles, f"Fixed geometry differs: {name} {actual}")
        require(profile["fixed"]["overflow"][0][-2:] == [30, 10], "Minimum size overflow differs")
        require(profile["fixed"]["text_limit"][1][-1] > 0, "Text height overflow missing")
        narrow, wide, korean, plain, wrapped, mono, bigger = profile["fonts"]
        require(narrow[0] < wide[0] and mono[0] != wide[0] and korean[0] > 0 and korean[4] == 1, "DirectWrite width signatures differ")
        require(0 < plain[3] < plain[0] and wrapped[1] > plain[1] and wrapped[4] > 1, "DirectWrite line metrics differ")
        require(bigger[0] > wide[0] and bigger[2] > wide[2], "DirectWrite scale signatures differ")
    signatures = []
    for i, cycle in enumerate(cycles):
        require(cycle["warmup"] is (not check and i < 2) and cycle["released"] is True, "Cycle warmup or source release differs")
        require(tuple(e["event"] for e in cycle["events"]) == EVENTS, "Invalid event sequence")
        by_name = {e["event"]: e for e in cycle["events"]}
        current = []
        for event in cycle["events"]:
            name = event["event"]
            require(event["rejected"] is (name in ("reject_edit", "reject_font")), "Invalid rejection state")
            require(event["boxes"] == 1 + 3 * (size - (name in ("hide", "remove"))), "Unexpected visible box count")
            require(len(event["us"]) == 3 and all(type(t) in (int, float) and math.isfinite(t) and t >= 0 for t in event["us"]), "Invalid timing sample")
            require(type(event["entries"]) is int and 0 <= event["entries"] <= 3 * 8192, "Cache entry bound exceeded")
            if policy == "full" or name == "reject_font":
                require(event["entries"] == 0, "Cache was retained after full solve or failed font")
            if instrumented:
                require(len(event["counts"]) == 6 and all(type(n) is int and n >= 0 for n in event["counts"]), "Invalid counters")
            else:
                require(event["counts"] is None, "Timing target exposed counters")
            if check:
                boxes = event["geometry"]
                require(len(boxes) == event["boxes"] == len({b[0] for b in boxes}), "Invalid geometry count or IDs")
                require(event["digest"] == digest(boxes), "Geometry fingerprint mismatch")
                require(all(len(b) == 8 and all(type(value) is int and value >= 0 for value in b[1:]) and b[5] <= b[4] for b in boxes), "Invalid bounds or baseline")
                lookup = {b[0]: b for b in boxes}
                for box in boxes:
                    if box[0].endswith(".title"):
                        marker = lookup[box[0].replace(".title", ".mark")]
                        require(box[2] + box[5] == marker[2] + marker[5], "Mixed text/box baseline not aligned")
            current.append(event["digest"])
        for later, earlier in (("idle", "initial"), ("idle_again", "idle"), ("font_generation", "font_style"),
                               ("reject_edit", "replace_same_id"), ("reject_font", "reject_edit"), ("retry", "reject_font"), ("show", "text")):
            require(by_name[later]["digest"] == by_name[earlier]["digest"], f"Layout changed at {later}")
        for after, before in (("text", "idle_again"), ("hide", "text"), ("reorder", "show"),
                              ("resize", "reorder"), ("grid", "resize"), ("font_style", "grid"),
                              ("reinsert", "remove"), ("replace_same_id", "reinsert")):
            require(by_name[after]["digest"] != by_name[before]["digest"], f"Stale layout after {after}")
        if instrumented and policy == "cached":
            for name in ("idle", "idle_again"):
                require(by_name[name]["counts"][:5] == [0, 1, 0, 0, 0], "Root cache hit recomputed layout")
            require(0 < by_name["text"]["counts"][0] < by_name["initial"]["counts"][0] and by_name["text"]["counts"][1] > 0,
                    "Single text edit failed to reuse subtrees after idle")
            require(by_name["font_generation"]["counts"][4] >= size and by_name["retry"]["counts"][4] >= size, "Font invalidation or retry did not remeasure")
        signatures.append(current)
    require(all(row == signatures[0] for row in signatures), "Layout changed between cycles")
    return signatures[0]


def invoke(executable, policy, size, instrumented, check):
    command = [executable, policy, str(size), *(["--check"] if check else [])]
    result = subprocess.run(command, encoding="utf-8", capture_output=True, check=True, timeout=60)
    profile = json.loads(result.stdout)
    signature = validate_profile(profile, policy, size, instrumented, check)
    return profile, signature


def collect(counts_binary, timing_binary, output):
    source = runner.source_manifest(ROOT)
    source_commit = runner.git(ROOT, "rev-parse", "HEAD")
    output.mkdir(parents=True, exist_ok=False)
    tracks = track_gate(counts_binary)

    def captured(executable, policy, size, probe, round_number=0):
        check = probe != "pilot"
        command = [str(executable), policy, str(size), *(["--check"] if check else [])]
        name = f"{probe}-{size}-{policy}" if check else f"pilot-{round_number}-{size}-{policy}"
        path = output / (name + ".json")
        rc = runner.main(["--id", name, "--framework", "graphics-ui", "--workload", "p2-08-flex-layout",
                          "--configuration", "Release", "--timeout", "90", "--output", str(path), "--", *command])
        require(rc == 0, f"Native layout process failed: {path}")
        receipt = json.loads(path.read_text(encoding="utf-8"))
        validate_process(receipt, executable, source, command)
        require(receipt["source_commit"] == source_commit, "Source commit changed during collection")
        profile = json.loads(receipt["stdout"])
        signature = validate_profile(profile, policy, size, probe == "counts", check)
        return profile, signature

    baseline = {}
    observations = []
    for size in SIZES:
        for probe, executable in (("counts", counts_binary), ("control", timing_binary)):
            for policy in POLICIES:
                profile, signature = captured(executable, policy, size, probe)
                frames = [event["geometry"] for event in profile["cycles"][0]["events"]]
                witness = (frames, profile["fonts"], signature)
                require(baseline.setdefault(size, witness) == witness, "Full and cached witnesses differ")
                if probe == "counts":
                    observations.append({"size": size, "policy": policy, "events": [
                        {key: event[key] for key in ("event", "counts", "boxes", "entries")} for event in profile["cycles"][0]["events"]
                    ]})
    runs = []
    for round_number in (1, 2, 3):
        order = [(size, policy) for size in SIZES for policy in POLICIES]
        if round_number == 2:
            order.reverse()
        for size, policy in order:
            profile, signature = captured(timing_binary, policy, size, "pilot", round_number)
            require(signature == baseline[size][2], "Timing output differs from correctness gate")
            measured = [row["events"] for row in profile["cycles"] if not row["warmup"]]
            for index, event in enumerate(EVENTS):
                per_stage = zip(*(row[index]["us"] for row in measured), strict=True)
                runs.append({"round": round_number, "size": size, "policy": policy, "event": event,
                             "median_us": [statistics.median(values) for values in per_stage]})
    groups = []
    for size in SIZES:
        for policy in POLICIES:
            for event in EVENTS:
                values = [r["median_us"] for r in runs if (r["size"], r["policy"], r["event"]) == (size, policy, event)]
                require(len(values) == 3, "Independent timing rounds missing")
                groups.append({"size": size, "policy": policy, "event": event, "round_values_us": values,
                               "median_us": [statistics.median(x) for x in zip(*values, strict=True)],
                               "range_us": [[min(x), max(x)] for x in zip(*values, strict=True)]})
    require(source == runner.source_manifest(ROOT), "Source changed during collection")
    summary = {
        "status": "passed", "source_commit": source_commit,
        "correctness_processes": 12, "geometry_witnesses": 12 * len(EVENTS), "timing_processes": 18,
        "measured_events": 18 * 6 * len(EVENTS), "tracks": tracks,
        "count_fields": ["layout_misses", "layout_hits", "intrinsic_misses", "intrinsic_hits", "font_calls", "evictions"],
        "timing_stages": ["edit_validate", "solve_prune", "record_geometry"],
        "observations": observations, "fonts": baseline[16][1], "groups": groups,
        "receipts_sha256": {p.name: runner.sha256(p) for p in sorted(output.glob("*.json"))},
    }
    with (output / "summary.json").open("x", encoding="utf-8", newline="\n") as stream:
        json.dump(summary, stream, ensure_ascii=False, indent=2)
        stream.write("\n")
    print(f"Flex comparison passed: {summary['measured_events']} measured events")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--counts", type=Path, required=True)
    parser.add_argument("--timing", type=Path, required=True)
    parser.add_argument("--output", type=Path, help="Collect and retain the full benchmark in a new directory")
    args = parser.parse_args()
    counts = args.counts.resolve(strict=True)
    timing = args.timing.resolve(strict=True)
    if args.output is not None:
        collect(counts, timing, args.output.resolve())
        return
    tracks = track_gate(counts)
    full, _ = invoke(timing, "full", 16, False, True)
    cached, _ = invoke(counts, "cached", 16, True, True)
    require(full["fixed"] == cached["fixed"] and full["fonts"] == cached["fonts"], "Fixed or font results differ by policy")
    require([e["geometry"] for e in full["cycles"][0]["events"]] == [e["geometry"] for e in cached["cycles"][0]["events"]],
            "Cached geometry differs from the full reference")
    print(f"Flex layout, DirectWrite and invalidation contracts passed with {tracks['track_cases']} rational track cases")


if __name__ == "__main__":
    main()

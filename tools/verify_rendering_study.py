"""Verify exact rendering output and collect CPU measurements from counter-free binaries."""

import argparse
import json
import math
from pathlib import Path
import statistics
import subprocess

import run_experiment as runner
from verify_authoring_candidate import validate_process

ROOT = Path(__file__).resolve().parents[1]
MODES = ("immediate", "display", "retained", "dirty")
SIZES = (32, 128, 512)
EVENTS = (
    "initial", "idle", "color", "move", "hide", "show", "clip", "texture", "reorder",
    "remove", "reinsert", "resize", "reject_input", "reject_submit", "retry", "idle_after_retry",
)
FAILURES = {"reject_input", "reject_submit"}
COUNT_FIELDS = ("visited", "reused", "draws", "batches", "fragments", "dirty_tiles", "painted_pixels", "restored_pixels")
TIMING_FIELDS = ("edit_validate", "prepare", "execute", "publish")


def require(condition, message):
    if not condition:
        raise ValueError(message)


def group(identity, offset=(0, 0), clip=None, children=(), brush=None):
    return dict(id=identity, offset=list(offset), visible=True, clip=None if clip is None else list(clip),
                children=list(children), brush=brush)


def shape(identity, rect, color, texture=0):
    return group(identity, brush=dict(rect=list(rect), color=color, texture=texture))


def initial_scene():
    return group("root", clip=(1, 1, 50, 37), children=[
        group("card0", (3, 3), (0, 0, 24, 18), [
            shape("card0.body", (-2, 0, 23, 17), 0xD0DF7A21, 1),
            group("nested", (4, 2), (1, 0, 15, 9), [shape("card0.badge", (-2, -1, 21, 12), 0x976619E0, 2)]),
        ]),
        group("card1", (13, 8), (0, 0, 20, 18), [
            shape("card1.body", (0, 0, 26, 20), 0x8541D58C), shape("card1.badge", (5, 2, 7, 14), 0xFF34AEFA),
        ]),
        shape("tail", (42, 27, 15, 13), 0xFF80603A),
        shape("outside", (-24, -11, 6, 5), 0xFFFFEEEE),
    ])


def lookup(root, identity):
    if root["id"] == identity:
        return root
    for child in root["children"]:
        found = lookup(child, identity)
        if found is not None:
            return found
    return None


def apply_reference(root, event):
    if event == "color":
        lookup(root, "card0.body")["brush"]["color"] = 0xF02364F1
    elif event == "move":
        lookup(root, "card0")["offset"] = [10, 6]
    elif event in ("hide", "show"):
        lookup(root, "card1")["visible"] = event == "show"
    elif event == "clip":
        lookup(root, "card0")["clip"] = [4, 1, 15, 12]
    elif event == "texture":
        lookup(root, "card0.badge")["brush"]["texture"] = 0
    elif event == "reorder":
        root["children"][:2] = root["children"][1::-1]
    elif event == "remove":
        root["children"].pop(1)
    elif event == "reinsert":
        replacement = initial_scene()["children"][0]
        replacement["children"][0]["brush"]["color"] = 0xEB303DF3
        root["children"].insert(1, replacement)
    elif event == "retry":
        lookup(root, "card0.body")["brush"]["color"] = 0xB023ACDD


def reference_pixels(tree, width, height):
    """Apply painter order using independent per-pixel clip predicates and channel arithmetic."""
    result = bytearray([0x10, 0x18, 0x20, 0xFF] * (width * height))

    def visit(item, ox, oy, masks):
        if not item["visible"]:
            return
        x, y = ox + item["offset"][0], oy + item["offset"][1]
        if item["clip"] is not None:
            left, top, w, h = item["clip"]
            masks = (*masks, (x + left, y + top, w, h))
        brush = item["brush"]
        if brush is not None:
            u, v, w, h = brush["rect"]
            dx, dy = x + u, y + v
            r, g, b, alpha = brush["color"].to_bytes(4, "little")
            for iy in range(h):
                py = dy + iy
                for ix in range(w):
                    px = dx + ix
                    if not (0 <= px < width and 0 <= py < height):
                        continue
                    if not all(cx <= px < cx + cw and cy <= py < cy + ch for cx, cy, cw, ch in masks):
                        continue
                    texture = brush["texture"]
                    shade = 255
                    if texture == 1 and (ix // 3 + iy // 3) % 2:
                        shade = 120
                    if texture == 2 and (ix + iy * 2) % 7 < 3:
                        shade = 180
                    p = 4 * (py * width + px)
                    for channel, tint in enumerate((r, g, b)):
                        source = (tint * shade + 127) // 255
                        result[p + channel] = (source * alpha + result[p + channel] * (255 - alpha) + 127) // 255
        for child in item["children"]:
            visit(child, x, y, masks)

    visit(tree, 0, 0, ())
    return bytes(result)


def fingerprint(pixels, width, height):
    data = width.to_bytes(4, "little") + height.to_bytes(4, "little") + pixels
    value = 14695981039346656037
    for byte in data:
        value = ((value ^ byte) * 1099511628211) & ((1 << 64) - 1)
    return f"{value:x}"


def profile_gate(profile, mode, size, counts, check):
    require(profile["case"] == "p2-09-rendering-structure" and profile["mode"] == mode and profile["size"] == size
            and profile["instrumented"] is counts, "Rendering executable identity differs")
    if size == 0:
        first, split = profile["batch_gate"]
        if counts:
            require(first[2:4] == [70, 2] and split[2:4] == [70, 5], "Batch limits or boundaries differ")
        else:
            require(first is None and split is None, "Timing binary emitted counters")
    require(len(profile["cycles"]) == (1 if check else 8), "Rendering cycle count differs")
    signatures = []
    for i, cycle in enumerate(profile["cycles"]):
        require(cycle["warmup"] is (not check and i < 2) and cycle["source_released"] is True, "Warmup or source release differs")
        require(tuple(row["event"] for row in cycle["events"]) == EVENTS, "Rendering event order differs")
        width, height = (320, 192) if size else (53, 39)
        scene = initial_scene() if not size else None
        by_name = {row["event"]: row for row in cycle["events"]}
        previous = None
        signatures.append([])
        for row in cycle["events"]:
            name = row["event"]
            if name == "resize":
                width, height = (221, 147) if size else (41, 29)
            require(row["viewport"] == [width, height], "Viewport changed outside resize")
            require(row["submitted"] is (name not in FAILURES) and row["rolled_back"] is (name == "reject_submit"),
                    "Transaction status differs")
            if name in FAILURES or name in ("idle", "idle_after_retry"):
                require(row["digest"] == previous, f"Pixel output changed at {name}")
            elif previous is not None:
                require(row["digest"] != previous, f"Scene operation didn't affect pixels: {size} {mode} {name}")
            require(len(row["us"]) == 4 and all(type(v) in (float, int) and math.isfinite(v) and v >= 0 for v in row["us"]),
                    "Invalid CPU timings")
            if counts:
                counters = row["counts"]
                require(len(counters) == len(COUNT_FIELDS) and all(type(n) is int and n >= 0 for n in counters), "Invalid counters")
                require(counters[3] <= counters[2], "More batches than draws")
                if name == "reject_input":
                    require(all(n == 0 for n in counters), "Invalid input reached rendering")
                if name == "reject_submit":
                    require(counters[6] > 0 and (counters[7] > 0 if mode == "dirty" else counters[7] == 0),
                            "Injected failure did not exercise the expected rollback")
            else:
                require(row["counts"] is None, "Timing binary emitted counters")
            if scene is not None:
                apply_reference(scene, name)
                require(row["scene"] == scene, f"C++ scene edit differs: {name}")
                pixels = reference_pixels(scene, width, height)
                require(bytes.fromhex(row["pixels"]) == pixels, f"Independent full-pixel oracle differs: {name} {mode}")
                require(row["digest"] == fingerprint(pixels, width, height), "Pixel digest differs")
            previous = row["digest"]
            signatures[-1].append(previous)
        if counts and mode == "dirty":
            require(by_name["idle"]["counts"][:7] == [0, 1, 0, 0, 0, 0, 0], "Idle reused scene or raster state incorrectly")
            require(0 < by_name["color"]["counts"][5] < by_name["initial"]["counts"][5], "Local edit didn't limit damage")
        if counts and mode == "retained":
            require(by_name["idle"]["counts"][:2] == [0, 1] and by_name["idle"]["counts"][2] > 0, "Retained policy must replay the full frame")
        if counts and mode in ("display", "immediate"):
            require(by_name["idle"]["counts"][0] > 0 and by_name["idle"]["counts"][1] == 0, "Non-retained policy reused a graph")
    require(all(s == signatures[0] for s in signatures), "Rendering changed between cycles")
    return signatures[0]


def group_timings(profiles):
    groups = {}
    for r, mode, size, profile in profiles:
        cycles = [c for c in profile["cycles"] if not c["warmup"]]
        for index, name in enumerate(EVENTS):
            if name in FAILURES:
                continue
            stage = zip(*(c["events"][index]["us"] for c in cycles), strict=True)
            groups.setdefault((size, mode, name), {})[r] = [statistics.median(values) for values in stage]
    result = []
    for (size, mode, name), rounds in sorted(groups.items()):
        require(set(rounds) == {1, 2, 3}, "Independent repetitions missing")
        values = [rounds[i] for i in (1, 2, 3)]
        result.append(dict(size=size, mode=mode, event=name, round_medians_us=values,
                           median_us=[statistics.median(v) for v in zip(*values, strict=True)],
                           range_us=[[min(v), max(v)] for v in zip(*values, strict=True)]))
    return result


def collect(counts, timing, output):
    output.mkdir(parents=True, exist_ok=False)
    source = runner.source_manifest(ROOT)
    commit = runner.git(ROOT, "rev-parse", "HEAD")
    signatures = {}
    observations = []

    def capture(exe, mode, size, probe, round_number=0):
        check = probe != "pilot"
        command = [str(exe), mode, str(size), *(["--check"] if check else [])]
        receipt = output / f"{probe}-{round_number}-{size}-{mode}.json"
        rc = runner.main(["--id", receipt.stem, "--framework", "graphics-ui", "--workload", "p2-09-rendering-structure",
                          "--configuration", "Release", "--timeout", "90", "--output", str(receipt), "--", *command])
        require(rc == 0, f"Rendering process failed: {receipt}")
        evidence = json.loads(receipt.read_text(encoding="utf-8"))
        validate_process(evidence, exe, source, command)
        require(evidence["source_commit"] == commit, "Rendering source revision changed")
        profile = json.loads(evidence["stdout"])
        signature = profile_gate(profile, mode, size, probe == "counts", check)
        require(signatures.setdefault(size, signature) == signature, "Rendering policies have different pixel output")
        return profile

    for size in (0, *SIZES):
        for mode in MODES:
            profile = capture(counts, mode, size, "counts")
            capture(timing, mode, size, "control")
            observations.append(dict(size=size, mode=mode,
                events={e["event"]: e["counts"] for e in profile["cycles"][0]["events"]}))
    profiles = []
    for r in (1, 2, 3):
        jobs = [(size, mode) for size in SIZES for mode in MODES]
        if r == 2:
            jobs.reverse()
        for size, mode in jobs:
            profiles.append((r, mode, size, capture(timing, mode, size, "pilot", r)))
    require(source == runner.source_manifest(ROOT), "Source changed during rendering collection")
    summary = dict(status="passed", source_commit=commit, correctness_processes=32, pixel_oracle_frames=8 * len(EVENTS),
                   timing_processes=len(profiles), measured_events=len(profiles) * 6 * (len(EVENTS) - len(FAILURES)),
                   timing_fields=TIMING_FIELDS, count_fields=COUNT_FIELDS, observations=observations, groups=group_timings(profiles),
                   receipts_sha256={p.name: runner.sha256(p) for p in sorted(output.glob("*.json"))})
    with (output / "summary.json").open("x", encoding="utf-8", newline="\n") as stream:
        json.dump(summary, stream, indent=2)
        stream.write("\n")
    print(f"Rendering study passed: {summary['measured_events']} measured events")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--counts", type=Path, required=True)
    parser.add_argument("--timing", type=Path, required=True)
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    counts, timing = (p.resolve(strict=True) for p in (args.counts, args.timing))
    if args.output:
        collect(counts, timing, args.output.resolve())
        return
    signatures = {}
    for size in (0, 32):
        for mode in MODES:
            for exe, instrumented in ((counts, True), (timing, False)):
                result = subprocess.run([str(exe), mode, str(size), "--check"], check=True, capture_output=True, encoding="utf-8", timeout=30)
                checked = profile_gate(json.loads(result.stdout), mode, size, instrumented, True)
                require(signatures.setdefault(size, checked) == checked, "Rendering policies have different pixel output")
    print("Rendering contracts passed: exact bitmap, painter/clip, batching, dirty replay, rollback and source lifetime")


if __name__ == "__main__":
    main()

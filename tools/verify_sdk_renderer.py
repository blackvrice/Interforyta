"""Validate a public-SDK, offscreen UI renderer study receipt."""

import argparse
import json
import math
from pathlib import Path
import re
import subprocess


MODES = ("warp", "hardware", "validation", "recover-warp")
BUDGET_FIELDS = {"budget_bytes", "usage_bytes", "available_for_reservation_bytes", "reservation_bytes"}


def require(passed, reason):
    if not passed:
        raise ValueError(reason)


def validate_memory_budget(memory, adapter, expect_builder):
    require(memory["scope"] == "d3d12-process-adapter-node0", "Unexpected memory budget scope")
    require(isinstance(adapter, str) and re.fullmatch(r"0|[1-9][0-9]{0,19}", adapter) is not None
            and int(adapter) < 2**64, "Invalid memory budget adapter identity")
    expected = ["device-ready", "layered-submitted", "layered-released"]
    if expect_builder:
        expected.append("builder-submitted")
    expected.append("study-released")
    require([sample["stage"] for sample in memory["snapshots"]] == expected, "Memory budget stage order differs")
    for sample in memory["snapshots"]:
        counts = [sample[key] for key in ("sdk_allocation_bytes", "sdk_unique_resources", "sdk_pending_submissions")]
        require(all(type(value) is int and value >= 0 for value in counts), "Invalid SDK resource counters")
        if sample["stage"].endswith("-released"):
            require(counts == [0, 0, 0], "SDK resources retained after release")
        if sample["stage"].endswith("-submitted"):
            require(counts[0] > 0 and counts[1] > 0, "Missing SDK-owned resources during submission")
        for segment in ("local", "non_local"):
            query = sample[segment]
            elapsed, budget, error = query["query_host_ns"], query["budget"], query["error"]
            require(type(elapsed) is int and elapsed >= 0, "Invalid memory budget host time")
            if budget is None:
                require(isinstance(error, dict) and type(error.get("native_code")) is int
                        and isinstance(error.get("message"), str) and bool(error["message"]),
                        "Missing memory budget error details")
                require(error.get("status") == "unsupported", f"Memory budget query failed: {sample['stage']} {segment}: {error}")
            else:
                require(error is None and isinstance(budget, dict) and budget.keys() == BUDGET_FIELDS
                        and all(type(value) is int and 0 <= value < 2**64 for value in budget.values()),
                        "Invalid observed memory budget counters")


def validate(record, mode, expect_builder, *, expect_memory_budget=False):
    recovery = mode == "recover-warp"
    require(record["schema_version"] == 1 and record["mode"] == mode and record["backend"] == "D3D12",
            "Unexpected SDK renderer mode or backend")
    require(isinstance(record["adapter"], str) and bool(record["adapter"]), "Missing actual adapter name")
    require(re.fullmatch(r"[0-9a-f]{64}", record["sdk_fingerprint"]) is not None, "Missing SDK build fingerprint")
    require(record["software"] is (mode in ("warp", "recover-warp")) and record["recovery_verified"] is recovery,
            "Unexpected software or recovery mode")
    require(record["validation_errors"] == (0 if mode == "validation" else None), "Unexpected D3D12 validation result")
    require(record["submitted_before_wait"] == 2 and record["rejected_plans"] == 6 and
            record["resources_after_release"] == record["pending_after_release"] == 0,
            "Missing renderer resource, rejection or fence evidence")

    names = ["layered", "resized", "retry", "clear"]
    if expect_builder:
        names.append("builder-settings")
    duration = record["gpu_render_pass_ms"]
    if record["timestamp_queries"] is True:
        require(type(duration) in (float, int) and math.isfinite(duration) and duration >= 0, "Missing usable GPU timestamp")
        names.append("timestamp-pass")
    else:
        require(record["timestamp_queries"] is False and duration is None, "Unsupported timestamp must be null")
    if recovery:
        names.append("recovered")
    frames = record["frames"]
    require([frame["name"] for frame in frames] == names, "Missing or unexpected rendered frame")
    by_name = {frame["name"]: frame for frame in frames}
    for frame in frames:
        width, height = frame["width"], frame["height"]
        require(width > 0 and height > 0 and frame["row_pitch"] >= width * 4 and frame["row_pitch"] % 256 == 0,
                "Invalid D3D12 readback footprint")
        require(frame["max_delta"] in (0, 1) and 0 <= frame["rgb_differences"] <= frame["blended_pixels"] * 3 and
                (frame["max_delta"] == 0) == (frame["rgb_differences"] == 0), "Pixel comparison summary inconsistent")
        for key in ("gpu_fnv1a64", "mock_fnv1a64"):
            require(re.fullmatch(r"[0-9a-f]{16}", frame[key]) is not None, "Missing RGBA fingerprint")
        if not frame["rgb_differences"]:
            require(frame["gpu_fnv1a64"] == frame["mock_fnv1a64"], "Exact RGBA fingerprint mismatch")

    first, resized, retry, clear = frames[:4]
    require([(f["width"], f["height"]) for f in frames[:4]] == [(131, 79), (113, 61), (131, 79), (17, 9)],
            "Missing expected readback sizes")
    for frame in (first, resized, retry):
        require(frame["batches"] == 6 and frame["quads"] > frame["batches"] and
                frame["hangul"] == frame["images"] == 2 and frame["glyphs"] >= 4 and frame["glyph_pixels"] > 50 and
                frame["blended_pixels"] > 0 and frame["row_pitch"] > frame["width"] * 4,
                "Layered geometry, glyph, image, clipping or blend evidence is incomplete")
    require(first["gpu_fnv1a64"] != resized["gpu_fnv1a64"] and first["gpu_fnv1a64"] == retry["gpu_fnv1a64"],
            "Resize or retry output differs from expected")
    require(all(clear[key] == 0 for key in ("batches", "quads", "glyphs", "images", "blended_pixels", "rgb_differences")),
            "Clear-only path recorded unexpected drawing")
    if expect_builder:
        builder = by_name["builder-settings"]
        require((builder["width"], builder["height"]) == (1000, 700) and builder["quads"] >= 10 and
                builder["batches"] > 1 and builder["glyphs"] >= 10 and builder["glyph_pixels"] > 100,
                "Missing live Builder geometry and text")
    if "timestamp-pass" in by_name:
        require(by_name["timestamp-pass"]["gpu_fnv1a64"] == first["gpu_fnv1a64"], "Timestamp GPU bitmap differs")
    if recovery:
        fresh = by_name["recovered"]
        require(first["gpu_fnv1a64"] == fresh["gpu_fnv1a64"] and first["mock_fnv1a64"] == fresh["mock_fnv1a64"],
                "Recovered UI differs from pre-removal UI")
    if expect_memory_budget or "memory_budget" in record:
        require(isinstance(record.get("memory_budget"), dict), "Missing requested memory budget observations")
        validate_memory_budget(record["memory_budget"], record.get("adapter_id"), expect_builder)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--executable", type=Path, required=True)
    parser.add_argument("--mode", choices=MODES, required=True)
    parser.add_argument("--expect-builder", action="store_true")
    parser.add_argument("--memory-budget", action="store_true")
    args = parser.parse_args()
    command = [str(args.executable.resolve(strict=True)), args.mode]
    if args.memory_budget:
        command.append("--memory-budget")
    result = subprocess.run(command, capture_output=True, timeout=70)
    if result.returncode != 0 or result.stderr:
        parser.exit(1, f"SDK UI renderer study exit {result.returncode}\n{result.stderr.decode('utf-8', 'replace')}\n")
    record = json.loads(result.stdout.decode("utf-8"))
    validate(record, args.mode, args.expect_builder, expect_memory_budget=args.memory_budget)
    frames = record["frames"]
    print(f"Verified {len(frames)} {args.mode} frames and {sum(f['width'] * f['height'] for f in frames)} RGBA pixels")


if __name__ == "__main__":
    main()

"""Capture a correctness-gated, serial Windows product frame baseline."""
import argparse
import json
import math
import os
import platform
from pathlib import Path
import statistics
import subprocess
import sys
import time

import run_experiment as runner

ROOT = Path(__file__).resolve().parents[1]
APPS = ("settings", "media", "game")
WARMUP = 8
FRAME_COUNT = {"settings": 3, "media": 5, "game": 9}
FRAME_TIMES = ("cpu_frame_ms", "completion_wait_ms", "update_ms", "layout_ms", "display_list_ms",
               "prepare_ms", "upload_ms", "record_ms", "submit_ms", "present_call_ms", "gpu_pass_ms")
MEMORY_FIELDS = ("private_bytes", "working_set_bytes", "native_resources", "native_resource_bytes")


def require(condition, message):
    if not condition:
        raise ValueError(message)


def write(path, value):
    path.write_text(json.dumps(value, indent=2, allow_nan=False) + "\n", encoding="utf-8", newline="\n")


def rows(raw):
    return [json.loads(line) for line in raw.splitlines() if line.startswith("{")]


def finite(value):
    return type(value) in (int, float) and math.isfinite(value) and value >= 0


def integer(value):
    return type(value) is int and value >= 0


def distribution(values):
    samples = sorted(value for value in values if value is not None)
    if not samples:
        return {"count": 0, "mean": None, "p50": None, "p95": None, "p99": None, "variance": None, "stddev": None}
    def rank(p):
        return samples[max(0, math.ceil(p * len(samples)) - 1)]
    return {"count": len(samples), "mean": statistics.fmean(samples), "p50": rank(.5), "p95": rank(.95),
            "p99": rank(.99), "variance": statistics.pvariance(samples), "stddev": statistics.pstdev(samples)}


def validate(raw, app, adapter, cycles, reuse_composition=False, reuse_upload=False, reuse_commands=False,
             batch_glyphs=False, reuse_geometry=False, reuse_layout=False):
    records = rows(raw)
    require(len(records) >= 3 and records[0].get("product_baseline") == "header" and
            records[-1].get("product_baseline") == "complete", "Missing baseline header or completion")
    header, end = records[0], records[-1]
    require(header["app"] == app and header["validation"] is False and header["warmup"] == WARMUP and header["cycles"] == cycles,
            "Wrong measured workload or validation mode")
    require(header.get("composition_reuse", False) is reuse_composition, "Composition candidate differs from requested mode")
    require(header.get("upload_reuse", False) is reuse_upload, "Upload buffer candidate differs from requested mode")
    require(header.get("command_reuse", False) is reuse_commands, "Command list candidate differs from requested mode")
    require(header.get("batch_glyphs", False) is batch_glyphs and header.get("geometry_reuse", False) is reuse_geometry and
            header.get("layout_reuse", False) is reuse_layout and (not reuse_layout or app == "settings"), "Display preparation candidate differs from requested mode")
    if "gui_handles_sampled" in header:
        require(header["gui_handles_sampled"] is True and app != "settings", "Invalid editor handle sampling scope")
    require(header["cpu_scope"] == ("wm_paint" if app == "settings" else "sdk_profiled_present") and
            header["gpu_scope"] == "ui_composition_pass", "Timing scope changed")
    require(bool(header["adapter"]) and (header["adapter"] == "Microsoft Basic Render Driver") == (adapter == "warp") and
            integer(header["adapter_id"]) and len(header["sdk_fingerprint"]) > 0, "Adapter or SDK identity differs")
    require(type(header["gpu_supported"]) is bool and all(integer(header[key]) and header[key] > 0 for key in ("width", "height", "dpi")),
            "Invalid device capabilities or extent")
    hashes = header["reference_hashes"]
    require(type(hashes) is list and len(hashes) == (2 if app == "settings" else 1) and len(set(hashes)) == len(hashes) and
            all(type(h) is str and len(h) == 16 and all(c in "0123456789abcdef" for c in h) for h in hashes),
            "Reference pixel fingerprints differ or are missing")
    require(end["correctness"] is True and end["close"] is True, "Product correctness or teardown failed")
    index = 1
    frames, checkpoints = [], []
    for cycle in range(cycles + 1):
        expected_count = FRAME_COUNT[app] if cycle else 0
        expected_labels = ("steady", "popup_open", "popup_close") if app == "settings" else ("editor_cycle",) * expected_count
        for label in expected_labels[:expected_count]:
            require(index < len(records) - 1, "Missing profiled frame")
            row = records[index]; index += 1
            require(row["product_baseline"] == "frame" and row["cycle"] == cycle and row["index"] == len(frames) + 1 and row["workload"] == label,
                    "Frame sequence or workload differs")
            require(all(finite(row[key]) for key in ("cpu_frame_ms", "completion_wait_ms", "prepare_ms", "upload_ms", "record_ms", "submit_ms", "present_call_ms")),
                    "Non-finite or missing CPU stage")
            require((finite(row["gpu_pass_ms"]) if header["gpu_supported"] else row["gpu_pass_ms"] is None), "Missing or fabricated GPU timestamp")
            for key in ("update_ms", "display_list_ms", "layout_ms"):
                measured = app == "settings" and (key != "layout_ms" or label != "steady")
                require(finite(row[key]) if measured else row[key] is None, "Application phase does not match its scope")
            require(row["submissions"] == 1 and all(integer(row[key]) for key in ("draw_calls", "scissor_calls", "geometry_upload_bytes", "texture_upload_bytes")), "Invalid GPU counters")
            if "composition_reuse" in header:
                created, reused = row["composition_targets_created"], row["composition_targets_reused"]
                expected = (0, 3) if reuse_composition and app == "settings" else (3, 0) if app == "settings" else (0, 0)
                require((created, reused) == expected, "Composition targets did not match the declared candidate")
            if "upload_reuse" in header:
                created, reused = row["upload_buffers_created"], row["upload_buffers_reused"]
                require(integer(created) and integer(reused) and created + reused == 2 and (reuse_upload or reused == 0),
                        "Upload buffer frame accounting differs from the fixed warm workload")
            if "command_reuse" in header:
                created, reused = row["command_lists_created"], row["command_lists_reused"]
                require(integer(created) and integer(reused) and created + reused == 1 and (reuse_commands or reused == 0),
                        "Command list frame accounting differs from the single submission")
            if "batch_glyphs" in header:
                require(integer(row["clipped_glyph_quads"]) and (batch_glyphs or row["clipped_glyph_quads"] == 0) and
                    type(row["prepared_geometry_reused"]) is bool and (reuse_geometry or not row["prepared_geometry_reused"]) and
                    type(row["layout_cache_hit"]) is bool and (not row["layout_cache_hit"] or (reuse_layout and row["layout_ms"] is not None)),
                    "Preparation frame counter differs from the requested candidate")
            frames.append(row)
        require(index < len(records) - 1, "Missing drained checkpoint")
        row = records[index]; index += 1
        require(row["product_baseline"] == "checkpoint" and row["cycle"] == cycle and row["frames"] == len(frames) and
                row["native_pending"] == row["logical_pending"] == 0 and all(integer(row[k]) for k in MEMORY_FIELDS + ("generation", "process_cpu_ticks", "compared_pixels")),
                "Invalid or undrained checkpoint")
        require(row["private_bytes"] > 0 and row["working_set_bytes"] > 0 and row["generation"] > 0 and finite(row["cycle_wall_ms"]), "Incomplete memory or cycle receipt")
        if header.get("gui_handles_sampled", False):
            require(all(integer(row.get(key)) and row[key] > 0 for key in ("gdi_handles", "user_handles")), "Missing or invalid editor handle counts")
            if cycle:
                require(all(row[key] == checkpoints[0][key] for key in ("gdi_handles", "user_handles")), "Editor GDI/USER handle baseline drifted")
        if cycle:
            prior = checkpoints[-1]
            require(row["compared_pixels"] > prior["compared_pixels"] and row["process_cpu_ticks"] >= prior["process_cpu_ticks"] and
                    row["generation"] == prior["generation"] and row["cycle_wall_ms"] > 0, "Checkpoint did not preserve correctness and identity")
            if app != "settings":
                require(row["native_resources"] == prior["native_resources"] and row["native_resource_bytes"] == prior["native_resource_bytes"], "Fixed editor resource set drifted")
        else:
            require(row["compared_pixels"] == 0 and row["cycle_wall_ms"] == 0, "Invalid initial checkpoint")
        if "upload_reuse" in header:
            require(all(integer(row[key]) for key in ("retained_upload_buffers", "retained_upload_bytes", "total_upload_created", "total_upload_reused")) and
                    row["retained_upload_buffers"] <= 16 and row["retained_upload_bytes"] <= 16 * 1024 * 1024,
                    "Upload buffer working set exceeds the cache bounds")
            if not reuse_upload:
                require(row["retained_upload_buffers"] == row["retained_upload_bytes"] == row["total_upload_reused"] == 0,
                        "Fresh mode retained or reused an upload buffer")
            if cycle:
                prior = checkpoints[-1]
                require(row["total_upload_created"] >= prior["total_upload_created"] and row["total_upload_reused"] >= prior["total_upload_reused"],
                        "Upload counters moved backwards")
                require((row["total_upload_created"] + row["total_upload_reused"]) -
                        (prior["total_upload_created"] + prior["total_upload_reused"]) >= expected_count * 2,
                        "Cycle omitted its presented uploads")
        if "command_reuse" in header:
            require(all(integer(row[key]) for key in ("retained_command_lists", "total_command_created", "total_command_reused")) and
                    row["retained_command_lists"] <= 1, "Command list working set exceeds its one-slot bound")
            if not reuse_commands:
                require(row["retained_command_lists"] == row["total_command_reused"] == 0, "Fresh mode retained or reused a command list")
            if cycle:
                prior = checkpoints[-1]
                require(row["total_command_created"] >= prior["total_command_created"] and row["total_command_reused"] >= prior["total_command_reused"],
                        "Command list counters moved backwards")
                require((row["total_command_created"] + row["total_command_reused"]) -
                        (prior["total_command_created"] + prior["total_command_reused"]) >= expected_count,
                        "Cycle omitted its presented command lists")
        if "batch_glyphs" in header:
            require(all(integer(row[key]) for key in ("retained_geometry_entries", "retained_geometry_bytes", "retained_layout_entries")) and
                row["retained_geometry_entries"] <= 2 and row["retained_geometry_bytes"] <= 4 * 1024 * 1024 and row["retained_layout_entries"] <= 2,
                "Preparation cache exceeded its bounds")
            require(reuse_geometry or row["retained_geometry_entries"] == row["retained_geometry_bytes"] == 0, "Fresh geometry retained cache entries")
            require(reuse_layout or row["retained_layout_entries"] == 0, "Fresh layout retained cache entries")
        checkpoints.append(row)
    require(index == len(records) - 1 and end["frames"] == len(frames) and end["compared_pixels"] == checkpoints[-1]["compared_pixels"], "Incomplete or unexpected baseline records")
    return header, frames, checkpoints


def summarize(frames, checkpoints):
    grouped = {}
    for label in sorted({frame["workload"] for frame in frames}):
        group = [frame for frame in frames if frame["workload"] == label]
        grouped[label] = {key: distribution([frame[key] for frame in group]) for key in FRAME_TIMES}
    report = {"frame_count": len(frames), "workloads_ms": grouped,
            "cycle_wall_ms": distribution([row["cycle_wall_ms"] for row in checkpoints[1:]]),
            "process_cpu_ms_per_cycle": distribution([(b["process_cpu_ticks"] - a["process_cpu_ticks"]) / 10000 for a, b in zip(checkpoints, checkpoints[1:])]),
            "memory": {key: {"initial": checkpoints[0][key], "peak": max(row[key] for row in checkpoints), "final": checkpoints[-1][key]} for key in MEMORY_FIELDS},
            "compared_pixels": checkpoints[-1]["compared_pixels"]}
    if "composition_targets_created" in frames[0]:
        report["composition_targets"] = {key: sum(f[key] for f in frames) for key in ("composition_targets_created", "composition_targets_reused")}
    if "upload_buffers_created" in frames[0]:
        report["upload_frame_buffers"] = {key: sum(f[key] for f in frames) for key in ("upload_buffers_created", "upload_buffers_reused")}
        report["upload_workload_buffers"] = {key: checkpoints[-1][key] - checkpoints[0][key] for key in ("total_upload_created", "total_upload_reused")}
        report["upload_working_set"] = {key: max(row[key] for row in checkpoints) for key in ("retained_upload_buffers", "retained_upload_bytes")}
    if "command_lists_created" in frames[0]:
        report["command_frame_lists"] = {key: sum(f[key] for f in frames) for key in ("command_lists_created", "command_lists_reused")}
        report["command_workload_lists"] = {key: checkpoints[-1][key] - checkpoints[0][key] for key in ("total_command_created", "total_command_reused")}
        report["retained_command_lists"] = max(row["retained_command_lists"] for row in checkpoints)
    if "clipped_glyph_quads" in frames[0]:
        report["preparation"] = {key: sum(f[key] for f in frames) for key in ("clipped_glyph_quads", "prepared_geometry_reused", "layout_cache_hit")}
        report["preparation"]["layout_frames"] = sum(f["layout_ms"] is not None for f in frames)
        report["preparation"]["working_set"] = {key: max(row[key] for row in checkpoints) for key in ("retained_geometry_entries", "retained_geometry_bytes", "retained_layout_entries")}
        report["preparation"]["workload_counters"] = {key: sum(f[key] for f in frames) for key in ("draw_calls", "scissor_calls", "geometry_upload_bytes", "texture_upload_bytes", "submissions")}
    if "gdi_handles" in checkpoints[0]:
        report["gui_handles"] = {key: {"initial": checkpoints[0][key], "peak": max(row[key] for row in checkpoints),
                                        "final": checkpoints[-1][key]} for key in ("gdi_handles", "user_handles")}
    return report


def gate(raw, app, adapter):
    lines = rows(raw)
    key = {"settings": "settings_frame_profiler", "media": "media_video", "game": "game_3d"}[app]
    if app == "game":
        require(len(lines) == 2 and lines[0].get("game_graph_win32") == "passed" and
                all(lines[0].get(field) is True for field in ("selection", "zoom_anchor", "pan", "capture_cancel", "scene_isolated")),
                "Game graph correctness did not pass before timing")
    else:
        require(len(lines) == 1, "Unexpected correctness receipt count")
    require(lines[-1].get(key) == "passed", "Correctness did not pass before timing")
    result = lines[-1]
    require((result["adapter"] == "Microsoft Basic Render Driver") == (adapter == "warp"), "Correctness used a different adapter class")
    require(result.get("validation_errors") == 0 if app == "settings" else result.get("validation") is True, "Correctness did not use validation")
    return result


def command_for(app, executable, directory, adapter, cycles=None, reuse_composition=False, reuse_upload=False, reuse_commands=False,
                batch_glyphs=False, reuse_geometry=False, reuse_layout=False):
    command = [str(executable)]
    if cycles is None:
        command += {"settings": ["--verify-frame-profiler"], "media": ["--verify-video", str(directory / "fixture")], "game": ["--verify-3d"]}[app]
        command += ["--validation"]
    else:
        if app != "settings":
            command += ["--soak-video" if app == "media" else "--soak-3d", str(directory / "fixture"), "--warmup", str(WARMUP)]
        command += ["--product-baseline", str(cycles)]
    if adapter == "warp": command.append("--warp")
    if reuse_composition: command.append("--reuse-composition-targets")
    if reuse_upload: command.append("--reuse-upload-buffers")
    if reuse_commands: command.append("--reuse-command-lists")
    if batch_glyphs: command.append("--batch-clipped-glyphs")
    if reuse_geometry: command.append("--reuse-prepared-geometry")
    if reuse_layout: command.append("--reuse-settings-layout")
    return command


def collect(directory, executable, command):
    directory.mkdir()
    binary_hash = runner.sha256(executable)
    write(directory / "launch.json", {"command": command, "executable_sha256": binary_hash})
    start = time.monotonic()
    with (directory / "run.jsonl").open("wb") as output:
        try:
            process = subprocess.run(command, cwd=ROOT, stdout=output, stderr=subprocess.STDOUT, timeout=600)
        except subprocess.TimeoutExpired:
            write(directory / "process.json", {"status": "timeout", "wall_seconds": time.monotonic() - start})
            raise
    write(directory / "process.json", {"exit_code": process.returncode, "wall_seconds": time.monotonic() - start})
    require(process.returncode == 0, f"Product workload failed: {directory / 'run.jsonl'}")
    require(runner.sha256(executable) == binary_hash, "Executable changed during the run")
    return (directory / "run.jsonl").read_text(encoding="utf-8", errors="replace")


def environment():
    result = {"os": platform.platform(), "machine": platform.machine(), "cpu": platform.processor(), "logical_cpus": os.cpu_count(),
              "nvidia_driver_query": None}
    if sys.platform == "win32":
        try:
            import winreg
            with winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE, r"HARDWARE\DESCRIPTION\System\CentralProcessor\0") as key:
                result["cpu"] = winreg.QueryValueEx(key, "ProcessorNameString")[0].strip()
        except OSError:
            pass
        try:
            driver = subprocess.run(["nvidia-smi", "--query-gpu=name,driver_version", "--format=csv,noheader"],
                                    capture_output=True, text=True, timeout=10)
            if driver.returncode == 0: result["nvidia_driver_query"] = driver.stdout.strip().splitlines()
        except (OSError, subprocess.TimeoutExpired):
            pass
    return result


def run(args):
    require(not args.reuse_settings_layout or args.app == "settings", "Settings layout reuse applies only to Settings")
    output = args.output.resolve(); output.mkdir(parents=True, exist_ok=False)
    exes = {"settings": args.build_dir / args.config / "gui_sdk_settings.exe"}
    exes.update({app: args.build_dir / "examples" / f"{app}-editor" / args.config / f"gui_{app}_editor_win32.exe" for app in APPS[1:]})
    exes = {app: path.resolve(strict=True) for app, path in exes.items()}
    result = {}
    for adapter in ("warp", "hardware"):
        if args.adapter not in ("all", adapter): continue
        for app in APPS:
            if args.app not in ("all", app): continue
            folder = output / f"{app}-{adapter}"; folder.mkdir()
            print(f"Correctness {app}/{adapter}", flush=True)
            gate_path = folder / "correctness"
            flags = (args.reuse_composition_targets, args.reuse_upload_buffers, args.reuse_command_lists,
                     args.batch_clipped_glyphs, args.reuse_prepared_geometry, args.reuse_settings_layout)
            proof = gate(collect(gate_path, exes[app], command_for(app, exes[app], gate_path, adapter, None, *flags)), app, adapter)
            write(gate_path / "summary.json", proof)
            combined_frames, per_round = [], []
            header = None
            for round_index in range(1, args.rounds + 1):
                directory = folder / f"round-{round_index:02d}"
                print(f"Baseline {app}/{adapter} round {round_index}", flush=True)
                h, frames, checkpoints = validate(collect(directory, exes[app], command_for(app, exes[app], directory, adapter, args.cycles, *flags)), app, adapter, args.cycles, *flags)
                require(app == "settings" or h.get("gui_handles_sampled") is True, "Current editor baseline must report GDI/USER handles")
                require(h["adapter"] == proof["adapter"] and h["sdk_fingerprint"] == proof.get("sdk_fingerprint", h["sdk_fingerprint"]), "Correctness and timing identity differ")
                require(header is None or h == header, "Round environment or extents changed")
                header = h
                report = summarize(frames, checkpoints); write(directory / "summary.json", report)
                combined_frames.extend(frames); per_round.append(report)
            result[folder.name] = {"header": header, "rounds": per_round,
                "combined_frames_ms": {label: {key: distribution([frame[key] for frame in combined_frames if frame["workload"] == label]) for key in FRAME_TIMES}
                                       for label in sorted({frame["workload"] for frame in combined_frames})}}
    hashes = {path.relative_to(output).as_posix(): runner.sha256(path) for path in sorted(output.rglob("*")) if path.is_file()}
    write(output / "summary.json", {"status": "windows_baseline_observed", "source_base_commit": runner.git(ROOT, "rev-parse", "HEAD"),
        "environment": environment(), "config": args.config, "rounds": args.rounds, "cycles": args.cycles,
        "metric_policy": "nearest-rank quantiles; population variance; per-round settled memory; GPU scope is composition only",
        "runs": result, "artifact_sha256": hashes})
    return 0


def positive(value):
    n = int(value)
    if not 1 <= n <= 3600: raise argparse.ArgumentTypeError("must be 1..3600")
    return n


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-dir", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--config", default="Release")
    parser.add_argument("--app", choices=("all", *APPS), default="all")
    parser.add_argument("--adapter", choices=("all", "warp", "hardware"), default="all")
    parser.add_argument("--rounds", type=positive, default=3)
    parser.add_argument("--cycles", type=positive, default=40)
    parser.add_argument("--reuse-composition-targets", action="store_true", help="Opt in to the bounded composition candidate")
    parser.add_argument("--reuse-upload-buffers", action="store_true", help="Opt in to fence-protected upload buffer reuse")
    parser.add_argument("--reuse-command-lists", action="store_true", help="Opt in to fence-protected command list reuse")
    parser.add_argument("--batch-clipped-glyphs", action="store_true")
    parser.add_argument("--reuse-prepared-geometry", action="store_true")
    parser.add_argument("--reuse-settings-layout", action="store_true")
    try: return run(parser.parse_args())
    except (ValueError, OSError, KeyError, TypeError, subprocess.TimeoutExpired) as error:
        print(error, file=sys.stderr); return 1


if __name__ == "__main__":
    raise SystemExit(main())

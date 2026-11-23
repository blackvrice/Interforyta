"""Verify R4 component observations and optionally validate offscreen frames."""
import argparse
import csv
import datetime
import json
import os
from pathlib import Path
import statistics
import subprocess
import sys
import uuid

import run_experiment as runner
import runtime_components as contract
from verify_settings import read_rgb, write_png

ROOT = Path(__file__).resolve().parents[1]
HOSTS = {
    "qt-quick": ("qt", "qml-grid-repeater-no-window"),
    "slint": ("slint", "manual-grid-slint-live-repeaters-viewport-captions"),
    "dear-imgui": ("imgui", "manual-grid-imgui-item-submission"),
    "rmlui": ("rmlui", "rcss-flex-wrap-viewport-culling"),
}
BACKENDS = {
    "qt-quick": "qt-quick-software-paint-device",
    "slint": "slint-software-rgb8",
    "dear-imgui": "imgui-opengl2-framebuffer",
    "rmlui": "rmlui-opengl2-framebuffer",
}
FRAME_HEIGHT = 900
FRAME_COUNT = 100
TEXT_INSET_Y = 12
TEXT_HALF_WIDTH = 110
CANVAS = bytes.fromhex("111827")
CARD = bytes.fromhex("202737")
RGB_PILOT = "offscreen-pilot"
RGB_PROTOCOL = ROOT / "fixtures/runtime-components-offscreen-pilot.json"
RESOURCE_PROTOCOL = ROOT / "fixtures/runtime-components-process-resources.json"
GPU_PROTOCOL = ROOT / "fixtures/runtime-components-gpu-timing.json"
WORK_PROTOCOL = ROOT / "fixtures/runtime-components-renderer-work.json"
REPLICATE_PROTOCOL = ROOT / "fixtures/runtime-components-offscreen-replicates.json"
TIMING_FIELDS = ("dispatch_ms", "observed_ms", "render_readback_ms", "request_to_rgb_ms")
RESOURCE_FIELDS = ("process_cpu_ms", "private_before_bytes", "private_after_bytes",
                   "working_set_before_bytes", "working_set_after_bytes")
WORK_FIELDS = ("draw_calls", "submitted_indices", "texture_upload_calls", "texture_upload_bytes")
PREVIEW_INPUT_CHECKS = ["unrelated-key", "repeat-space", "repeat-enter", "repeat-right",
                        "space", "enter", "right", "escape", "close"]
PREVIEW_ADVANCE_ACTIONS = ("space", "enter", "right")
PREVIEW_GDI_PROTOCOLS = ("r4-win32-preview-gdi-v1", "r4-win32-preview-gdi-v2")


def write_json(path, data):
    with path.open("x", encoding="utf-8", newline="\n") as stream:
        json.dump(data, stream, ensure_ascii=False, indent=2)
        stream.write("\n")


def host_binary(build, configuration, framework):
    name = HOSTS[framework][0]
    return build / "benchmarks" / "competitors" / framework / configuration / f"gui_components_{name}.exe"


def load_rgb_protocol():
    pilot = json.loads(RGB_PROTOCOL.read_text(encoding="utf-8"))
    expected = dict(schema_version=1, case_id="r4-offscreen-rgb-pilot-v1", base_case_id=contract.CASE,
                    baseline_commit="8a0b4aa88a4b25d61f8b60f34ad90e53f3813d6b",
                    execution_mode=RGB_PILOT, frame_height=FRAME_HEIGHT, rgb_timeout_ms=5000,
                    process_timeout_s=150, capture_cycle=0, statistics=["min", "median", "max"],
                    ranking_allowed=False, window_presented=False)
    if not contract.same_typed(pilot, expected):
        raise ValueError("R4 offscreen pilot protocol differs")
    return pilot


def validate_rgb_sample(row, protocol, pilot):
    render = row.get("render_readback_ms")
    total = row.get("request_to_rgb_ms")
    observed = row["observed_ms"]
    if (not contract.finite(render) or not contract.finite(total)
            or not 0 < render <= pilot["rgb_timeout_ms"]
            or observed + render > total + 1e-7
            or total > protocol["request_timeout_ms"] + pilot["rgb_timeout_ms"]):
        raise ValueError("R4 invalid RGB timing interval")
    proof = row.get("rgb_proof")
    width = row["observation"]["width"]
    destroyed = row["operation"] == "destroy"
    if not isinstance(proof, dict):
        raise ValueError("R4 missing RGB proof")
    expected = dict(width=width, height=pilot["frame_height"], bytes=width * pilot["frame_height"] * 3,
                    canvas=list(CANVAS), first_card=list(CANVAS if destroyed else CARD))
    if any(not contract.same_typed(proof.get(key), value) for key, value in expected.items()):
        raise ValueError("R4 invalid RGB proof")
    ink = proof.get("first_card_ink")
    max_ink = (protocol["grid"]["cell_height"] - 2 * TEXT_INSET_Y) * 2 * TEXT_HALF_WIDTH
    minimum, maximum = (0, 0) if destroyed else (20, max_ink)
    if not contract.integer(ink, minimum) or ink > maximum:
        raise ValueError("R4 invalid rendered text proof")


def load_resource_protocol():
    spec = json.loads(RESOURCE_PROTOCOL.read_text(encoding="utf-8"))
    expected = dict(schema_version=1, case_id="r4-win32-process-resources-v1", base_case_id="r4-offscreen-rgb-pilot-v1",
                    baseline_commit="14557074360d1a9c5352ada0123941eef7ba3a5f", platform="Windows",
                    cpu_api="GetProcessTimes", memory_api="K32GetProcessMemoryInfo", cpu_unit="100ns", memory_unit="bytes",
                    sampling_boundary="before-request-and-after-rgb-return", statistics=["min", "median", "max"],
                    exclude_warmup=True, ranking_allowed=False)
    if not contract.same_typed(spec, expected):
        raise ValueError("R4 process resource protocol differs")
    return spec


def validate_process_resources(samples):
    previous = None
    for row in samples:
        data = row.get("process_resources")
        if not isinstance(data, dict):
            raise ValueError("R4 missing process resources")
        before, after = data.get("before"), data.get("after")
        for snapshot in (before, after):
            if not isinstance(snapshot, dict) or any(not contract.integer(snapshot.get(key)) for key in (
                    "kernel_100ns", "user_100ns", "private_bytes", "working_set_bytes")):
                raise ValueError("R4 invalid process resource snapshot")
        for key in ("kernel_100ns", "user_100ns"):
            if after[key] < before[key] or (previous is not None and before[key] < previous[key]):
                raise ValueError("R4 process CPU counters decreased")
        expected = sum(after[key] - before[key] for key in ("kernel_100ns", "user_100ns")) / 10000
        cpu = data.get("cpu_ms")
        if not contract.finite(cpu) or cpu < 0 or abs(cpu - expected) > 1e-9:
            raise ValueError("R4 process CPU delta differs")
        previous = after


def resource_values(row):
    data = row["process_resources"]
    return dict(process_cpu_ms=data["cpu_ms"], private_before_bytes=data["before"]["private_bytes"],
                private_after_bytes=data["after"]["private_bytes"],
                working_set_before_bytes=data["before"]["working_set_bytes"],
                working_set_after_bytes=data["after"]["working_set_bytes"])


def load_gpu_protocol():
    spec = json.loads(GPU_PROTOCOL.read_text(encoding="utf-8"))
    expected = dict(schema_version=1, case_id="r4-opengl-time-elapsed-v1", base_case_id="r4-offscreen-rgb-pilot-v1",
                    baseline_commit="382f07f24e353e06101eb1625e356b8e6e901b87", query_target="GL_TIME_ELAPSED",
                    scope="renderer-submission-after-framebuffer-clear-before-readback", result_unit="nanoseconds",
                    result_collection="GL_QUERY_RESULT-after-rgb-readback", software_status="software-renderer",
                    unsupported_status="timer-query-unavailable", statistics=["min", "median", "max"],
                    exclude_warmup=True, ranking_allowed=False)
    if not contract.same_typed(spec, expected):
        raise ValueError("R4 GPU timer protocol differs")
    return spec


def validate_gpu_samples(samples, framework):
    capability = None
    for row in samples:
        data = row.get("gpu_timing")
        if not isinstance(data, dict) or any(key not in data for key in ("elapsed_ns", "elapsed_ms")):
            raise ValueError("R4 missing GPU timing")
        status, bits = data.get("status"), data.get("counter_bits")
        ns, ms = data.get("elapsed_ns"), data.get("elapsed_ms")
        identity = {key: data.get(key) for key in ("status", "counter_bits", "gl_vendor", "gl_renderer", "gl_version")}
        if capability is not None and identity != capability:
            raise ValueError("R4 GPU capability changed between requests")
        capability = identity
        software = framework in ("qt-quick", "slint")
        if not contract.integer(bits) or bits > 64:
            raise ValueError("R4 invalid GPU counter width")
        for key in ("gl_vendor", "gl_renderer", "gl_version"):
            if not isinstance(data.get(key), str) or bool(data[key]) != (not software):
                raise ValueError("R4 invalid OpenGL device identity")
        if software:
            if status != "software-renderer":
                raise ValueError("R4 software renderer GPU status differs")
        elif status not in ("measured", "timer-query-unavailable"):
            raise ValueError("R4 OpenGL GPU status differs")
        if status == "measured":
            if (not 1 <= bits <= 64 or not contract.integer(ns) or ns >= 1 << bits
                    or not contract.finite(ms) or ms < 0 or abs(ms - ns / 1000000) > 1e-9):
                raise ValueError("R4 invalid GPU elapsed result")
        elif ns is not None or ms is not None or bits != 0:
            raise ValueError("R4 unsupported GPU timer must preserve null values")
    return capability


def load_work_protocol():
    spec = json.loads(WORK_PROTOCOL.read_text(encoding="utf-8"))
    expected = dict(schema_version=1, case_id="r4-opengl-backend-work-v1", base_case_id="r4-offscreen-rgb-pilot-v1",
                    baseline_commit="279073147deee87098b01b537abc6ae8bd8224b6",
                    scope="pinned-renderer-calls-from-request-through-rgb-return", draw_api="glDrawElements",
                    texture_apis=["glTexImage2D", "glTexSubImage2D"],
                    texture_payload="nonnull-client-RGBA-UNSIGNED_BYTE-width-times-height-times-4",
                    software_status="software-renderer", statistics=["min", "median", "max"],
                    exclude_warmup=True, ranking_allowed=False)
    if not contract.same_typed(spec, expected):
        raise ValueError("R4 renderer work protocol differs")
    return spec


def validate_renderer_work(samples, framework):
    software = framework in ("qt-quick", "slint")
    status = "software-renderer" if software else "measured"
    for row in samples:
        data = row.get("renderer_work")
        if not isinstance(data, dict) or data.get("status") != status or any(key not in data for key in WORK_FIELDS):
            raise ValueError("R4 renderer work identity or counters missing")
        if software:
            if any(data[key] is not None for key in WORK_FIELDS):
                raise ValueError("R4 software renderer work must preserve null values")
            continue
        if any(not contract.integer(data[key]) for key in WORK_FIELDS):
            raise ValueError("R4 invalid renderer work counters")
        if (data["submitted_indices"] and not data["draw_calls"]
                or data["texture_upload_bytes"] and not data["texture_upload_calls"]
                or data["texture_upload_bytes"] % 4):
            raise ValueError("R4 renderer work counter relationship differs")
        if row["operation"] != "destroy" and data["draw_calls"] == 0:
            raise ValueError("R4 live grid submitted no draw calls")


def pilot_statistics(samples, fields=TIMING_FIELDS):
    stats = {}
    for operation in contract.OPERATIONS:
        measured = [row for row in samples if row["operation"] == operation and not row["warmup"]]
        if not measured:
            raise ValueError("R4 missing measured requests")
        stats[operation] = {}
        for field in fields:
            values = [row[field] for row in measured]
            stats[operation][field] = dict(n=len(values), min=min(values),
                                           median=statistics.median(values), max=max(values))
    return stats


def load_replicate_protocol():
    spec = json.loads(REPLICATE_PROTOCOL.read_text(encoding="utf-8"))
    expected = dict(schema_version=1, case_id="r4-offscreen-replicates-v1", base_case_id="r4-offscreen-rgb-pilot-v1",
                    baseline_commit="2d538dbdd28d4c9f4271cbc6e1c87b7f82e0b8bb", process_rounds=3,
                    per_process_warmup_cycles=1, per_process_sample_cycles=2,
                    order="rotate-frameworks-and-reverse-counts-by-round", process_statistic="median",
                    replicate_statistics=["min", "median", "max"], ranking_allowed=False)
    if not contract.same_typed(spec, expected):
        raise ValueError("R4 offscreen replicate protocol differs")
    return spec


def replicate_plan(protocol, spec):
    task = {**protocol["pilot"], "process_rounds": spec["process_rounds"]}
    return contract.plan({**protocol, "pilot": task}, pilot=True)["jobs"]


def replicate_statistics(jobs, protocol, spec):
    identities = [(job["framework"], job["count"], job["round"]) for job in jobs]
    expected = [(job["framework"], job["count"], job["round"]) for job in replicate_plan(protocol, spec)]
    if (len(identities) != len(expected) or set(identities) != set(expected)
            or any(job["status"] != "passed" or not contract.integer(job["round"], 1) for job in jobs)):
        raise ValueError("R4 missing, duplicate, or failed replicate process")
    result = []
    for framework in HOSTS:
        for count in protocol["counts"]:
            selected = sorted((job for job in jobs if job["framework"] == framework and job["count"] == count),
                              key=lambda job: job["round"])
            for key in ("variant", "render_backend", "executable_sha256", "gpu_capability", "renderer_work_status"):
                if any(job[key] != selected[0][key] for job in selected):
                    raise ValueError(f"R4 replicate identity changed: {key}")
            for group, fields in (("statistics", TIMING_FIELDS), ("resource_statistics", RESOURCE_FIELDS),
                                  ("gpu_statistics", ("gpu_render_ms",)), ("renderer_work_statistics", WORK_FIELDS)):
                if any((job[group] is None) != (selected[0][group] is None) for job in selected):
                    raise ValueError("R4 replicate metric availability changed")
                if selected[0][group] is None:
                    continue
                for operation in contract.OPERATIONS:
                    for field in fields:
                        stats = [job[group][operation][field] for job in selected]
                        if any(stat["n"] != spec["per_process_sample_cycles"]
                               or not contract.finite(stat["median"]) or stat["median"] < 0 for stat in stats):
                            raise ValueError("R4 invalid per-process replicate statistic")
                        values = [stat["median"] for stat in stats]
                        result.append(dict(framework=framework, count=count, operation=operation, metric=field,
                                           n=len(values), process_medians=values, min=min(values),
                                           median=statistics.median(values), max=max(values)))
    return result


def inspect_frame(pixels, width, spec, columns):
    """Check the grid's visible edges and that every fully visible card paints text."""
    stride = width * 3
    padding, gap, height = (spec[key] for key in ("padding", "gap", "cell_height"))
    cell_width = (width - 2 * padding - (columns - 1) * gap) // columns
    background = CANVAS * width
    grid_row = CANVAS * padding + (CANVAS * gap).join([CARD * cell_width] * columns) + CANVAS * padding
    pitch = height + gap
    for y in range(FRAME_HEIGHT):
        _, in_row = divmod(y - padding, pitch)
        if y < padding or in_row >= height:
            expected = background
        elif in_row in (0, 1, height - 2, height - 1) or y == FRAME_HEIGHT - 1:
            expected = grid_row
        else:
            continue
        if pixels[y * stride:(y + 1) * stride] != expected:
            raise ValueError(f"R4 rendered grid/background differs at scanline {y}")

    text_cards = 0
    for y in range(padding, FRAME_HEIGHT - height + 1, pitch):
        for column in range(columns):
            x = padding + column * (cell_width + gap)
            center = x + cell_width // 2
            left, right = center - TEXT_HALF_WIDTH, center + TEXT_HALF_WIDTH
            text = bytearray()
            for row in range(y + TEXT_INSET_Y, y + height - TEXT_INSET_Y):
                text.extend(pixels[row * stride + left * 3:row * stride + right * 3])
            light = sum(r >= 180 and g >= 180 and b >= 180 for r, g, b in zip(text[::3], text[1::3], text[2::3]))
            if light < 20:
                raise ValueError(f"R4 missing rendered text in card at ({x}, {y})")
            text_cards += 1
    return text_cards


def state_pixel_change(before, after, width, spec, *, text_half_width=TEXT_HALF_WIDTH):
    padding, gap, height = (spec[key] for key in ("padding", "gap", "cell_height"))
    cell_width = (width - 2 * padding - (spec["narrow_columns"] - 1) * gap) // spec["narrow_columns"]
    stride = width * 3
    center = padding + cell_width // 2
    changes = 0
    for y in range(FRAME_HEIGHT):
        start = y * stride
        end = start + stride
        if not padding + TEXT_INSET_Y <= y < padding + height - TEXT_INSET_Y:
            if before[start:end] != after[start:end]:
                raise ValueError("R4 state update changed pixels outside the card 0 text region")
            continue
        left = start + (center - text_half_width) * 3
        right = start + (center + text_half_width) * 3
        if before[start:left] != after[start:left] or before[right:end] != after[right:end]:
            raise ValueError("R4 state update changed pixels outside the card 0 text region")
        for i in range(left, right, 3):
            old, new = before[i:i + 3], after[i:i + 3]
            if old != new and (min(old) >= 180 or min(new) >= 180):
                changes += 1
    if changes < 20:
        raise ValueError("R4 updated card has no rendered text change")
    return changes


def check_frames(directory, protocol, *, text_half_width=TEXT_HALF_WIDTH):
    spec = protocol["grid"]
    images = {}
    readback = {}
    for operation in contract.OPERATIONS:
        raw = directory / f"{operation}.ppm"
        width, height, pixels = read_rgb(raw)
        png = raw.with_suffix(".png")
        write_png(png, width, height, pixels)
        expected_width = spec["wide_width"] if operation == "create" else spec["narrow_width"]
        if (width, height) != (expected_width, FRAME_HEIGHT):
            raise ValueError(f"R4 {operation} frame size differs")
        if operation == "destroy":
            if pixels != CANVAS * (width * height):
                raise ValueError("R4 destroyed grid remains in rendered frame")
            text_cards = 0
        else:
            columns = spec["wide_columns"] if operation == "create" else spec["narrow_columns"]
            text_cards = inspect_frame(pixels, width, spec, columns)
        images[operation] = dict(path=f"frames/{png.name}", sha256=runner.sha256(png),
                                 ppm_sha256=runner.sha256(raw), width=width, height=height,
                                 cards_with_visible_text=text_cards)
        if operation in ("narrow_layout", "state_update"):
            readback[operation] = pixels
    changed = state_pixel_change(readback["narrow_layout"], readback["state_update"], spec["narrow_width"], spec,
                                 text_half_width=text_half_width)
    return images, changed


def validate_window_preview(data, framework, count, protocol, *, require_timing=False, require_input_timing=False):
    contract.validate_trace(data, framework, count, protocol=protocol, preview=True)
    _, variant = HOSTS[framework]
    if (data.get("execution_mode") != "window-preview" or data.get("window_presented") is not True
            or data.get("variant") != variant or data.get("render_backend") != BACKENDS[framework]
            or data.get("presentation_path") != "win32-stretch-dibits"
            or data.get("preview_input_source") != "win32-window-message-queue"):
        raise ValueError("R4 visible preview identity differs")
    stages = data.get("preview_stages")
    if not isinstance(stages, list) or len(stages) != len(contract.OPERATIONS):
        raise ValueError("R4 visible preview stages missing")
    timed = "preview_timing_protocol_id" in data
    timing_protocol = data.get("preview_timing_protocol_id")
    includes_input = timing_protocol == PREVIEW_GDI_PROTOCOLS[1]
    if (require_timing or timed) and (timing_protocol not in PREVIEW_GDI_PROTOCOLS
                                     or "display_scanout_ms" not in data or data["display_scanout_ms"] is not None):
        raise ValueError("R4 visible preview GDI timing identity differs")
    if require_input_timing and not includes_input:
        raise ValueError("R4 visible preview input timing is required")
    previous = 0
    for operation, stage in zip(contract.OPERATIONS, stages):
        actions = PREVIEW_ADVANCE_ACTIONS
        if operation == "destroy":
            actions += ("escape", "close")
        if (not isinstance(stage, dict) or stage.get("operation") != operation
                or stage.get("gdi_paint_completed") is not True or stage.get("action") not in actions):
            raise ValueError(f"R4 visible preview evidence differs at {operation}")
        if timed:
            keys = ("request", "rgb_ready", "gdi_complete")
            expected_keys = {*keys, "advance_accepted"} if includes_input else set(keys)
            marks = stage.get("phase_ns")
            if (stage.get("source_rgb_verified") is not True or not isinstance(marks, dict)
                    or marks.keys() != expected_keys or any(type(marks[key]) is not int for key in keys)
                    or not previous <= marks["request"] <= marks["rgb_ready"] <= marks["gdi_complete"]):
                raise ValueError(f"R4 visible preview GDI timing differs at {operation}")
            previous = marks["gdi_complete"]
            if includes_input:
                accepted = marks["advance_accepted"]
                if stage["action"] in PREVIEW_ADVANCE_ACTIONS:
                    if type(accepted) is not int or accepted < previous:
                        raise ValueError(f"R4 visible preview input timing differs at {operation}")
                    previous = accepted
                elif accepted is not None:
                    raise ValueError(f"R4 visible preview close recorded an advance at {operation}")


def check_job(build, configuration, output, framework, count, protocol, source, mode, pilot=None, round_index=None):
    name, variant = HOSTS[framework]
    binary = host_binary(build, configuration, framework)
    directory = output / name / str(count)
    if round_index is not None:
        directory = output / f"round-{round_index}" / name / str(count)
    receipt_path = directory / "process.json"
    frames = mode != "headless-correctness"
    preview_check = mode == "win32-preview-correctness"
    arguments = [str(binary), str(count)]
    if frames:
        flag = "--preview-check" if preview_check else "--offscreen-pilot" if pilot else "--capture"
        arguments.extend([flag, str(directory / "frames")])
    status = runner.main([
        "--id", f"r4-{mode}-{name}-{count}" + (f"-round-{round_index}" if round_index is not None else ""),
        "--framework", framework,
        "--workload", f"r4-{mode}", "--configuration", configuration,
        "--timeout", str(pilot["process_timeout_s"] if pilot else 45),
        "--output", str(receipt_path), "--", *arguments,
    ])
    receipt = json.loads(receipt_path.read_text(encoding="utf-8"))
    result = dict(framework=framework, count=count, variant=variant, status="failed",
                  verified_observations=0, receipt=str(receipt_path.relative_to(output).as_posix()),
                  receipt_sha256=runner.sha256(receipt_path),
                  executable_sha256=receipt["executable"]["sha256"])
    if round_index is not None:
        result["round"] = round_index
    try:
        if status or receipt["status"] != "passed":
            raise ValueError(receipt["failure"] or receipt["stderr"].strip() or "native host failed")
        if receipt["source_sha256"] != source:
            raise ValueError("R4 source changed between headless jobs")
        data = json.loads(receipt["stdout"])
        if (not isinstance(data, dict) or data.get("execution_mode") != mode
                or data.get("window_presented") is not False
                or data.get("variant") != variant
                or data.get("render_backend") != (BACKENDS[framework] if frames else None)
                or data.get("presentation_path") != ("win32-stretch-dibits" if preview_check else None)):
            raise ValueError("R4 execution mode or adapter identity differs")
        samples = contract.validate_trace(data, framework, count, pilot=True, protocol=protocol)
        if preview_check and (data.get("preview_input_source") != "posted-win32-messages"
                              or data.get("preview_input_checks") != PREVIEW_INPUT_CHECKS):
            raise ValueError("R4 hidden preview input checks missing or invalid")
        if pilot:
            if data.get("offscreen_protocol_id") != pilot["case_id"]:
                raise ValueError("R4 offscreen pilot identity differs")
            for row in samples:
                validate_rgb_sample(row, protocol, pilot)
            if data.get("resource_protocol_id") != "r4-win32-process-resources-v1":
                raise ValueError("R4 process resource identity differs")
            validate_process_resources(samples)
            if data.get("gpu_protocol_id") != "r4-opengl-time-elapsed-v1":
                raise ValueError("R4 GPU timer identity differs")
            gpu_capability = validate_gpu_samples(samples, framework)
            if data.get("renderer_work_protocol_id") != "r4-opengl-backend-work-v1":
                raise ValueError("R4 renderer work protocol identity differs")
            validate_renderer_work(samples, framework)
        if frames:
            images, changed = check_frames(directory / "frames", protocol)
            result.update(images=images, updated_card_changed_pixels=changed,
                          render_backend=BACKENDS[framework])
        if preview_check:
            result.update(presentation_path=data["presentation_path"], preview_input_source=data["preview_input_source"],
                          preview_input_checks=data["preview_input_checks"])
        if pilot:
            gpu_rows = [{**row, "gpu_render_ms": row["gpu_timing"]["elapsed_ms"]} for row in samples
                        if row["gpu_timing"]["status"] == "measured"]
            work_rows = [{**row, **{key: row["renderer_work"][key] for key in WORK_FIELDS}} for row in samples
                         if row["renderer_work"]["status"] == "measured"]
            result.update(statistics=pilot_statistics(samples),
                          resource_statistics=pilot_statistics([{**row, **resource_values(row)} for row in samples], RESOURCE_FIELDS),
                          gpu_capability=gpu_capability,
                          gpu_statistics=pilot_statistics(gpu_rows, ("gpu_render_ms",)) if gpu_rows else None,
                          verified_gpu_queries=len(gpu_rows), measured_gpu_queries=sum(not row["warmup"] for row in gpu_rows),
                          renderer_work_status=samples[0]["renderer_work"]["status"],
                          renderer_work_statistics=pilot_statistics(work_rows, WORK_FIELDS) if work_rows else None,
                          verified_work_samples=len(work_rows), measured_work_samples=sum(not row["warmup"] for row in work_rows),
                          measured_requests=sum(not row["warmup"] for row in samples),
                          warmup_requests=sum(row["warmup"] for row in samples))
        result.update(status="passed", verified_observations=len(samples))
    except (ValueError, KeyError, TypeError, OSError) as error:
        result["failure"] = str(error)
    write_json(directory / "evidence.json", result)
    return result


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build", type=Path, required=True)
    parser.add_argument("--configuration", default="Release")
    parser.add_argument("--qt-prefix", type=Path, required=True)
    parser.add_argument("--output", type=Path, help="verification directory or optional --preview receipt JSON")
    parser.add_argument("--unique-run", action="store_true")
    parser.add_argument("--count", type=int, help="component count for --preview")
    checks = parser.add_mutually_exclusive_group()
    checks.add_argument("--frames", action="store_true", help="validate four rendered states at count 100")
    checks.add_argument("--preview-check", action="store_true", help="validate the Windows preview paint path in memory")
    checks.add_argument("--preview", choices=HOSTS, help="open the selected Windows preview and wait for the user")
    checks.add_argument("--offscreen-pilot", action="store_true", help="run the registered RGB timing pilot without presenting a window")
    checks.add_argument("--offscreen-replicates", action="store_true", help="repeat the RGB pilot over three fresh-process rounds")
    args = parser.parse_args(argv)
    protocol = contract.load_protocol()
    if args.preview:
        if os.name != "nt" or args.unique_run:
            parser.error("--preview is a Windows interactive mode and does not take --unique-run")
        count = FRAME_COUNT if args.count is None else args.count
        if count not in protocol["counts"]:
            parser.error("--count must be 100, 1000, or 10000")
    elif args.output is None or args.count is not None:
        parser.error("verification needs --output and accepts --count only with --preview")
    pilot = load_rgb_protocol() if args.offscreen_pilot or args.offscreen_replicates else None
    resources = load_resource_protocol() if pilot else None
    gpu = load_gpu_protocol() if pilot else None
    work = load_work_protocol() if pilot else None
    replicates = load_replicate_protocol() if args.offscreen_replicates else None
    if pilot:
        dirty = runner.git(ROOT, "status", "--porcelain", "--", *runner.SOURCE_DIRS, *runner.SOURCE_FILES)
        if dirty is None or dirty:
            parser.error("commit source and fixtures before running the R4 offscreen pilot")

    qt = args.qt_prefix.resolve()
    os.environ["PATH"] = str(qt / "bin") + os.pathsep + os.environ.get("PATH", "")
    os.environ["QT_PLUGIN_PATH"] = str(qt / "plugins")
    os.environ["QML2_IMPORT_PATH"] = str(qt / "qml")
    os.environ["QML_DISABLE_DISK_CACHE"] = "1"
    if args.preview:
        binary = host_binary(args.build.resolve(), args.configuration, args.preview)
        if not binary.is_file():
            parser.error(f"preview executable not found: {binary}")
        if args.output is not None:
            receipt = args.output.resolve()
            status = runner.main([
                "--id", f"r4-window-preview-{args.preview}-{count}", "--framework", args.preview,
                "--workload", "r4-window-preview", "--configuration", args.configuration,
                "--timeout", "300", "--output", str(receipt), "--", str(binary), str(count), "--preview",
            ])
            if status:
                return status
            try:
                record = json.loads(receipt.read_text(encoding="utf-8"))
                validate_window_preview(json.loads(record["stdout"]), args.preview, count, protocol, require_input_timing=True)
            except (ValueError, KeyError, TypeError, OSError) as error:
                print(str(error), file=sys.stderr)
                return 1
            return 0
        return subprocess.run([str(binary), str(count), "--preview"], cwd=ROOT).returncode

    output = args.output.resolve()
    if args.unique_run:
        now = datetime.datetime.now(datetime.timezone.utc).strftime("%Y%m%dT%H%M%SZ")
        output = output / f"{now}-{uuid.uuid4().hex[:8]}"
    output.mkdir(parents=True, exist_ok=False)
    source = runner.source_manifest(ROOT)
    jobs = []
    mode = (RGB_PILOT if pilot else "win32-preview-correctness" if args.preview_check else
            "offscreen-correctness" if args.frames else "headless-correctness")
    planned_jobs = contract.plan(protocol, pilot=True)["jobs"]
    if replicates:
        planned_jobs = replicate_plan(protocol, replicates)
    if args.frames or args.preview_check:
        planned_jobs = [job for job in planned_jobs if job["count"] == FRAME_COUNT]
    for job in planned_jobs:
        jobs.append(check_job(args.build.resolve(), args.configuration, output,
                              job["framework"], job["count"], protocol, source, mode, pilot,
                              job["round"] if replicates else None))
        if runner.source_manifest(ROOT) != source:
            break

    source_changed = runner.source_manifest(ROOT) != source
    uniform_binaries = all(
        len({job["executable_sha256"] for job in jobs
             if job["framework"] == framework and job["status"] == "passed"}) == 1
        for framework in HOSTS
    )
    passed = (not source_changed and uniform_binaries and len(jobs) == len(planned_jobs)
              and all(job["status"] == "passed" for job in jobs))
    across_processes = None
    replicate_failure = None
    if replicates and passed:
        try:
            across_processes = replicate_statistics(jobs, protocol, replicates)
        except (ValueError, KeyError, TypeError) as error:
            passed = False
            replicate_failure = str(error)
    summary = dict(schema_version=1, artifact_kind=f"native-{mode}",
                   status="passed" if passed else "failed", source_changed_during_run=source_changed,
                   uniform_executables=uniform_binaries,
                   protocol_sha256=runner.sha256(ROOT / "fixtures/runtime-components.json"),
                   native_observations_verified=passed, foreground_matrix_verified=False,
                   ranking_allowed=False, processes=len(jobs),
                   verified_observations=sum(job["verified_observations"] for job in jobs), jobs=jobs)
    if replicates:
        summary.update(artifact_kind="native-offscreen-replicates", replicate_protocol_id=replicates["case_id"],
                       replicate_protocol_sha256=runner.sha256(REPLICATE_PROTOCOL), process_rounds=replicates["process_rounds"],
                       replicate_statistics=across_processes, replicate_failure=replicate_failure)
    if args.frames or args.preview_check or pilot:
        summary["verified_frames"] = sum(len(job.get("images", {})) for job in jobs)
    if args.preview_check:
        summary["verified_hidden_input_checks"] = sum(len(job.get("preview_input_checks", [])) for job in jobs)
    if pilot:
        summary.update(offscreen_protocol_sha256=runner.sha256(RGB_PROTOCOL),
                       resource_protocol_id=resources["case_id"], resource_protocol_sha256=runner.sha256(RESOURCE_PROTOCOL),
                       verified_resource_samples=sum(job["verified_observations"] for job in jobs),
                       measured_requests=sum(job.get("measured_requests", 0) for job in jobs),
                       warmup_requests=sum(job.get("warmup_requests", 0) for job in jobs))
        summary.update(gpu_protocol_id=gpu["case_id"], gpu_protocol_sha256=runner.sha256(GPU_PROTOCOL),
                       verified_gpu_queries=sum(job.get("verified_gpu_queries", 0) for job in jobs),
                       measured_gpu_queries=sum(job.get("measured_gpu_queries", 0) for job in jobs),
                       gpu_sample_status_counts={status: sum(job["verified_observations"] for job in jobs
                            if job.get("gpu_capability", {}).get("status") == status)
                            for status in ("measured", "software-renderer", "timer-query-unavailable")})
        summary.update(renderer_work_protocol_id=work["case_id"], renderer_work_protocol_sha256=runner.sha256(WORK_PROTOCOL),
                       verified_work_samples=sum(job.get("verified_work_samples", 0) for job in jobs),
                       measured_work_samples=sum(job.get("measured_work_samples", 0) for job in jobs))
        identity_fields = ("framework", "count", "round") if replicates else ("framework", "count")
        rows = (*identity_fields, "cycle", "operation", "warmup", *TIMING_FIELDS, *RESOURCE_FIELDS,
                "gpu_status", "gpu_render_ms", "renderer_work_status", *WORK_FIELDS)
        with (output / "requests.csv").open("x", encoding="utf-8", newline="") as stream:
            writer = csv.DictWriter(stream, fieldnames=rows)
            writer.writeheader()
            for job in jobs:
                if job["status"] != "passed":
                    continue
                receipt = json.loads((output / job["receipt"]).read_text(encoding="utf-8"))
                for row in json.loads(receipt["stdout"])["samples"]:
                    writer.writerow({**{key: job[key] for key in identity_fields},
                                     **{key: row[key] for key in ("cycle", "operation", "warmup", *TIMING_FIELDS)},
                                     **resource_values(row), "gpu_status": row["gpu_timing"]["status"],
                                     "gpu_render_ms": row["gpu_timing"]["elapsed_ms"],
                                     "renderer_work_status": row["renderer_work"]["status"],
                                     **{key: row["renderer_work"][key] for key in WORK_FIELDS}})
        summary["requests_sha256"] = runner.sha256(output / "requests.csv")
    write_json(output / "summary.json", summary)
    print(json.dumps({"status": summary["status"], "summary": str(output / "summary.json")}))
    return 0 if passed else 1


if __name__ == "__main__":
    raise SystemExit(main())

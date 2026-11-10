"""Verify R4 component observations and optionally validate offscreen frames."""
import argparse
import datetime
import json
import os
from pathlib import Path
import subprocess
import uuid

import run_experiment as runner
import runtime_components as contract
from verify_settings import read_rgb, write_png

ROOT = Path(__file__).resolve().parents[1]
HOSTS = {
    "qt-quick": ("qt", "qml-grid-repeater-no-window"),
    "slint": ("slint", "manual-grid-slint-live-repeaters-memory-platform"),
    "dear-imgui": ("imgui", "manual-grid-imgui-item-submission"),
    "rmlui": ("rmlui", "rcss-flex-wrap-layout-only"),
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


def write_json(path, data):
    with path.open("x", encoding="utf-8", newline="\n") as stream:
        json.dump(data, stream, ensure_ascii=False, indent=2)
        stream.write("\n")


def host_binary(build, configuration, framework):
    name = HOSTS[framework][0]
    return build / "benchmarks" / "competitors" / framework / configuration / f"gui_components_{name}.exe"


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


def state_pixel_change(before, after, width, spec):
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
        left = start + (center - TEXT_HALF_WIDTH) * 3
        right = start + (center + TEXT_HALF_WIDTH) * 3
        if before[start:left] != after[start:left] or before[right:end] != after[right:end]:
            raise ValueError("R4 state update changed pixels outside the card 0 text region")
        for i in range(left, right, 3):
            old, new = before[i:i + 3], after[i:i + 3]
            if old != new and (min(old) >= 180 or min(new) >= 180):
                changes += 1
    if changes < 20:
        raise ValueError("R4 updated card has no rendered text change")
    return changes


def check_frames(directory, protocol):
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
    changed = state_pixel_change(readback["narrow_layout"], readback["state_update"], spec["narrow_width"], spec)
    return images, changed


def check_job(build, configuration, output, framework, count, protocol, source, mode):
    name, variant = HOSTS[framework]
    binary = host_binary(build, configuration, framework)
    directory = output / name / str(count)
    receipt_path = directory / "process.json"
    frames = mode != "headless-correctness"
    preview_check = mode == "win32-preview-correctness"
    arguments = [str(binary), str(count)]
    if frames:
        arguments.extend(["--preview-check" if preview_check else "--capture", str(directory / "frames")])
    status = runner.main([
        "--id", f"r4-{mode}-{name}-{count}", "--framework", framework,
        "--workload", f"r4-{mode}", "--configuration", configuration,
        "--timeout", "45", "--output", str(receipt_path), "--", *arguments,
    ])
    receipt = json.loads(receipt_path.read_text(encoding="utf-8"))
    result = dict(framework=framework, count=count, variant=variant, status="failed",
                  verified_observations=0, receipt=str(receipt_path.relative_to(output).as_posix()),
                  receipt_sha256=runner.sha256(receipt_path),
                  executable_sha256=receipt["executable"]["sha256"])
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
        if frames:
            images, changed = check_frames(directory / "frames", protocol)
            result.update(images=images, updated_card_changed_pixels=changed,
                          render_backend=BACKENDS[framework])
        if preview_check:
            result["presentation_path"] = data["presentation_path"]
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
    parser.add_argument("--output", type=Path)
    parser.add_argument("--unique-run", action="store_true")
    parser.add_argument("--count", type=int, help="component count for --preview")
    checks = parser.add_mutually_exclusive_group()
    checks.add_argument("--frames", action="store_true", help="validate four rendered states at count 100")
    checks.add_argument("--preview-check", action="store_true", help="validate the Windows preview paint path in memory")
    checks.add_argument("--preview", choices=HOSTS, help="open the selected Windows preview and wait for the user")
    args = parser.parse_args(argv)
    protocol = contract.load_protocol()
    if args.preview:
        if os.name != "nt" or args.output is not None or args.unique_run:
            parser.error("--preview is a Windows interactive mode and does not take --output or --unique-run")
        count = FRAME_COUNT if args.count is None else args.count
        if count not in protocol["counts"]:
            parser.error("--count must be 100, 1000, or 10000")
    elif args.output is None or args.count is not None:
        parser.error("verification needs --output and accepts --count only with --preview")

    qt = args.qt_prefix.resolve()
    os.environ["PATH"] = str(qt / "bin") + os.pathsep + os.environ.get("PATH", "")
    os.environ["QT_PLUGIN_PATH"] = str(qt / "plugins")
    os.environ["QML2_IMPORT_PATH"] = str(qt / "qml")
    os.environ["QML_DISABLE_DISK_CACHE"] = "1"
    if args.preview:
        binary = host_binary(args.build.resolve(), args.configuration, args.preview)
        if not binary.is_file():
            parser.error(f"preview executable not found: {binary}")
        return subprocess.run([str(binary), str(count), "--preview"], cwd=ROOT).returncode

    output = args.output.resolve()
    if args.unique_run:
        now = datetime.datetime.now(datetime.timezone.utc).strftime("%Y%m%dT%H%M%SZ")
        output = output / f"{now}-{uuid.uuid4().hex[:8]}"
    output.mkdir(parents=True, exist_ok=False)
    source = runner.source_manifest(ROOT)
    jobs = []
    mode = ("win32-preview-correctness" if args.preview_check else
            "offscreen-correctness" if args.frames else "headless-correctness")
    planned_jobs = contract.plan(protocol, pilot=True)["jobs"]
    if args.frames or args.preview_check:
        planned_jobs = [job for job in planned_jobs if job["count"] == FRAME_COUNT]
    for job in planned_jobs:
        jobs.append(check_job(args.build.resolve(), args.configuration, output,
                              job["framework"], job["count"], protocol, source, mode))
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
    summary = dict(schema_version=1, artifact_kind=f"native-{mode}",
                   status="passed" if passed else "failed", source_changed_during_run=source_changed,
                   uniform_executables=uniform_binaries,
                   protocol_sha256=runner.sha256(ROOT / "fixtures/runtime-components.json"),
                   native_observations_verified=passed, foreground_matrix_verified=False,
                   ranking_allowed=False, processes=len(jobs),
                   verified_observations=sum(job["verified_observations"] for job in jobs), jobs=jobs)
    if args.frames or args.preview_check:
        summary["verified_frames"] = sum(len(job.get("images", {})) for job in jobs)
    write_json(output / "summary.json", summary)
    print(json.dumps({"status": summary["status"], "summary": str(output / "summary.json")}))
    return 0 if passed else 1


if __name__ == "__main__":
    raise SystemExit(main())

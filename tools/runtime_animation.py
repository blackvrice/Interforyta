"""Run or audit the fixed-cadence offscreen ANIM scroll, motion and opacity study."""

import argparse
import csv
from datetime import datetime, timezone
import json
from pathlib import Path
import platform
import shutil
import statistics
import subprocess
import sys

from compare_complexity_diagnostics import capture, read, require, sha, write
import run_experiment as runner
import runtime_component_phases as phases
import runtime_components as contract
import verify_runtime_components as rgb


ROOT = Path(__file__).resolve().parents[1]
FIXTURE = ROOT / "fixtures/runtime-animation.json"
FRAMEWORKS = contract.FRAMEWORKS
STAMP_KEYS = ("due_ns", "started_ns", "applied_ns", "rgb_ns", "verified_ns")
SAMPLE_KEYS = ("frame", *STAMP_KEYS, "first_row", "last_row", "marker_x", "marker_rgb")
METRICS = ("wake_late_ms", "apply_ms", "render_to_rgb_ms", "request_to_rgb_ms", "proof_ms", "rgb_interval_ms")
BACKGROUND = (17, 24, 39)


def registration():
    spec = read(FIXTURE)
    expected = dict(schema_version=1, case_id="anim-offscreen-scroll-motion-v1", logical_rows=[10000, 100000], bounded_rows=11,
                    geometry=dict(width=480, height=900, view_left=16, view_top=16, view_width=320, view_height=400,
                                  row_height=40, marker_y=450, marker_size=24),
                    motion_period_frames=120, period_ns=16_666_667, pacing="absolute-deadlines-serial-no-skip",
                    pilot=dict(warmup=12, measured=60, rounds=1, counts=[10000]),
                    formal=dict(warmup=120, measured=600, rounds=3, counts=[10000, 100000]),
                    window_presented=False, vsync=None, gpu_ms=None, display_ms=None, ranking_allowed=False)
    require(set(spec) == {*expected, "baseline_commit"} and all(contract.same_typed(spec[k], v) for k, v in expected.items())
            and isinstance(spec["baseline_commit"], str) and len(spec["baseline_commit"]) == 40, "ANIM registration differs")
    return spec


def schedule(study):
    for index in range(study["rounds"]):
        counts = study["counts"][::-1] if index % 2 else study["counts"]
        for framework in FRAMEWORKS[index:] + FRAMEWORKS[:index]:
            for count in counts:
                yield dict(round=index + 1, framework=framework, logical_rows=count)


def state_for(count, frame, spec):
    step = frame % spec["motion_period_frames"]
    travel = min(step, spec["motion_period_frames"] - step)
    return count // 2 * spec["geometry"]["row_height"] + 4 * travel, 24 + 2 * travel, 64 + 2 * travel


def row_color(row):
    return 64 + row % 96, 64 + row // 96 % 96, 64 + row // 9216


def marker_color(alpha):
    return tuple((255 * alpha + base * (255 - alpha) + 127) // 255 for base in BACKGROUND)


def check_marker(actual, alpha):
    return (isinstance(actual, (list, tuple)) and len(actual) == 3 and
            all(type(a) is int and abs(a - b) <= 2 for a, b in zip(actual, marker_color(alpha))))


def validated(trace, job, spec, pilot):
    study = spec["pilot" if pilot else "formal"]
    target = job["framework"]
    expected = dict(case_id=spec["case_id"], schema_version=1, framework=target, render_backend=rgb.BACKENDS[target],
                    complete=True, pilot=pilot, logical_rows=job["logical_rows"], bounded_rows=spec["bounded_rows"],
                    period_ns=spec["period_ns"], warmup_frames=study["warmup"], measured_frames=study["measured"],
                    window_presented=False, vsync=None, gpu_ms=None, display_ms=None)
    require(type(trace) is dict and set(trace) == {*expected, "samples"}
            and all(contract.same_typed(trace[key], value) for key, value in expected.items()), "ANIM trace identity differs")
    samples = trace["samples"]
    require(type(samples) is list and len(samples) == study["warmup"] + study["measured"], "ANIM samples missing")
    dims = spec["geometry"]
    prev = 0
    for index, row in enumerate(samples):
        require(type(row) is dict and set(row) == set(SAMPLE_KEYS) and type(row["frame"]) is int and row["frame"] == index,
                "ANIM frame order differs")
        values = [row[key] for key in STAMP_KEYS]
        require(all(contract.integer(value) for value in values) and values == sorted(values)
                and row["due_ns"] == index * spec["period_ns"] and row["started_ns"] >= prev,
                "ANIM pacing or serialized frame times differ")
        prev = row["verified_ns"]
        scroll, marker_x, alpha = state_for(job["logical_rows"], index, spec)
        witness = (scroll // dims["row_height"], (scroll + dims["view_height"] - 1) // dims["row_height"], marker_x)
        actual = tuple(row[key] for key in ("first_row", "last_row", "marker_x"))
        require(all(type(value) is int for value in actual) and actual == witness and check_marker(row["marker_rgb"], alpha),
                "ANIM native scroll, position or opacity witness differs")
    return samples


def check_capture(path, job, index, spec):
    width, height, pixels = rgb.read_rgb(path)
    dims = spec["geometry"]
    require((width, height) == (dims["width"], dims["height"]), "ANIM capture size differs")

    def pixel(x, y):
        offset = (y * width + x) * 3
        return tuple(pixels[offset:offset + 3])

    scroll, marker_x, alpha = state_for(job["logical_rows"], index, spec)
    left, top = dims["view_left"], dims["view_top"]
    active = dims["view_height"]
    witness_x = left + 2
    for row in range(active):
        require(pixel(witness_x, top + row) == row_color((scroll + row) // dims["row_height"]),
                "ANIM capture row colors differ")
    require(all(pixel(x, y) == BACKGROUND for x, y in ((witness_x, top - 1), (witness_x, top + active),
                 (left - 1, top), (left + dims["view_width"], top))), "ANIM capture clipping differs")
    marker_y, marker_size = dims["marker_y"], dims["marker_size"]
    mid = marker_y + marker_size // 2
    require(all(pixel(x, y) == BACKGROUND for x, y in ((marker_x - 1, mid), (marker_x + marker_size, mid),
                 (marker_x, marker_y - 1), (marker_x, marker_y + marker_size))), "ANIM capture marker bounds differ")
    require(all(check_marker(pixel(x, mid), alpha) for x in (marker_x, marker_x + marker_size // 2, marker_x + marker_size - 1)),
            "ANIM capture opacity differs")
    return width, height, pixels


def describe(samples, study, spec):
    measured = samples[study["warmup"]:]
    intervals = []
    for index, row in enumerate(measured):
        expected = row["due_ns"] + spec["period_ns"]
        values = dict(wake_late_ms=(row["started_ns"] - row["due_ns"]) / 1e6,
                      apply_ms=(row["applied_ns"] - row["started_ns"]) / 1e6,
                      render_to_rgb_ms=(row["rgb_ns"] - row["applied_ns"]) / 1e6,
                      request_to_rgb_ms=(row["rgb_ns"] - row["started_ns"]) / 1e6,
                      proof_ms=(row["verified_ns"] - row["rgb_ns"]) / 1e6,
                      rgb_interval_ms=(row["rgb_ns"] - measured[index - 1]["rgb_ns"]) / 1e6 if index else None,
                      start_after_next_due=row["started_ns"] >= expected, rgb_after_next_due=row["rgb_ns"] > expected)
        intervals.append(values)
    return dict(statistics={key: distribution([row[key] for row in intervals if row[key] is not None]) for key in METRICS},
                start_after_next_due=sum(row["start_after_next_due"] for row in intervals),
                rgb_after_next_due=sum(row["rgb_after_next_due"] for row in intervals))


def distribution(values):
    require(values and all(contract.finite(value) and value >= 0 for value in values), "Invalid ANIM observation")
    ordered = sorted(values)
    count = len(ordered)
    return dict(n=count, minimum=ordered[0], maximum=ordered[-1], mean=statistics.mean(ordered),
                sample_stdev=statistics.stdev(ordered) if count > 1 else None,
                **{f"p{q}_ms": ordered[(q * count + 99) // 100 - 1] for q in (50, 95, 99)})


def across_processes(jobs):
    result = []
    for framework in FRAMEWORKS:
        for count in sorted({job["logical_rows"] for job in jobs}):
            rows = [job for job in jobs if job["framework"] == framework and job["logical_rows"] == count]
            metrics = {name: [row["statistics"][name]["p50_ms"] for row in rows] for name in METRICS}
            result.append(dict(framework=framework, logical_rows=count, processes=len(rows),
                               process_p50_medians_ms={name: statistics.median(values) for name, values in metrics.items()},
                               process_p50_ranges_ms={name: [min(values), max(values)] for name, values in metrics.items()},
                               start_after_next_due=[row["start_after_next_due"] for row in rows],
                               rgb_after_next_due=[row["rgb_after_next_due"] for row in rows]))
    return result


def csv_row(job, sample, warmup):
    return {**job, **{key: sample[key] for key in SAMPLE_KEYS if key != "marker_rgb"},
            "warmup": sample["frame"] < warmup, **dict(zip(("marker_r", "marker_g", "marker_b"), sample["marker_rgb"]))}


def write_csv(path, traces, warmup):
    with path.open("x", encoding="utf-8", newline="") as stream:
        writer = csv.DictWriter(stream, fieldnames=tuple(csv_row(*traces[0], warmup)) if traces else
                                ("round", "framework", "logical_rows"), lineterminator="\n")
        writer.writeheader()
        for job, sample in traces:
            writer.writerow(csv_row(job, sample, warmup))


def measure(build, qt, output, work, pilot):
    spec = registration()
    study = spec["pilot" if pilot else "formal"]
    output.mkdir(parents=True)
    work.mkdir(parents=True)
    env = phases.configure_env(qt)
    source = runner.source_manifest(ROOT)
    binaries = {name: rgb.host_binary(build, "Release", name) for name in FRAMEWORKS}
    hashes = {name: runner.sha256(path) for name, path in binaries.items()}
    planned = list(schedule(study))
    write(output / "inputs.json", dict(registration=spec, fixture_sha256=runner.sha256(FIXTURE), pilot=pilot, schedule=planned,
          source_head=runner.git(ROOT, "rev-parse", "HEAD"), source_status=runner.git(ROOT, "status", "--porcelain"),
          source_sha256=source, executable_sha256=hashes, build_configuration="Release", os=platform.platform(),
          execution_started_utc=datetime.now(timezone.utc).isoformat(), qt_prefix=str(qt), qml_disk_cache=False))
    results, traces = [], []
    for job in planned:
        framework, count = job["framework"], job["logical_rows"]
        tag = f"round-{job['round']}-{rgb.HOSTS[framework][0]}-{count}"
        out = output / tag
        out.mkdir()
        frames = work / tag
        binary = binaries[framework]
        evidence = dict(**job, path=tag, status="failed")
        try:
            require(runner.sha256(binary) == hashes[framework], "ANIM executable changed before run")
            args = [binary, "--offscreen-animation", frames, count, *(["--pilot"] if pilot else [])]
            receipt = capture(out, "process", args, ROOT, env, timeout=120)
            evidence["process_sha256"] = runner.sha256(out / "process.json")
            require(receipt["exit_code"] == 0, receipt["stderr"] or "ANIM host failed")
            require(runner.sha256(binary) == hashes[framework] and runner.source_manifest(ROOT) == source,
                    "ANIM source or executable changed during run")
            samples = validated(json.loads(receipt["stdout"]), job, spec, pilot)
            require(samples[-1]["verified_ns"] / 1e6 <= receipt["wall_ms"], "ANIM frame stamps exceed process lifetime")
            images = {}
            for name, index in (("start", study["warmup"]), ("mid", study["warmup"] + study["measured"] // 2)):
                raw = frames / f"{name}.ppm"
                width, height, pixels = check_capture(raw, job, index, spec)
                image = dict(frame=index, ppm_sha256=runner.sha256(raw), width=width, height=height)
                if job["round"] == 1 and count == spec["logical_rows"][0]:
                    png = out / f"{name}.png"
                    rgb.write_png(png, width, height, pixels)
                    image.update(published=png.name, png_sha256=runner.sha256(png))
                images[name] = image
            evidence.update(status="passed", samples=len(samples), images=images, **describe(samples, study, spec))
            traces.extend((job, sample) for sample in samples)
        except (ValueError, KeyError, OSError, TypeError, subprocess.TimeoutExpired) as error:
            evidence["failure"] = str(error)
        write(out / "evidence.json", evidence)
        results.append(evidence)
        print(f"{tag}: {evidence['status']}", flush=True)
        if runner.source_manifest(ROOT) != source:
            break
    complete = len(results) == len(planned) and all(item["status"] == "passed" for item in results)
    write_csv(output / "frames.csv", traces, study["warmup"])
    passed = sum(item["status"] == "passed" for item in results)
    summary = dict(case_id=spec["case_id"], pilot=pilot, complete=complete, process_count=passed,
                   samples=len(traces), measured=passed * study["measured"], warmup=passed * study["warmup"],
                   window_presented=False, ranking_allowed=False, jobs=results,
                   statistics=across_processes(results) if complete else None)
    summary["artifacts"] = {p.relative_to(output).as_posix(): runner.sha256(p) for p in sorted(output.rglob("*")) if p.is_file()}
    write(output / "summary.json", summary)
    return 0 if complete else 1


def audit(output):
    spec = registration()
    manifest, summary = read(output / "inputs.json"), read(output / "summary.json")
    require(summary["complete"] is True and summary["pilot"] is manifest["pilot"]
            and manifest["registration"] == spec and manifest["fixture_sha256"] == runner.sha256(FIXTURE)
            and summary["window_presented"] is summary["ranking_allowed"] is False, "ANIM archive identity differs")
    paths = {p.relative_to(output).as_posix() for p in output.rglob("*") if p.is_file() and p != output / "summary.json"}
    require(paths == set(summary["artifacts"]), "ANIM artifact inventory differs")
    for name, expected in summary["artifacts"].items():
        require(runner.sha256(output / name) == expected, "ANIM artifact hash differs")
    pilot = summary["pilot"]
    study = spec["pilot" if pilot else "formal"]
    planned = list(schedule(study))
    require(manifest["schedule"] == planned and len(summary["jobs"]) == len(planned), "ANIM archived schedule differs")
    traces = []
    for job, saved in zip(planned, summary["jobs"]):
        name = f"round-{job['round']}-{rgb.HOSTS[job['framework']][0]}-{job['logical_rows']}"
        path = output / name
        require(saved["path"] == name and saved["status"] == "passed"
                and {key: saved[key] for key in job} == job and read(path / "evidence.json") == saved,
                "ANIM stored evidence differs")
        receipt = read(path / "process.json")
        require(receipt["exit_code"] == 0 and runner.sha256(path / "process.json") == saved["process_sha256"],
                "ANIM process receipt differs")
        for stream in ("stdout", "stderr"):
            require(sha(receipt[stream].encode(receipt[f"{stream}_encoding"])) == receipt[f"{stream}_bytes_sha256"],
                    "ANIM process stream bytes differ")
        samples = validated(json.loads(receipt["stdout"]), job, spec, pilot)
        require(saved["samples"] == len(samples) and samples[-1]["verified_ns"] / 1e6 <= receipt["wall_ms"],
                "ANIM process frame coverage differs")
        for key, value in describe(samples, study, spec).items():
            require(saved[key] == value, "ANIM per-process statistics differ")
        require(set(saved["images"]) == {"start", "mid"}, "ANIM frame evidence missing")
        for label, image in saved["images"].items():
            index = study["warmup"] + (study["measured"] // 2 if label == "mid" else 0)
            require(image["frame"] == index, "ANIM snapshot sample differs")
            if "published" in image:
                require(image["published"] == f"{label}.png" and runner.sha256(path / image["published"]) == image["png_sha256"],
                        "ANIM snapshot hash differs")
        traces.extend((job, sample) for sample in samples)
    require(summary["statistics"] == across_processes(summary["jobs"]) and
            (summary["process_count"], summary["samples"], summary["warmup"], summary["measured"]) ==
            (len(planned), len(traces), len(planned) * study["warmup"], len(planned) * study["measured"]),
            "ANIM aggregate statistics differ")
    with (output / "frames.csv").open(encoding="utf-8", newline="") as stream:
        rows = list(csv.DictReader(stream))
    require(len(rows) == len(traces), "ANIM CSV frame count differs")
    for entry, (job, sample) in zip(rows, traces):
        require(entry == {key: str(value) for key, value in csv_row(job, sample, study["warmup"]).items()},
                "ANIM CSV values differ")
    return dict(status="passed", processes=len(planned), observations=len(traces),
                measured=summary["measured"], warmup=summary["warmup"])


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", required=True, type=Path)
    parser.add_argument("--build", type=Path)
    parser.add_argument("--qt-prefix", type=Path)
    parser.add_argument("--work", type=Path)
    options = parser.add_mutually_exclusive_group()
    options.add_argument("--pilot", action="store_true")
    options.add_argument("--audit", action="store_true")
    args = parser.parse_args(argv)
    if args.audit:
        print(json.dumps(audit(args.output.resolve())))
        return 0
    if not (args.build and args.qt_prefix and args.work):
        parser.error("Native run requires build, Qt prefix and work directories")
    return measure(args.build.resolve(), args.qt_prefix.resolve(), args.output.resolve(), args.work.resolve(), args.pilot)


if __name__ == "__main__":
    sys.exit(main())

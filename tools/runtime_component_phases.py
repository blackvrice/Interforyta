"""Run or audit named R4 offscreen host intervals and checked RGB observations."""

import argparse
from collections import defaultdict
import csv
import json
import math
import os
from pathlib import Path
import platform
import shutil
import statistics
import subprocess
import sys

from compare_complexity_diagnostics import capture, read, require, sha, write
import run_experiment as runner
import runtime_components as contract
import verify_runtime_components as rgb


ROOT = Path(__file__).resolve().parents[1]
FIXTURE = ROOT / "fixtures/runtime-components-phases.json"
MODE = "offscreen-phases"
STARTUP_MARKS = ("adapter_begin", "adapter_ready", "first_request", "first_rgb", "first_rgb_verified")
REQUEST_MARKS = ("request", "dispatch", "layout_hook", "query", "observe", "render_start",
                 "render_prepared", "draw_returned", "rgb_returned", "rgb_verified")
STARTUP_INTERVALS = {
    "main_to_adapter_begin_ms": (None, "adapter_begin"),
    "adapter_construction_ms": ("adapter_begin", "adapter_ready"),
    "adapter_to_first_request_ms": ("adapter_ready", "first_request"),
    "main_to_first_rgb_ms": (None, "first_rgb"),
    "main_to_first_verified_rgb_ms": (None, "first_rgb_verified"),
}
REQUEST_INTERVALS = {
    "request_dispatch_ms": ("request", "dispatch"),
    "layout_hook_ms": ("dispatch", "layout_hook"),
    "adapter_query_ms": ("layout_hook", "query"),
    "oracle_verify_ms": ("query", "observe"),
    "observation_to_render_ms": ("observe", "render_start"),
    "render_prepare_ms": ("render_start", "render_prepared"),
    "draw_call_ms": ("render_prepared", "draw_returned"),
    "draw_return_to_rgb_ms": ("draw_returned", "rgb_returned"),
    "rgb_proof_ms": ("rgb_returned", "rgb_verified"),
    "request_to_rgb_ms": ("request", "rgb_returned"),
}


def registration():
    spec = read(FIXTURE)
    hooks = {"qt-quick": "deferred-delete-and-grid-force-layout", "slint": None,
             "dear-imgui": None, "rmlui": "context-update-including-style-and-layout"}
    expected = dict(schema_version=1, case_id="r4-offscreen-phases-v1", base_case_id=contract.CASE, process_rounds=3,
                    pilot_count=100, per_process_warmup_cycles=1, per_process_sample_cycles=2,
                    schedule="rotate-frameworks-reverse-counts", clock="steady-clock-ns-since-main-entry",
                    window_presented=False, gpu_query_enabled=False, ranking_allowed=False, observation_hook=hooks,
                    visible_gdi_ms=None, display_scanout_ms=None)
    require(set(spec) == {*expected, "baseline_commit"} and all(contract.same_typed(spec[k], v) for k, v in expected.items())
            and isinstance(spec["baseline_commit"], str) and len(spec["baseline_commit"]) == 40,
            "R4 phase registration differs")
    return spec


def schedule(spec, protocol, pilot):
    frameworks = protocol["frameworks"]
    for index in range(1 if pilot else spec["process_rounds"]):
        frame_order = frameworks[index:] + frameworks[:index]
        counts = [spec["pilot_count"]] if pilot else protocol["counts"][::-1] if index % 2 else protocol["counts"]
        for framework in frame_order:
            for count in counts:
                yield dict(round=index + 1, framework=framework, count=count)


def validate_markers(marks, sequence, nullable=None):
    require(type(marks) is dict and set(marks) == set(sequence), "Unexpected phase markers")
    previous = 0
    for stage in sequence:
        value = marks[stage]
        if stage == nullable:
            require(value is None, f"Unsupported phase must be null: {stage}")
            continue
        require(type(value) is int and value >= previous, f"Invalid or unordered phase marker: {stage}")
        previous = value


def intervals(markers, boundaries):
    values = {}
    for metric, (begin, end) in boundaries.items():
        if metric == "adapter_query_ms" and markers[begin] is None:
            begin = "dispatch"
        first = markers[begin] if begin else 0
        last = markers[end]
        values[metric] = (last - first) / 1e6 if first is not None and last is not None else None
    return values


def validated(data, framework, count, spec, protocol, pilot):
    require(data.get("execution_mode") == MODE and data.get("phase_protocol_id") == spec["case_id"]
            and data.get("render_backend") == rgb.BACKENDS[framework]
            and data.get("variant") == rgb.HOSTS[framework][1] and data.get("window_presented") is False
            and "presentation_path" in data and data["presentation_path"] is None
            and not {"offscreen_protocol_id", "gpu_protocol_id", "resource_protocol_id", "renderer_work_protocol_id"} & data.keys(),
            "Wrong phase host or execution path")
    samples = contract.validate_trace(data, framework, count, pilot=True, protocol=protocol)
    startup = data["startup_phase_ns"]
    validate_markers(startup, STARTUP_MARKS)
    require(startup["adapter_begin"] > 0 and startup["adapter_ready"] > startup["adapter_begin"]
            and startup["first_rgb_verified"] > startup["first_request"], "Startup interval did not advance")
    hook = spec["observation_hook"][framework]
    previous = startup["adapter_ready"]
    for sample in samples:
        marks = sample["phase_ns"]
        validate_markers(marks, REQUEST_MARKS, nullable="layout_hook" if hook is None else None)
        require(marks["request"] >= previous, "Requests overlap or run before adapter setup")
        previous = marks["rgb_verified"]
        require(not {"gpu_timing", "renderer_work", "process_resources"} & sample.keys(),
                "Phase run must disable extra R4 instrumentation")
        rgb.validate_rgb_sample(sample, protocol, pilot)
        for field, begin, end in (("dispatch_ms", "request", "dispatch"), ("observed_ms", "request", "observe"),
                                  ("render_readback_ms", "render_start", "rgb_returned"),
                                  ("request_to_rgb_ms", "request", "rgb_returned")):
            require(contract.finite(sample[field])
                    and math.isclose(sample[field], (marks[end] - marks[begin]) / 1e6, rel_tol=0, abs_tol=0.000002),
                    f"Phase boundary disagrees with R4 elapsed value: {field}")
    first = samples[0]["phase_ns"]
    require((startup["first_request"], startup["first_rgb"], startup["first_rgb_verified"])
            == (first["request"], first["rgb_returned"], first["rgb_verified"]),
            "Startup does not trace the first verified create request")
    return startup, samples


def statistics_for(jobs, spec, protocol):
    process_values = defaultdict(list)
    for job, startup, samples in jobs:
        group = (job["framework"], job["count"])
        for metric, value in intervals(startup, STARTUP_INTERVALS).items():
            process_values[(*group, "startup", metric)].append(value)
        for operation in protocol["operations"]:
            rows = [intervals(row["phase_ns"], REQUEST_INTERVALS) for row in samples
                    if row["operation"] == operation and not row["warmup"]]
            require(len(rows) == spec["per_process_sample_cycles"], "Wrong number of measured cycles")
            for metric in REQUEST_INTERVALS:
                values = [row[metric] for row in rows]
                process_values[(*group, operation, metric)].append(statistics.median(values) if values[0] is not None else None)
    result = []
    for (framework, count, operation, metric), values in sorted(process_values.items()):
        available = [value for value in values if value is not None]
        require(len(available) in (0, len(values)), "Metric support varied across repetitions")
        distribution = dict(n=len(available), minimum=min(available), median=statistics.median(available),
                            maximum=max(available)) if available else None
        result.append(dict(framework=framework, count=count, operation=operation, metric=metric,
                           process_values_ms=values, distribution_ms=distribution))
    return result


def write_requests(path, validated_jobs):
    with path.open("x", encoding="utf-8", newline="") as stream:
        fields = ("round", "framework", "count", "cycle", "operation", "warmup",
                  *(stage + "_ns" for stage in REQUEST_MARKS), *REQUEST_INTERVALS)
        writer = csv.DictWriter(stream, fieldnames=fields, lineterminator="\n")
        writer.writeheader()
        for job, _, samples in validated_jobs:
            identity = {key: job[key] for key in ("round", "framework", "count")}
            for sample in samples:
                marks = sample["phase_ns"]
                writer.writerow({**identity, **{k: sample[k] for k in ("cycle", "operation", "warmup")},
                                 **{f"{k}_ns": v for k, v in marks.items()}, **intervals(marks, REQUEST_INTERVALS)})


def configure_env(qt):
    return {**os.environ, "PATH": str(qt / "bin") + os.pathsep + os.environ["PATH"],
            "QT_PLUGIN_PATH": str(qt / "plugins"), "QML2_IMPORT_PATH": str(qt / "qml"), "QML_DISABLE_DISK_CACHE": "1"}


def measure(build, qt, output, work, *, pilot_only):
    spec, protocol, rgb_pilot = registration(), contract.load_protocol(), rgb.load_rgb_protocol()
    output.mkdir(parents=True)
    work.mkdir(parents=True)
    jobs = list(schedule(spec, protocol, pilot_only))
    source = runner.source_manifest(ROOT)
    binaries = {name: rgb.host_binary(build, "Release", name) for name in contract.FRAMEWORKS}
    fingerprints = {name: runner.sha256(path) for name, path in binaries.items()}
    inputs = dict(registration=spec, phase_fixture_sha256=runner.sha256(FIXTURE),
                  source_head=runner.git(ROOT, "rev-parse", "HEAD"), source_sha256=source,
                  build_directory=str(build), build_configuration="Release", executable_sha256=fingerprints,
                  platform=platform.platform(), python_version=platform.python_version(), window_presented=False,
                  qt_prefix=str(qt), qml_disk_cache=False, planned_jobs=jobs, pilot_only=pilot_only)
    write(output / "inputs.json", inputs)
    env = configure_env(qt)
    results, passed = [], []
    for job in jobs:
        framework, count = job["framework"], job["count"]
        tag = f"round-{job['round']}-{rgb.HOSTS[framework][0]}-{count}"
        directory = output / tag
        directory.mkdir()
        frames = work / tag
        binary = binaries[framework]
        result = dict(**job, path=tag, status="failed", observations=0)
        try:
            require(runner.sha256(binary) == fingerprints[framework], "Executable changed before process")
            run = capture(directory, "process", [binary, count, "--offscreen-phases", frames], ROOT, env,
                          timeout=rgb_pilot["process_timeout_s"])
            result["process_sha256"] = runner.sha256(directory / "process.json")
            require(run["exit_code"] == 0, run["stderr"] or "Phase host failed")
            require(runner.sha256(binary) == fingerprints[framework] and source == runner.source_manifest(ROOT),
                    "Source or executable changed during execution")
            startup, samples = validated(json.loads(run["stdout"]), framework, count, spec, protocol, rgb_pilot)
            require(startup["first_rgb_verified"] / 1e6 <= run["wall_ms"], "Startup marker exceeds process duration")
            images, changed = rgb.check_frames(frames, protocol)
            for image in images.values():
                image.pop("path")
            if job["round"] == 1 and count == spec["pilot_count"]:
                shutil.copyfile(frames / "state_update.png", directory / "state_update.png")
                images["state_update"]["published_path"] = "state_update.png"
            result.update(status="passed", observations=len(samples), startup=intervals(startup, STARTUP_INTERVALS),
                          changed_state_pixels=changed, images=images)
            passed.append((job, startup, samples))
        except (ValueError, KeyError, OSError, TypeError, subprocess.TimeoutExpired) as error:
            result["failure"] = str(error)
        write(directory / "evidence.json", result)
        results.append(result)
        print(f"{tag}: {result['status']}", flush=True)
        if source != runner.source_manifest(ROOT):
            break
    complete = len(passed) == len(jobs) and source == runner.source_manifest(ROOT)
    write_requests(output / "requests.csv", passed)
    summary = dict(case_id=spec["case_id"], pilot_only=pilot_only, complete=complete, window_presented=False,
                   ranking_allowed=False, visible_gdi_ms=None, display_scanout_ms=None, jobs=results,
                   observation_hook=spec["observation_hook"],
                   verified_processes=len(passed), verified_requests=sum(len(rows) for _, _, rows in passed),
                   measured_requests=sum(not r["warmup"] for _, _, rows in passed for r in rows),
                   warmup_requests=sum(r["warmup"] for _, _, rows in passed for r in rows),
                   statistics=statistics_for(passed, spec, protocol) if complete else None)
    summary["artifacts"] = {p.relative_to(output).as_posix(): runner.sha256(p)
                            for p in sorted(output.rglob("*")) if p.is_file()}
    write(output / "summary.json", summary)
    return 0 if complete else 1


def audit(output):
    spec, protocol, pilot = registration(), contract.load_protocol(), rgb.load_rgb_protocol()
    summary, inputs = read(output / "summary.json"), read(output / "inputs.json")
    require(summary["complete"] and inputs["registration"] == spec and inputs["phase_fixture_sha256"] == runner.sha256(FIXTURE)
            and summary["pilot_only"] == inputs["pilot_only"] and summary["window_presented"] is False
            and summary["ranking_allowed"] is False and summary["visible_gdi_ms"] is summary["display_scanout_ms"] is None,
            "Phase archive identity differs")
    files = {p.relative_to(output).as_posix() for p in output.rglob("*") if p.is_file() and p != output / "summary.json"}
    require(files == set(summary["artifacts"]), "Phase artifact inventory differs")
    for name, digest in summary["artifacts"].items():
        file = output / name
        require(file.resolve().is_relative_to(output) and runner.sha256(file) == digest, "Phase artifact changed")
    expected = list(schedule(spec, protocol, inputs["pilot_only"]))
    require(inputs["planned_jobs"] == expected and len(summary["jobs"]) == len(expected), "Incomplete phase schedule")
    jobs = []
    for job, evidence in zip(expected, summary["jobs"]):
        framework, count = job["framework"], job["count"]
        tag = f"round-{job['round']}-{rgb.HOSTS[framework][0]}-{count}"
        require(evidence["status"] == "passed" and evidence["path"] == tag
                and {key: evidence[key] for key in job} == job and read(output / tag / "evidence.json") == evidence,
                "Incorrect phase observation identity")
        directory = output / tag
        receipt_path = directory / "process.json"
        receipt = read(receipt_path)
        require(receipt["exit_code"] == 0 and runner.sha256(receipt_path) == evidence["process_sha256"],
                "Phase process receipt differs")
        for key in ("stdout", "stderr"):
            require(sha(receipt[key].encode(receipt[f"{key}_encoding"])) == receipt[f"{key}_bytes_sha256"],
                    "Phase process bytes differ")
        startup, rows = validated(json.loads(receipt["stdout"]), framework, count, spec, protocol, pilot)
        require(len(rows) == evidence["observations"] and evidence["startup"] == intervals(startup, STARTUP_INTERVALS)
                and startup["first_rgb_verified"] / 1e6 <= receipt["wall_ms"], "Phase startup or observation count differs")
        require(set(evidence["images"]) == set(protocol["operations"]) and evidence["changed_state_pixels"] >= 20,
                "Phase frame evidence is incomplete")
        for image in evidence["images"].values():
            if "published_path" in image:
                require(image["published_path"] == "state_update.png"
                        and runner.sha256(directory / "state_update.png") == image["sha256"], "Phase frame image differs")
        jobs.append((job, startup, rows))
    require(summary["statistics"] == statistics_for(jobs, spec, protocol), "Phase statistics differ")
    verified = sum(len(rows) for _, _, rows in jobs)
    measured = sum(not row["warmup"] for _, _, rows in jobs for row in rows)
    require((len(jobs), verified, measured, verified - measured) == tuple(summary[key] for key in
            ("verified_processes", "verified_requests", "measured_requests", "warmup_requests")),
            "Phase sample coverage differs")
    request_path = output / "requests.csv"
    with request_path.open(encoding="utf-8", newline="") as stream:
        received = list(csv.DictReader(stream))
    require(len(received) == verified, "Phase CSV count differs")
    for csv_row, (job, row) in zip(received, ((job, row) for job, _, rows in jobs for row in rows)):
        marks = row["phase_ns"]
        expected_row = {**job, **{k: row[k] for k in ("cycle", "operation", "warmup")},
                        **{f"{key}_ns": value for key, value in marks.items()}, **intervals(marks, REQUEST_INTERVALS)}
        require(csv_row == {key: str(value) if value is not None else "" for key, value in expected_row.items()},
                "Phase CSV values differ")
    return dict(status="passed", processes=len(jobs), observations=verified, measured=measured,
                warmup=verified - measured, statistics=len(summary["statistics"]))


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", required=True, type=Path)
    parser.add_argument("--build", type=Path)
    parser.add_argument("--qt-prefix", type=Path)
    parser.add_argument("--work", type=Path)
    flags = parser.add_mutually_exclusive_group()
    flags.add_argument("--pilot", action="store_true")
    flags.add_argument("--audit", action="store_true")
    args = parser.parse_args(argv)
    if args.audit:
        print(json.dumps(audit(args.output.resolve())))
        return 0
    if not args.build or not args.qt_prefix or not args.work:
        parser.error("native measurement requires --build, --qt-prefix and --work")
    return measure(args.build.resolve(), args.qt_prefix.resolve(), args.output.resolve(), args.work.resolve(),
                   pilot_only=args.pilot)


if __name__ == "__main__":
    sys.exit(main())

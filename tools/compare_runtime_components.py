"""Verify and compare registered three-round R4 archives without running native hosts."""
import argparse
import csv
import json
from pathlib import Path, PureWindowsPath
import re
import struct
import sys

import run_experiment as runner
import runtime_components as contract
import verify_runtime_components as verify

ROOT = Path(__file__).resolve().parents[1]
FIXTURES = {
    "protocol_sha256": "runtime-components.json",
    "offscreen_protocol_sha256": "runtime-components-offscreen-pilot.json",
    "resource_protocol_sha256": "runtime-components-process-resources.json",
    "gpu_protocol_sha256": "runtime-components-gpu-timing.json",
    "renderer_work_protocol_sha256": "runtime-components-renderer-work.json",
    "replicate_protocol_sha256": "runtime-components-offscreen-replicates.json",
}
CONTEXT = ("dependency", "configuration", "compiler", "os", "environment", "vsync", "frame_cap")


def require(condition, message):
    if not condition:
        raise ValueError(message)


def equal(actual, expected, label):
    require(contract.same_typed(actual, expected), f"R4 archive differs: {label}")


def artifact_file(root, relative):
    """Read only files within an archive, including when it contains links."""
    require(isinstance(relative, str) and relative, "R4 archive path must be a nonempty string")
    require(not Path(relative).is_absolute() and not PureWindowsPath(relative).drive
            and not PureWindowsPath(relative).root, "R4 archive path must be relative")
    path = (root / relative).resolve()
    require(path.is_relative_to(root.resolve()) and path.is_file(), f"R4 archive file missing or outside root: {relative}")
    return path


def read_json(path):
    return json.loads(path.read_text(encoding="utf-8"))


def digest(value):
    return isinstance(value, str) and re.fullmatch(r"[0-9a-f]{64}", value) is not None


def checked_file(root, relative, expected_hash):
    path = artifact_file(root, relative)
    require(digest(expected_hash) and runner.sha256(path) == expected_hash, f"R4 archive SHA-256 mismatch: {relative}")
    return path


def flat_sample(job, row):
    return {**{key: job[key] for key in ("framework", "count", "round")},
            **{key: row[key] for key in ("cycle", "operation", "warmup", *verify.TIMING_FIELDS)},
            **verify.resource_values(row), "gpu_status": row["gpu_timing"]["status"],
            "gpu_render_ms": row["gpu_timing"]["elapsed_ms"],
            "renderer_work_status": row["renderer_work"]["status"],
            **{key: row["renderer_work"][key] for key in verify.WORK_FIELDS}}


def validate_csv(path, expected):
    with path.open(encoding="utf-8", newline="") as stream:
        reader = csv.DictReader(stream)
        equal(reader.fieldnames, list(expected[0]), "CSV columns")
        rows = list(reader)
    require(len(rows) == len(expected), "R4 archive CSV row count differs")
    for number, (actual, row) in enumerate(zip(rows, expected, strict=True), 1):
        # CSV was emitted by DictWriter: preserve integers, empty nulls and bools exactly.
        equal(actual, {key: "" if value is None else str(value) for key, value in row.items()}, f"CSV row {number}")


def load_archive(directory):
    root = directory.resolve()
    summary_path = artifact_file(root, "summary.json")
    summary = read_json(summary_path)
    protocol, spec = contract.load_protocol(), verify.load_replicate_protocol()
    rgb, resources = verify.load_rgb_protocol(), verify.load_resource_protocol()
    gpu, work = verify.load_gpu_protocol(), verify.load_work_protocol()
    for key, expected in dict(schema_version=1, artifact_kind="native-offscreen-replicates", status="passed",
                              source_changed_during_run=False, uniform_executables=True,
                              native_observations_verified=True, foreground_matrix_verified=False,
                              ranking_allowed=False, process_rounds=spec["process_rounds"], replicate_failure=None,
                              replicate_protocol_id=spec["case_id"], resource_protocol_id=resources["case_id"],
                              gpu_protocol_id=gpu["case_id"], renderer_work_protocol_id=work["case_id"]).items():
        equal(summary[key], expected, key)
    fixture_hashes = {key: runner.sha256(ROOT / "fixtures" / name) for key, name in FIXTURES.items()}
    for key, value in fixture_hashes.items():
        equal(summary[key], value, key)
    jobs = summary["jobs"]
    equal([{key: job[key] for key in ("framework", "count", "round")} for job in jobs],
          [{key: job[key] for key in ("framework", "count", "round")} for job in verify.replicate_plan(protocol, spec)],
          "registered process order")
    records, traces, expected_csv, identities = [], [], [], []
    counts = dict(processes=len(jobs), verified_observations=0, verified_resource_samples=0,
                  measured_requests=0, warmup_requests=0, verified_frames=0,
                  verified_gpu_queries=0, measured_gpu_queries=0, verified_work_samples=0, measured_work_samples=0)
    statuses = {status: 0 for status in ("measured", "software-renderer", "timer-query-unavailable")}
    for job in jobs:
        receipt_path = checked_file(root, job["receipt"], job["receipt_sha256"])
        record = read_json(receipt_path)
        equal(read_json(artifact_file(root, str(receipt_path.parent.relative_to(root) / "evidence.json"))), job, "job evidence")
        for key, expected in dict(schema_version=2, framework=job["framework"], status="passed", exit_code=0,
                                  failure=None, source_changed_during_run=False, executable_changed_during_run=False).items():
            equal(record[key], expected, f"receipt {key}")
        require(isinstance(record["source_commit"], str) and re.fullmatch(r"[0-9a-f]{40}", record["source_commit"]),
                "R4 archive source commit invalid")
        manifest = record["source_sha256"]
        require(isinstance(manifest, dict) and manifest and all(isinstance(k, str) and digest(v) for k, v in manifest.items()),
                "R4 archive source manifest invalid")
        equal(record["fixture_sha256"], {k: v for k, v in manifest.items() if k.startswith("fixtures/")}, "receipt fixtures")
        for key, name in FIXTURES.items():
            equal(manifest[f"fixtures/{name}"], fixture_hashes[key], "source fixture hash")
        if records:
            for key in ("source_commit", "source_sha256"):
                equal(record[key], records[0][key], f"uniform {key}")
        require(digest(job["executable_sha256"]), "R4 archive executable hash invalid")
        equal(record["executable"]["sha256"], job["executable_sha256"], "recorded executable hash")
        trace = json.loads(record["stdout"])
        for key, expected in dict(execution_mode="offscreen-pilot", window_presented=False, presentation_path=None,
                                  variant=job["variant"], render_backend=verify.BACKENDS[job["framework"]],
                                  offscreen_protocol_id=rgb["case_id"], resource_protocol_id=resources["case_id"],
                                  gpu_protocol_id=gpu["case_id"], renderer_work_protocol_id=work["case_id"]).items():
            equal(trace[key], expected, f"trace {key}")
        equal(job["render_backend"], trace["render_backend"], "job backend")
        samples = contract.validate_trace(trace, job["framework"], job["count"], pilot=True, protocol=protocol)
        verify.validate_process_resources(samples)
        capability = verify.validate_gpu_samples(samples, job["framework"])
        verify.validate_renderer_work(samples, job["framework"])
        for row in samples:
            verify.validate_rgb_sample(row, protocol, rgb)
        flat = [flat_sample(job, row) for row in samples]
        gpu_rows = [row for row in flat if row["gpu_status"] == "measured"]
        work_rows = [row for row in flat if row["renderer_work_status"] == "measured"]
        computed = dict(status="passed", verified_observations=len(samples), measured_requests=sum(not row["warmup"] for row in samples),
                        warmup_requests=sum(row["warmup"] for row in samples), statistics=verify.pilot_statistics(flat),
                        resource_statistics=verify.pilot_statistics(flat, verify.RESOURCE_FIELDS), gpu_capability=capability,
                        gpu_statistics=verify.pilot_statistics(gpu_rows, ("gpu_render_ms",)) if gpu_rows else None,
                        renderer_work_status=samples[0]["renderer_work"]["status"],
                        renderer_work_statistics=verify.pilot_statistics(work_rows, verify.WORK_FIELDS) if work_rows else None,
                        verified_gpu_queries=len(gpu_rows), measured_gpu_queries=sum(not row["warmup"] for row in gpu_rows),
                        verified_work_samples=len(work_rows), measured_work_samples=sum(not row["warmup"] for row in work_rows))
        for key, expected in computed.items():
            equal(job[key], expected, f"job {key}")
        equal(set(job["images"]), set(contract.OPERATIONS), "capture operations")
        for operation, frame in job["images"].items():
            relative = str(receipt_path.parent.relative_to(root) / frame["path"])
            path = checked_file(root, relative, frame["sha256"])
            header = path.read_bytes()[:24]
            require(header[:16] == b"\x89PNG\r\n\x1a\n\0\0\0\rIHDR", "R4 capture PNG header invalid")
            expected_width = protocol["grid"]["wide_width" if operation == "create" else "narrow_width"]
            equal(list(struct.unpack(">II", header[16:24])), [expected_width, verify.FRAME_HEIGHT], "PNG dimensions")
            equal([frame["width"], frame["height"]], [expected_width, verify.FRAME_HEIGHT], "capture dimensions")
        for key in counts:
            if key in computed:
                counts[key] += computed[key]
        counts["verified_resource_samples"] += len(samples)
        counts["verified_frames"] += len(job["images"])
        statuses[capability["status"]] += len(samples)
        expected_csv.extend(flat)
        records.append(record)
        traces.append(samples)
        identities.append({**{key: record[key] for key in CONTEXT},
                           **{key: job[key] for key in ("variant", "render_backend", "executable_sha256", "gpu_capability", "renderer_work_status")}})
    for framework in verify.HOSTS:
        selected = [identity for identity, job in zip(identities, jobs, strict=True) if job["framework"] == framework]
        for identity in selected:
            equal(identity, selected[0], f"uniform {framework} identity")
    for key, expected in counts.items():
        equal(summary[key], expected, key)
    equal(summary["gpu_sample_status_counts"], statuses, "GPU status counts")
    equal(summary["replicate_statistics"], verify.replicate_statistics(jobs, protocol, spec), "process-median statistics")
    validate_csv(checked_file(root, "requests.csv", summary["requests_sha256"]), expected_csv)
    hosts = {framework: identities[next(index for index, job in enumerate(jobs) if job["framework"] == framework)]
             for framework in verify.HOSTS}
    return dict(summary=summary, summary_sha256=runner.sha256(summary_path), source_commit=records[0]["source_commit"],
                recorded_hosts=hosts, samples=traces, identities=identities)


def metric_changes(before, after):
    def keyed(rows):
        result = {}
        for row in rows:
            key = tuple(row[name] for name in ("framework", "count", "operation", "metric"))
            require(key not in result, "R4 duplicate comparison metric")
            result[key] = row
        return result
    old, new = keyed(before), keyed(after)
    equal(set(old), set(new), "metric availability")
    changes = []
    for key, first in old.items():
        second = new[key]
        require(contract.finite(first["median"]) and contract.finite(second["median"]), "R4 nonnumeric comparison median")
        changes.append(dict(before=first, after=second, median_delta=second["median"] - first["median"],
                            median_ratio=second["median"] / first["median"] if first["median"] else None))
    return changes


def compare(before, after):
    old, new = before["summary"], after["summary"]
    for key in FIXTURES:
        equal(old[key], new[key], f"comparison {key}")
    matched_observations = matched_frames = 0
    changed_identities = []
    for index, (first, second) in enumerate(zip(old["jobs"], new["jobs"], strict=True)):
        for key in ("framework", "count", "round", "render_backend", "gpu_capability", "renderer_work_status"):
            equal(first[key], second[key], f"comparison {key}")
        for key in CONTEXT:
            equal(before["identities"][index][key], after["identities"][index][key], f"comparison context {key}")
        a, b = before["samples"][index], after["samples"][index]
        equal([row["observation"] for row in a], [row["observation"] for row in b], "native observation parity")
        matched_observations += len(a)
        for operation in contract.OPERATIONS:
            equal(first["images"][operation]["sha256"], second["images"][operation]["sha256"], "PNG byte parity")
            matched_frames += 1
        changed = {key: dict(before=first[key], after=second[key]) for key in ("variant", "executable_sha256") if first[key] != second[key]}
        if changed:
            changed_identities.append({**{key: first[key] for key in ("framework", "count", "round")}, "changes": changed})
    changes = metric_changes(old["replicate_statistics"], new["replicate_statistics"])
    return dict(schema_version=1, artifact_kind="r4-offscreen-archive-comparison", status="passed",
                native_execution_repeated=False, foreground_matrix_verified=False, ranking_allowed=False,
                protocol_sha256={key: old[key] for key in FIXTURES},
                before={key: before[key] for key in ("source_commit", "summary_sha256", "recorded_hosts")},
                after={key: after[key] for key in ("source_commit", "summary_sha256", "recorded_hosts")},
                processes_per_archive=old["processes"], matched_native_observations=matched_observations,
                matched_png_files=matched_frames, changed_identities=changed_identities, metric_count=len(changes), metrics=changes,
                limitations=["Recorded executable and source hashes are checked for consistency; old binaries are not loaded or rerun.",
                             "Capture hashes and dimensions are checked; original pixel/content checks are not rerun.",
                             "Runs were collected at different times; differences do not isolate the effect of a code change.",
                             "Missing metrics stay unavailable; a ratio with a zero baseline is null."])


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--before", required=True, type=Path)
    parser.add_argument("--after", required=True, type=Path)
    parser.add_argument("--output", required=True, type=Path)
    args = parser.parse_args(argv)
    try:
        result = compare(load_archive(args.before), load_archive(args.after))
        verify.write_json(args.output, result)
    except (ValueError, KeyError, TypeError, OSError, struct.error) as error:
        print(f"R4 archive comparison failed: {error}", file=sys.stderr)
        return 1
    print(json.dumps({"status": result["status"], "output": str(args.output), "metrics": result["metric_count"]}))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

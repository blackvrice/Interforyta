"""Run and audit matched R4 observer profiles on the same offscreen hosts."""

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
FIXTURE = ROOT / "fixtures/runtime-components-observer.json"
MODE = "offscreen-observer"
PROFILES = ("none", "resources", "gpu", "work", "all")
FEATURES = {name: {"resources", "gpu", "work"} if name == "all" else set() if name == "none" else {name}
            for name in PROFILES}
GL = {"dear-imgui", "rmlui"}
RESOURCE_NS = ("resources_before_ns", "resources_after_ns")
GL_NS = ("begin_query_ns", "end_query_ns", "read_gl_rgb_ns", "query_result_ns")
WALL = ("dispatch_ms", "observed_ms", "render_readback_ms", "request_to_rgb_ms")


def registration():
    spec = read(FIXTURE)
    expected = dict(schema_version=1, case_id="r4-observer-ablation-v1", counts=[100, 10000], pilot_counts=[100],
                    process_rounds=3, warmup_cycles=3, measured_cycles=8, profiles=list(PROFILES),
                    schedule="rotate-frameworks-reverse-counts-rotate-profiles-by-block",
                    gpu_scope="GL_TIME_ELAPSED after framebuffer clear and before RGB readback",
                    query_result_scope="blocking GL_QUERY_RESULT after RGB readback",
                    counters_scope="instrumented GL draw and non-null client upload payloads", window_presented=False,
                    input_to_display_ms=None, driver_transfer_bytes=None, ranking_allowed=False)
    require(set(spec) == {*expected, "baseline_commit"} and all(contract.same_typed(spec[k], v) for k, v in expected.items())
            and isinstance(spec["baseline_commit"], str) and len(spec["baseline_commit"]) == 40,
            "Observer registration differs")
    return spec


def schedule(spec, pilot):
    frameworks = contract.FRAMEWORKS
    block = 0
    for index in range(1 if pilot else spec["process_rounds"]):
        counts = spec["pilot_counts"] if pilot else spec["counts"][::-1] if index % 2 else spec["counts"]
        for framework in frameworks[index:] + frameworks[:index]:
            for count in counts:
                offset = block % len(PROFILES)
                for profile in PROFILES[offset:] + PROFILES[:offset]:
                    yield dict(round=index + 1, framework=framework, count=count, profile=profile)
                block += 1


def validate_calls(calls, gl, gpu_supported, resources, render_ms):
    require(type(calls) is dict and set(calls) == {*RESOURCE_NS, "gl"}
            and type(calls["gl"]) is dict and set(calls["gl"]) == set(GL_NS), "Wrong observer API timing shape")
    for name in RESOURCE_NS:
        require(contract.integer(calls[name]) if resources else calls[name] is None,
                "Resource API timing support differs")
    api = calls["gl"]
    for name in GL_NS:
        enabled = gl if name == "read_gl_rgb_ns" else gpu_supported
        require(contract.integer(api[name]) if enabled else api[name] is None, "GL API timing support differs")
    require(sum(value for value in api.values() if value is not None) <= render_ms * 1e6 + 2,
            "GL API call time exceeds enclosing render")


def validated(trace, job, spec, base, pilot):
    framework, profile = job["framework"], job["profile"]
    require(trace.get("execution_mode") == MODE and trace.get("observer_protocol_id") == spec["case_id"]
            and trace.get("observer_profile") == profile and trace.get("render_backend") == rgb.BACKENDS[framework]
            and trace.get("variant") == rgb.HOSTS[framework][1] and trace.get("window_presented") is False
            and "presentation_path" in trace and trace["presentation_path"] is None
            and not {"phase_protocol_id", "offscreen_protocol_id", "resource_protocol_id", "gpu_protocol_id",
                     "renderer_work_protocol_id"} & trace.keys(), "Wrong observer mode or renderer")
    protocol = {**base, "pilot": dict(warmup_cycles=spec["warmup_cycles"], sample_cycles=spec["measured_cycles"])}
    samples = contract.validate_trace(trace, framework, job["count"], pilot=True, protocol=protocol)
    features = FEATURES[profile]
    capability = rgb.validate_gpu_samples(samples, framework) if "gpu" in features else None
    if "resources" in features:
        rgb.validate_process_resources(samples)
    if "work" in features:
        rgb.validate_renderer_work(samples, framework)
    expected_optional = {field for feature, field in (("gpu", "gpu_timing"), ("resources", "process_resources"),
                                                       ("work", "renderer_work")) if feature in features}
    for sample in samples:
        require({"gpu_timing", "process_resources", "renderer_work"} & sample.keys() == expected_optional,
                "Optional observer data differs from requested profile")
        rgb.validate_rgb_sample(sample, base, pilot)
        validate_calls(sample["observer_calls_ns"], framework in GL,
                       capability is not None and capability["status"] == "measured",
                       "resources" in features, sample["render_readback_ms"])
    return samples, capability


def metrics(row):
    calls = row["observer_calls_ns"]
    result = {key: row[key] for key in WALL}
    result.update({name: calls[name] for name in RESOURCE_NS}, **calls["gl"])
    result.update({key: row["renderer_work"][key] if "renderer_work" in row else None for key in rgb.WORK_FIELDS})
    result["gpu_elapsed_ns"] = row["gpu_timing"]["elapsed_ns"] if "gpu_timing" in row else None
    result.update(rgb.resource_values(row) if "process_resources" in row else dict.fromkeys(rgb.RESOURCE_FIELDS))
    return result


def statistics_for(samples):
    result = {}
    for operation in contract.OPERATIONS:
        rows = [metrics(row) for row in samples if row["operation"] == operation and not row["warmup"]]
        stats = {}
        for key in rows[0]:
            values = [row[key] for row in rows if row[key] is not None]
            require(len(values) in (0, len(rows)), "Observer metric support changed in process")
            stats[key] = dict(n=len(values), minimum=min(values), median=statistics.median(values),
                              maximum=max(values)) if values else None
        result[operation] = stats
    return result


def matched(jobs):
    blocks = {}
    for job in jobs:
        key = (job["round"], job["framework"], job["count"])
        block = blocks.setdefault(key, {})
        require(job["profile"] not in block, "Observer profile repeated")
        block[job["profile"]] = job
    result = []
    for (round_, framework, count), block in blocks.items():
        require(set(block) == set(PROFILES), "Incomplete observer block")
        base = block["none"]
        base_hashes = {op: image["ppm_sha256"] for op, image in base["images"].items()}
        for profile in PROFILES[1:]:
            sample = block[profile]
            require({op: image["ppm_sha256"] for op, image in sample["images"].items()} == base_hashes,
                    f"Observer profiles altered the frame pixels: round {round_} {framework} {count} {profile}")
            delta = {op: {key: sample["statistics"][op][key]["median"] - base["statistics"][op][key]["median"]
                          for key in WALL} for op in contract.OPERATIONS}
            result.append(dict(round=round_, framework=framework, count=count, profile=profile, delta_ms=delta))
    return result


def support_matrix(jobs):
    matrix = {}
    for target in contract.FRAMEWORKS:
        measured = [job for job in jobs if job["framework"] == target and job["profile"] in ("gpu", "all")]
        capabilities = [job["gpu_capability"] for job in measured]
        require(capabilities and all(item == capabilities[0] for item in capabilities), "GPU device or query support changed")
        matrix[target] = dict(render_backend=rgb.BACKENDS[target], cpu_memory="win32-process",
                              gpu_query=capabilities[0], draw_upload="gl-intercept" if target in GL else "software-renderer",
                              gl_readback="observed" if target in GL else "software-renderer",
                              input_to_display="no-visible-display-observer", driver_transfer="outside-client-call-scope")
    return matrix


def csv_row(job, row):
    return {**job, **{key: row[key] for key in ("cycle", "operation", "warmup")}, **metrics(row)}


def write_requests(path, traces):
    with path.open("x", encoding="utf-8", newline="") as stream:
        writer = csv.DictWriter(stream, fieldnames=tuple(csv_row(*traces[0])) if traces else
                                ("round", "framework", "count", "profile"), lineterminator="\n")
        writer.writeheader()
        for job, row in traces:
            writer.writerow(csv_row(job, row))


def job_tag(job):
    return f"r{job['round']}-{rgb.HOSTS[job['framework']][0]}-{job['count']}-{job['profile']}"


def measure(build, qt, output, work, pilot_only):
    spec, base, pilot = registration(), contract.load_protocol(), rgb.load_rgb_protocol()
    output.mkdir(parents=True)
    work.mkdir(parents=True)
    source = runner.source_manifest(ROOT)
    binaries = {target: rgb.host_binary(build, "Release", target) for target in contract.FRAMEWORKS}
    binary_hashes = {target: runner.sha256(path) for target, path in binaries.items()}
    planned = list(schedule(spec, pilot_only))
    write(output / "inputs.json", dict(registration=spec, fixture_sha256=runner.sha256(FIXTURE), pilot_only=pilot_only,
          planned_jobs=planned, source_head=runner.git(ROOT, "rev-parse", "HEAD"), source_sha256=source,
          source_status=runner.git(ROOT, "status", "--porcelain"), executable_sha256=binary_hashes,
          build_configuration="Release", os=platform.platform(), software_paths=["qt-quick", "slint"],
          started_utc=datetime.now(timezone.utc).isoformat(), qt_prefix=str(qt), qml_disk_cache=False))
    env = phases.configure_env(qt)
    evidence, traces = [], []
    for job in planned:
        target, count, profile = (job[k] for k in ("framework", "count", "profile"))
        tag = job_tag(job)
        folder, frames = output / tag, work / tag
        folder.mkdir()
        result = dict(**job, path=tag, status="failed")
        try:
            binary = binaries[target]
            require(runner.sha256(binary) == binary_hashes[target], "Observer host changed before process")
            rec = capture(folder, "process", [binary, count, "--offscreen-observer", frames, profile],
                          ROOT, env, timeout=pilot["process_timeout_s"])
            result["process_sha256"] = runner.sha256(folder / "process.json")
            require(rec["exit_code"] == 0, rec["stderr"] or "Observer host failed")
            require(runner.sha256(binary) == binary_hashes[target] and runner.source_manifest(ROOT) == source,
                    "Observer source or executable changed")
            rows, cap = validated(json.loads(rec["stdout"]), job, spec, base, pilot)
            images, changed = rgb.check_frames(frames, base)
            for image in images.values():
                image.pop("path")
            if job["round"] == 1 and count == spec["counts"][0] and profile == "none":
                shutil.copyfile(frames / "state_update.png", folder / "state_update.png")
                images["state_update"]["published_path"] = "state_update.png"
            result.update(status="passed", samples=len(rows), gpu_capability=cap,
                          images=images, changed_state_pixels=changed, statistics=statistics_for(rows))
            traces.extend((job, row) for row in rows)
        except (ValueError, KeyError, TypeError, OSError, subprocess.TimeoutExpired) as error:
            result["failure"] = str(error)
        write(folder / "evidence.json", result)
        evidence.append(result)
        print(f"{tag}: {result['status']}", flush=True)
        if runner.source_manifest(ROOT) != source:
            break
    complete = len(evidence) == len(planned) and all(job["status"] == "passed" for job in evidence)
    comparison, support, failure = None, None, None
    if complete:
        try:
            comparison, support = matched(evidence), support_matrix(evidence)
        except ValueError as error:
            complete, failure = False, str(error)
    write_requests(output / "requests.csv", traces)
    summary = dict(case_id=spec["case_id"], pilot_only=pilot_only, complete=complete, window_presented=False,
                   input_to_display_ms=None, driver_transfer_bytes=None, ranking_allowed=False, failure=failure,
                   jobs=evidence, matched_deltas=comparison, support_matrix=support,
                   measured=sum(not row["warmup"] for _, row in traces),
                   warmup=sum(row["warmup"] for _, row in traces), observations=len(traces))
    summary["artifacts"] = {file.relative_to(output).as_posix(): runner.sha256(file)
                            for file in sorted(output.rglob("*")) if file.is_file()}
    write(output / "summary.json", summary)
    return int(not complete)


def audit(output):
    spec, base, pilot = registration(), contract.load_protocol(), rgb.load_rgb_protocol()
    inputs, summary = read(output / "inputs.json"), read(output / "summary.json")
    require(summary["complete"] is True and summary["pilot_only"] is inputs["pilot_only"]
            and summary["case_id"] == spec["case_id"] and summary["ranking_allowed"] is summary["window_presented"] is False
            and summary["input_to_display_ms"] is summary["driver_transfer_bytes"] is None
            and inputs["registration"] == spec and inputs["fixture_sha256"] == runner.sha256(FIXTURE),
            "Observer archive identity differs")
    paths = {p.relative_to(output).as_posix() for p in output.rglob("*") if p.is_file() and p != output / "summary.json"}
    require(paths == set(summary["artifacts"]), "Observer artifact inventory differs")
    for name, digest in summary["artifacts"].items():
        require(runner.sha256(output / name) == digest, "Observer artifact hash differs")
    planned = list(schedule(spec, inputs["pilot_only"]))
    require(inputs["planned_jobs"] == planned and len(summary["jobs"]) == len(planned), "Observer schedule differs")
    traces = []
    for job, result in zip(planned, summary["jobs"]):
        folder = output / job_tag(job)
        require(result["status"] == "passed" and result["path"] == folder.name and result == read(folder / "evidence.json")
                and {key: result[key] for key in job} == job, "Observer run identity differs")
        rec = read(folder / "process.json")
        require(rec["exit_code"] == 0 and runner.sha256(folder / "process.json") == result["process_sha256"],
                "Observer process receipt differs")
        for name in ("stdout", "stderr"):
            require(sha(rec[name].encode(rec[f"{name}_encoding"])) == rec[f"{name}_bytes_sha256"],
                    "Observer raw process streams differ")
        rows, capability = validated(json.loads(rec["stdout"]), job, spec, base, pilot)
        require(len(rows) == result["samples"] and statistics_for(rows) == result["statistics"]
                and capability == result["gpu_capability"], "Observer statistics or capability differs")
        require(set(result["images"]) == set(contract.OPERATIONS) and result["changed_state_pixels"] >= 20,
                "Observer frame results missing")
        for image in result["images"].values():
            if "published_path" in image:
                require(image["published_path"] == "state_update.png"
                        and runner.sha256(folder / "state_update.png") == image["sha256"], "Observer PNG hash differs")
        traces.extend((job, row) for row in rows)
    require(matched(summary["jobs"]) == summary["matched_deltas"] and support_matrix(summary["jobs"]) == summary["support_matrix"],
            "Observer comparison or support matrix differs")
    measured = sum(not row["warmup"] for _, row in traces)
    require((summary["observations"], summary["measured"], summary["warmup"]) ==
            (len(traces), measured, len(traces) - measured), "Observer sample counts differ")
    with (output / "requests.csv").open(encoding="utf-8", newline="") as stream:
        received = list(csv.DictReader(stream))
    require(len(received) == len(traces), "Observer CSV row count differs")
    for actual, (job, row) in zip(received, traces):
        require(actual == {key: str(value) if value is not None else "" for key, value in csv_row(job, row).items()},
                "Observer CSV values differ")
    return dict(status="passed", processes=len(planned), observations=len(traces), measured=measured,
                warmup=len(traces) - measured, matched_deltas=len(summary["matched_deltas"]))


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build", type=Path)
    parser.add_argument("--qt-prefix", type=Path)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--work", type=Path)
    checks = parser.add_mutually_exclusive_group()
    checks.add_argument("--pilot", action="store_true")
    checks.add_argument("--audit", action="store_true")
    args = parser.parse_args(argv)
    if args.audit:
        print(json.dumps(audit(args.output.resolve())))
        return 0
    if not (args.build and args.qt_prefix and args.work):
        parser.error("native measurement requires build, Qt prefix and work directories")
    return measure(args.build.resolve(), args.qt_prefix.resolve(), args.output.resolve(), args.work.resolve(), args.pilot)


if __name__ == "__main__":
    sys.exit(main())

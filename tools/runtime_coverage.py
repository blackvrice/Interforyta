"""Replay pinned runtime archives and export process-aware coverage and statistics."""

import argparse
from collections import defaultdict
import csv
import hashlib
from io import StringIO
import json
from pathlib import Path, PurePosixPath, PureWindowsPath
import statistics
import sys

import compare_runtime_components as r4
import run_experiment as runner
import runtime_animation as animation
import runtime_component_phases as phases
import runtime_idle as idle
import runtime_list as lists
import runtime_observer as observer
import runtime_preview_isolated as preview
import runtime_startup as startup


ROOT = Path(__file__).resolve().parents[1]
BASE_FIXTURE = ROOT / "fixtures/runtime-coverage.json"
FIXTURE = ROOT / "fixtures/runtime-coverage-with-preview.json"
FRAMEWORKS = tuple(r4.contract.FRAMEWORKS)
START_METRICS = ("launch_to_observed_marker_ms", "host_entry_to_observed_ms")
LIST_METRICS = ("dispatch_ms", "observed_ms")
IDLE_METRICS = ("cpu_one_core_percent", "cpu_system_capacity_percent", "working_set_end_bytes",
                "message_dequeues_hz", "render_hooks_hz", "qt_gui_awake_hz")
IDENTITY = ("round", "framework", "count", "profile")
STAT_FIELDS = ("p50", "p95", "p99", "minimum", "maximum", "mean", "sample_variance", "sample_stdev")
require, read, checked = r4.require, r4.read_json, r4.checked_file


def digest(data):
    return hashlib.sha256(data).hexdigest()


def fingerprint(mapping):
    return digest(json.dumps(mapping, sort_keys=True, ensure_ascii=False, separators=(",", ":")).encode("utf-8"))


def relative_path(root, relative):
    require(isinstance(relative, str) and relative and "\\" not in relative
            and not PurePosixPath(relative).is_absolute() and ".." not in PurePosixPath(relative).parts
            and not PureWindowsPath(relative).drive, "Coverage path must be relative and inside the workspace")
    path = (root / relative).resolve()
    require(path.is_relative_to(root.resolve()), f"Coverage path escaped workspace: {relative}")
    return path


def inventory(directory):
    require(directory.is_dir(), f"Missing archive: {directory}")
    files = {}
    for path in sorted(directory.rglob("*")):
        if path.is_file() and path.suffix.lower() != ".ppm":
            require(path.resolve().is_relative_to(directory.resolve()), "Archive file escaped its inventory")
            files[path.relative_to(directory).as_posix()] = runner.sha256(path)
    return files


def registration(path):
    spec = read(path)
    families = {"startup", "list", "idle", "r4", "phases", "animation", "observer", "preview"}
    require(spec["schema_version"] == 1 and spec["case_id"] == "p1-14-runtime-coverage-v1"
            and isinstance(spec["baseline_commit"], str) and len(spec["baseline_commit"]) == 40,
            "Unrecognized coverage registration")
    if "base_catalog_sha256" in spec:
        base_hash = spec.pop("base_catalog_sha256")
        require(r4.digest(base_hash) and runner.sha256(BASE_FIXTURE) == base_hash, "Pinned base coverage catalog differs")
        base = read(BASE_FIXTURE)
        spec["archives"] = [*base["archives"], *spec["archives"]]
        spec["pending"] = [*base["pending"], *spec["pending"]]
    entries = spec["archives"]
    require(entries and {i["family"] for i in entries} <= families, "Unsupported coverage archive family")
    all_ids = [i["id"] for i in entries] + [i["id"] for i in spec["pending"]]
    require(all(isinstance(key, str) and key for key in all_ids) and len(set(all_ids)) == len(all_ids),
            "Duplicate or empty coverage ID")
    require(len({i["path"] for i in entries}) == len(entries), "An archive may only appear once in the coverage catalog")
    purposes = {"idle": ("formal", "pilot"), "preview": ("pilot",)}
    require(all(i["purpose"] in purposes.get(i["family"], ("formal",))
                and r4.digest(i["inventory_sha256"]) and r4.contract.integer(i["file_count"], 1) for i in entries),
            "Invalid archive purpose or inventory")
    require(all(isinstance(i["reason"], str) and i["reason"].strip() for i in spec["pending"]),
            "Missing deferral reason")
    return spec


def distribution(values):
    if not values:
        return None
    require(all(r4.contract.finite(x) for x in values), "Nonfinite or nonnumeric statistic input")
    ordered = sorted(values)
    n = len(ordered)
    return dict(n=n, minimum=ordered[0], maximum=ordered[-1], mean=statistics.mean(ordered),
                sample_variance=statistics.variance(ordered) if n > 1 else None,
                sample_stdev=statistics.stdev(ordered) if n > 1 else None,
                **{f"p{q}": ordered[(n * q + 99) // 100 - 1] for q in (50, 95, 99)})


def percentile_from_animation(data):
    result = {k: data[k] for k in ("n", "minimum", "maximum", "mean", "sample_stdev")}
    result.update({f"p{q}": data[f"p{q}_ms"] for q in (50, 95, 99)})
    deviation = data["sample_stdev"]
    result["sample_variance"] = deviation * deviation if deviation is not None else None
    return result


def sample_statistics(rows, names, extract, operation_key="operation"):
    by_operation = defaultdict(list)
    for row in rows:
        if not row["warmup"]:
            by_operation[row[operation_key]].append(extract(row))
    result = {}
    for operation, group in by_operation.items():
        for key in names:
            values = [row[key] for row in group if row[key] is not None]
            require(len(values) in (0, len(group)), f"Metric availability changed inside a process: {key}")
            result[operation, key] = distribution(values)
    return result


def unit(metric):
    if metric == "os_thread_wakeups":
        return "count"
    for suffix, label in (("_ms", "ms"), ("_ns", "ns"), ("_s", "s"), ("_bytes", "B"), ("_percent", "%"), ("_hz", "Hz")):
        if metric.endswith(suffix):
            return label
    return "count"


def missing_reason(metric, identity, capability):
    profile, framework = identity.get("profile"), identity["framework"]
    if metric == "layout_hook_ms":
        return "no-independent-layout-hook"
    if metric.endswith("_percent") or metric in IDLE_METRICS:
        return "native-counter-unavailable"
    if profile is not None:
        features = observer.FEATURES[profile]
        if metric in observer.RESOURCE_NS or metric in r4.verify.RESOURCE_FIELDS:
            return "disabled-by-profile" if "resources" not in features else "process-resource-unavailable"
        if metric in r4.verify.WORK_FIELDS and "work" not in features:
            return "disabled-by-profile"
        if metric not in (*r4.verify.WORK_FIELDS, "read_gl_rgb_ns") and "gpu" not in features:
            return "disabled-by-profile"
    if framework not in observer.GL:
        return "software-renderer"
    return capability.get("status") if capability else "native-metric-unavailable"


def run_record(entry, directory, path, identity, record, *, measured, warmup, status="passed", failure=None,
               backend=None, device=None, frame_cap=None, inclusion=True, unit_name="requests"):
    binary = record.get("executable")
    env = entry["environment_path"]
    manifest = record.get("source_sha256")
    dirty = record.get("source_dirty", record.get("source_status"))
    offscreen = entry["family"] in ("r4", "phases", "observer", "animation")
    return dict(archive=entry["id"], purpose=entry["purpose"], **{key: identity.get(key) for key in IDENTITY},
                status=status, failure=failure, included=inclusion, observation_unit=unit_name,
                measured=measured, warmup=warmup, file=f"{entry['path']}/{path.relative_to(directory).as_posix()}",
                file_sha256=runner.sha256(path), source_commit=record.get("source_commit", record.get("source_head")),
                source_was_dirty=bool(dirty) if dirty is not None else None,
                source_manifest_sha256=fingerprint(manifest) if manifest is not None else None,
                executable_sha256=binary["sha256"] if binary is not None else record["executable_sha256"][identity["framework"]],
                backend=backend if backend is not None else record.get("actual_backend"), device=device,
                os=record.get("os", record.get("platform")), configuration=record.get("configuration", record.get("build_configuration")),
                compiler=record.get("compiler"), execution_path="offscreen" if offscreen else "native-window",
                environment_path=env, environment_sha256=entry["environment_sha256"], vsync=record.get("vsync"),
                frame_cap=frame_cap if frame_cap is not None else record.get("frame_cap"),
                frame_cap_kind="absolute-host-deadlines" if frame_cap is not None else
                "recorded" if record.get("frame_cap") is not None else None)


def replay_startup(entry, directory, summary):
    spec = read(ROOT / "fixtures/runtime-startup.json")
    require(summary["pilot"] is False and summary["environment_sha256"] == entry["environment_sha256"]
            and summary["protocol_sha256"] == runner.sha256(ROOT / "fixtures/runtime-startup.json"),
            "R1 archive context differs")
    csv_rows = {}
    with (directory / "observations.csv").open(encoding="utf-8", newline="") as stream:
        for row in csv.DictReader(stream):
            key = (int(row["round"]), row["framework"])
            require(key not in csv_rows, "Duplicate R1 receipt row")
            csv_rows[key] = row
    order = [(r + 1, framework) for r, framework in startup.schedule(spec["frameworks"], spec["rounds"])]
    require(set(csv_rows) == set(order), "R1 process schedule differs")
    records, runs = [], []
    for round_, framework in order:
        prefix = f"round-{round_:02d}/{startup.FRAMEWORKS[framework]}"
        row = csv_rows[round_, framework]
        require(row["receipt"] == f"{prefix}/receipt.json", "R1 receipt link differs")
        path = checked(directory, row["receipt"], row["receipt_sha256"])
        rec = read(path)
        name = startup.FRAMEWORKS[framework]
        host = read(checked(directory, f"{prefix}/{name}-startup.json", rec["host_sha256"]))
        checked(directory, f"{prefix}/{name}-ready.png", rec["capture"]["sha256"])
        startup.validate(rec, host, framework)
        require(rec["status"] == "passed" and rec["round"] == round_ and rec["framework"] == framework
                and rec["protocol_sha256"] == summary["protocol_sha256"]
                and rec["stdout"].splitlines().count(spec["marker"]) == 1, "R1 archive marker or identity differs")
        actual = (rec["ready_markers_ms"][0], host["host_entry_to_observed_ms"])
        require(actual == tuple(rec[k] for k in START_METRICS) and
                (float(row["launch_ms"]), float(row["host_ms"]), float(row["process_wall_ms"]),
                 int(row["ticks"]), int(row["rows"])) == (*actual, rec["process_wall_ms"], host["ticks"], host["rows"]),
                "R1 CSV or elapsed values differ from raw receipt")
        metrics = {("startup", key): distribution([v]) for key, v in zip(START_METRICS, actual)}
        runs.append((run_record(entry, directory, path, dict(round=round_, framework=framework), rec,
                                measured=1, warmup=0, unit_name="startup"), metrics, None))
        records.append(rec)
    computed = startup.summarize(records, spec["rounds"])
    require(all(summary[k] == v for k, v in computed.items()), "R1 summary differs")
    return runs, [], len(order), 0


def replay_list(entry, directory, summary):
    spec = read(ROOT / "fixtures/runtime-list.json")
    require(summary["pilot"] is False and summary["status"] == "passed"
            and summary["protocol_sha256"] == runner.sha256(ROOT / "fixtures/runtime-list.json"),
            "R2 archive context differs")
    order = lists.schedule(spec["frameworks"], spec["counts"], spec["process_rounds"])
    runs, groups = [], defaultdict(list)
    for round_, framework, count in order:
        name = lists.FRAMEWORKS[framework]
        prefix = f"round-{round_:02d}/{name}/{count}"
        evidence = read(r4.artifact_file(directory, f"{prefix}/evidence.json"))
        path = checked(directory, f"{prefix}/process.json", evidence["receipt_sha256"])
        rec = read(path)
        require((evidence["round"], evidence["framework"], evidence["count"], evidence["pilot"])
                == (round_, framework, count, False) and evidence["protocol_sha256"] == summary["protocol_sha256"]
                and rec["framework"] == framework and rec["exit_code"] == 0 and rec["status"] == evidence["status"] == "passed"
                and not rec["source_changed_during_run"] and not rec["executable_changed_during_run"]
                and rec["source_sha256"] == evidence["source_sha256"] and rec["executable"] == evidence["executable"]
                and rec["environment"]["sha256"] == entry["environment_sha256"], "R2 archive process identity differs")
        data = read(checked(directory, f"{prefix}/{name}-list.json", evidence["data_sha256"]))
        rows = lists.validate(data, framework, count, False)
        r4.validate_csv(checked(directory, f"{prefix}/observations.csv", evidence["csv_sha256"]), rows)
        require({i["capture"] for i in evidence["images"]} == {"top", "end"}, "R2 image coverage differs")
        for image in evidence["images"]:
            checked(directory, f"{prefix}/{name}-{image['capture']}.png", image["sha256"])
        require(lists.statistics_for(rows) == evidence["statistics"], "R2 per-process statistics differ")
        groups[framework, count].append((round_, rows, evidence))
        warmup = sum(row["warmup"] for row in rows)
        runs.append((run_record(entry, directory, path, dict(round=round_, framework=framework, count=count),
                                rec, measured=len(rows) - warmup, warmup=warmup),
                     sample_statistics(rows, LIST_METRICS, lambda row: row), None))
    require(len(summary["results"]) == len(groups), "R2 pooled group count differs")
    for group in summary["results"]:
        source = groups.pop((group["framework"], group["count"]))
        require(group["status"] == "passed" and group["attempts"] == group["passed"] == len(source)
                and not group["failures"] and [(r["round"], r["statistics"]) for r in group["runs"]] ==
                [(round_, evidence["statistics"]) for round_, _, evidence in source]
                and group["pooled_statistics"] == lists.statistics_for([r for _, rows, _ in source for r in rows]),
                "R2 pooled statistics or repeated processes differ")
    return runs, [], len(order), 0


def replay_idle(entry, directory, summary):
    spec = read(ROOT / "fixtures/runtime-idle.json")
    pilot = entry["purpose"] == "pilot"
    settings = spec["pilot"] if pilot else spec
    rounds = settings["process_rounds"]
    require(summary["pilot"] is pilot and summary["protocol_sha256"] == runner.sha256(ROOT / "fixtures/runtime-idle.json"),
            "R3 archive context differs")
    observations, windows, reports, raw = [], [], [], []
    counts = defaultdict(set)
    for index in range(rounds):
        order = spec["frameworks"][index:] + spec["frameworks"][:index]
        for framework in order:
            folder = f"round-{index + 1:02d}/{idle.FRAMEWORKS[framework]}"
            path = directory / folder / "evidence.json"
            rec = read(path) if path.is_file() else None
            if rec is not None:
                require((rec["framework"], rec["round"], rec["pilot"]) == (framework, index + 1, pilot)
                        and rec["protocol_sha256"] == summary["protocol_sha256"]
                        and rec["environment_sha256"] == entry["environment_sha256"], "R3 process identity differs")
                raw.append(rec)
            by_state = {row["state"]: row for row in rec["windows"]} if rec else {}
            require(not set(by_state) - set(idle.STATES) and (not rec or len(by_state) == len(rec["windows"])),
                    "R3 unknown or repeated window state")
            inline = []
            for state in idle.STATES:
                row = by_state.get(state)
                issue = (row or {}).get("failure") or (rec or {}).get("failure")
                status, values = "not-observed", {}
                require(row is None or row.get("status") in ("passed", "failed"), "Unknown R3 window outcome")
                if row and row.get("status") == "failed":
                    status = "failed-window"
                    require(issue, "R3 failed window lacks a reason")
                if row and row.get("status") == "passed":
                    if rec["integrity_passed"]:
                        idle.validate_window(row, settings["window_seconds"], rec["gui_thread"])
                        computed = idle.resource_delta(row["start"], row["end"], rec["logical_processors"])
                        require(computed == row["metrics"] and rec["exit_code"] == 0 and rec["ready_marker_count"] == 1
                                and not rec["source_changed_during_run"] and not rec["executable_changed_during_run"],
                                "R3 eligible window or process integrity differs")
                        status, values = "verified-window", computed
                        counts[framework, state].add(index + 1)
                    else:
                        status, issue = "failed-process", issue or "process integrity did not pass"
                window = dict(archive=entry["id"], purpose=entry["purpose"], round=index + 1, framework=framework,
                              state=state, status=status, used_in_statistics=False, failure=issue,
                              **{metric: values.get(metric) for metric in IDLE_METRICS})
                windows.append(window)
                inline.append(window)
            if rec is not None:
                observations.append((path, rec, inline))
    computed = idle.summarize(raw, rounds)
    require(all(summary[key] == value for key, value in computed.items()), "R3 archived coverage summary differs")
    for path, rec, states in observations:
        stats = {}
        for window in states:
            key = (rec["framework"], window["state"])
            if window["status"] == "verified-window" and len(counts[key]) == rounds:
                window["used_in_statistics"] = True
                for metric in IDLE_METRICS:
                    value = window[metric]
                    stats[window["state"], metric] = distribution([value]) if value is not None else None
        verified = sum(w["status"] == "verified-window" for w in states)
        if rec["status"] != "passed" and not rec.get("failure"):
            failure = next((w["failure"] for w in states if w["failure"]), "unclassified idle process failure")
        else:
            failure = rec.get("failure")
        run = run_record(entry, directory, path, rec, rec, measured=verified, warmup=0,
                         status=rec["status"], failure=failure, inclusion=bool(stats), unit_name="idle-window")
        reports.append((run, stats, None))
    return reports, windows, len(FRAMEWORKS) * rounds, len(FRAMEWORKS) * rounds * len(idle.STATES)


def replay_modern(entry, directory, summary):
    family = entry["family"]
    if family == "r4":
        r4.load_archive(directory)
        jobs, inputs, measured, warmup = summary["jobs"], {}, "measured_requests", "warmup_requests"
    else:
        {"animation": animation.audit, "phases": phases.audit, "observer": observer.audit}[family](directory)
        jobs, inputs = summary["jobs"], read(directory / "inputs.json")
        measured, warmup = None, None
    reports = []
    for job in jobs:
        framework, capability = job["framework"], job.get("gpu_capability")
        backend = r4.verify.BACKENDS[framework]
        if family == "r4":
            path = r4.artifact_file(directory, job["receipt"])
            receipt = read(path)
            trace = json.loads(receipt["stdout"])
            keys = (*r4.verify.TIMING_FIELDS, *r4.verify.RESOURCE_FIELDS, "gpu_render_ms", *r4.verify.WORK_FIELDS)
            stats = sample_statistics(trace["samples"], keys, lambda row: r4.flat_sample(job, row))
            used, warmups = job[measured], job[warmup]
        else:
            path = r4.artifact_file(directory, f"{job['path']}/process.json")
            receipt = inputs
            trace = json.loads(read(path)["stdout"])
            if family == "animation":
                stats = {("frame", name): percentile_from_animation(value) for name, value in job["statistics"].items()}
                used, warmups = trace["measured_frames"], trace["warmup_frames"]
            elif family == "phases":
                stats = sample_statistics(trace["samples"], phases.REQUEST_INTERVALS,
                                          lambda row: phases.intervals(row["phase_ns"], phases.REQUEST_INTERVALS))
                for name, value in phases.intervals(trace["startup_phase_ns"], phases.STARTUP_INTERVALS).items():
                    stats["startup", name] = distribution([value])
                used = sum(not sample["warmup"] for sample in trace["samples"])
                warmups = len(trace["samples"]) - used
            else:
                stats = sample_statistics(trace["samples"], observer.metrics(trace["samples"][0]), observer.metrics)
                used = sum(not sample["warmup"] for sample in trace["samples"])
                warmups = len(trace["samples"]) - used
        identity = {**job, "count": job.get("count", job.get("logical_rows"))}
        if capability is None and family == "observer":
            capability = summary["support_matrix"][framework]["gpu_query"]
        run = run_record(entry, directory, path, identity, receipt, measured=used, warmup=warmups,
                         backend=backend, device=(capability.get("gl_renderer") or None) if capability else None,
                         frame_cap=1e9 / trace["period_ns"] if family == "animation" else None,
                         unit_name="frames" if family == "animation" else "requests")
        reports.append((run, stats, capability))
    return reports, [], len(jobs), 0


def replay_preview(entry, directory, summary):
    case = summary["case_id"]
    with_input = case == "r4-isolated-preview-input-gdi-v2"
    require(case in ("r4-isolated-preview-gdi-v1", "r4-isolated-preview-input-gdi-v2")
            and summary["desktop"] == "private-unswitched" and summary["input"] == "posted-to-child-window"
            and summary["display_scanout_ms"] is None and summary["input_to_display_ms"] is None
            and r4.contract.same_typed(summary["count"], 100), "Unexpected isolated preview scope")
    protocol = r4.contract.load_protocol()
    frameworks = protocol["frameworks"]
    expected = [(round_index + 1, name) for round_index in range(3)
                for name in frameworks[round_index:] + frameworks[:round_index]]
    jobs = summary["jobs"]
    require([(job["round"], job["framework"]) for job in jobs] == expected
            and all(type(job["round"]) is int and "failure" not in job for job in jobs), "Isolated preview schedule differs")
    commit = summary["source_base_commit"]
    audit = read(directory / "audit.json")
    artifacts = audit["artifacts_sha256"]
    manifest = audit["source_sha256"]
    require(audit["status"] == "passed" and isinstance(commit, str) and len(commit) == 40
            and manifest and all(r4.digest(value) for value in manifest.values())
            and r4.digest(summary["controller_sha256"]), "Isolated preview source identity missing")
    require(set(summary["executables_sha256"]) == set(frameworks), "Isolated preview executable inventory differs")
    checked(directory, "summary.json", artifacts["summary.json"])
    checked(directory, "regression.log", artifacts["regression.log"])
    receipt = {"source_commit": commit, "source_sha256": manifest, "executable_sha256": summary["executables_sha256"],
               "configuration": summary["configuration"]}
    reports = []
    paints, transitions = 0, 0
    for job in jobs:
        framework = job["framework"]
        tag = f"round-{job['round']}-{framework}"
        name, stderr = f"{tag}.json", f"{tag}.stderr.txt"
        require(job["trace"] == name and job["stderr"] == stderr and artifacts[name] == job["trace_sha256"],
                "Isolated preview artifact identity differs")
        path = checked(directory, name, job["trace_sha256"])
        checked(directory, stderr, artifacts[stderr])
        trace = read(path)
        r4.verify.validate_window_preview(trace, framework, summary["count"], protocol, require_timing=True,
                                         require_input_timing=with_input)
        require(trace["preview_timing_protocol_id"] == r4.verify.PREVIEW_GDI_PROTOCOLS[int(with_input)],
                "Isolated preview timing protocol differs")
        stages = trace["preview_stages"]
        gdi = preview.gdi_intervals(stages)
        require(r4.contract.same_typed(gdi, job["gdi_intervals_ns"]), "Isolated preview GDI intervals differ")
        stats = {(row["operation"], f"{metric}_ns"): distribution([row[metric]])
                 for row in gdi for metric in ("request_to_gdi", "rgb_to_gdi")}
        paints += len(gdi)
        if with_input:
            inputs = preview.input_intervals(stages)
            require(r4.contract.same_typed(inputs, job["input_intervals_ns"]), "Isolated preview input intervals differ")
            stats.update({(row["to_operation"], metric): distribution([row[metric]])
                          for row in inputs for metric in ("input_to_request_ns", "input_to_gdi_ns")})
            transitions += len(inputs)
        else:
            require(all(stage["action"] == "space" for stage in stages) and "input_intervals_ns" not in job,
                    "Unexpected input timing in the GDI-only archive")
        run = run_record(entry, directory, path, {**job, "count": summary["count"]}, receipt,
                         measured=len(gdi), warmup=0, backend=trace["render_backend"], unit_name="paint-stages")
        run["execution_path"] = "isolated-desktop"
        reports.append((run, stats, None))
    counts = {"processes_passed": len(expected), "paint_stages_passed": paints}
    if with_input:
        counts["input_transitions_passed"] = transitions
    require(all(r4.contract.same_typed(record[key], value) for record in (summary, audit) for key, value in counts.items()),
            "Isolated preview observation counts differ")
    return reports, [], len(expected), 0


def ensure_uniform(runs):
    by_framework = defaultdict(set)
    for run, _, _ in runs:
        require(r4.digest(run["source_manifest_sha256"]) and r4.digest(run["executable_sha256"]),
                "Recorded source or executable identity missing")
        key = run["framework"]
        by_framework[key].add(tuple(run[name] for name in ("source_commit", "source_manifest_sha256",
                                                          "executable_sha256", "backend", "device", "os",
                                                          "configuration", "compiler", "vsync", "frame_cap")))
    require(all(len(group) == 1 for group in by_framework.values()), "Archive mixes sources, executables or execution context")


def series(reports):
    process_rows, groups = [], defaultdict(list)
    for run, results, capability in reports:
        key = {k: run[k] for k in ("archive", "purpose", "framework", "count", "profile")}
        for (action, metric), stats in results.items():
            condition = dict(**key, operation=action, metric=metric, unit=unit(metric))
            reason = missing_reason(metric, run, capability) if stats is None else None
            row = dict(**condition, round=run["round"], n=stats["n"] if stats else 0, reason=reason,
                       **{name: stats[name] if stats else None for name in STAT_FIELDS})
            process_rows.append(row)
            groups[tuple(condition.values())].append(row)
    across = []
    keys = ("archive", "purpose", "framework", "count", "profile", "operation", "metric", "unit")
    for values, rows in groups.items():
        usable = [row for row in rows if row["n"]]
        require(len(usable) in (0, len(rows)), "Metric support varied across repeated processes")
        stats = distribution([row["p50"] for row in usable])
        reasons = sorted({row["reason"] for row in rows if row["reason"]})
        across.append(dict(**dict(zip(keys, values)), recorded_processes=len(rows), contributing_processes=len(usable),
                           measured_samples=sum(row["n"] for row in usable), missing_reason=", ".join(reasons) or None,
                           **{name: stats[name] if stats else None for name in STAT_FIELDS}))
    return process_rows, across


def coverage(entry, reports, windows, planned, expected_windows):
    records = [run for run, _, _ in reports]
    passed = sum(run["status"] == "passed" for run in records)
    used = sum(run["included"] for run in records)
    valid_windows = sum(row["status"] == "verified-window" for row in windows)
    full_conditions = len({(row["framework"], row["state"]) for row in windows if row["used_in_statistics"]})
    return dict(archive=entry["id"], purpose=entry["purpose"], status="complete" if passed == planned else "partial",
                planned_processes=planned, attempted_processes=len(records), passed_processes=passed,
                excluded_processes=len(records) - used, failed_processes=len(records) - passed,
                missing_processes=planned - len(records), planned_idle_windows=expected_windows or None,
                verified_idle_windows=valid_windows if expected_windows else None,
                full_idle_conditions=full_conditions if expected_windows else None,
                observations_used=sum(run["measured"] for run in records if run["included"]) if not expected_windows
                else sum(row["used_in_statistics"] for row in windows),
                warmup_observations=sum(run["warmup"] for run in records),
                failure="Incomplete registered repetitions" if passed != planned else None)


def idle_coverage(windows):
    groups = defaultdict(list)
    for row in windows:
        groups[row["archive"], row["purpose"], row["framework"], row["state"]].append(row)
    result = []
    for (archive, purpose, framework, state), rows in groups.items():
        valid = sum(row["status"] == "verified-window" for row in rows)
        used = sum(row["used_in_statistics"] for row in rows)
        result.append(dict(archive=archive, purpose=purpose, framework=framework, state=state, planned=len(rows),
                           verified=valid, included=used, failed=sum(row["status"].startswith("failed") for row in rows),
                           unobserved=sum(row["status"] == "not-observed" for row in rows),
                           status="complete" if used == len(rows) else "partial" if valid else "missing"))
    return result


def as_csv(rows):
    require(rows, "Empty coverage table")
    file = StringIO(newline="")
    writer = csv.DictWriter(file, fieldnames=list(rows[0]), lineterminator="\n")
    writer.writeheader()
    writer.writerows(rows)
    return file.getvalue().encode("utf-8")


def run_catalog(catalog, root=ROOT):
    spec = registration(catalog)
    coverage_rows, all_runs, all_windows, sources = [], [], [], []
    replay = {"startup": replay_startup, "list": replay_list, "idle": replay_idle, "preview": replay_preview}
    for entry in spec["archives"]:
        directory = relative_path(root, entry["path"])
        inventory_hash = inventory(directory)
        require(len(inventory_hash) == entry["file_count"] and fingerprint(inventory_hash) == entry["inventory_sha256"],
                f"Pinned archive inventory differs: {entry['id']}")
        if entry["environment_path"] is not None:
            checked(root, entry["environment_path"], entry["environment_sha256"])
        else:
            require(entry["environment_sha256"] is None, "Environment hash without an observed file")
        source = read(directory / "summary.json")
        runs, windows, planned, expected_windows = replay.get(entry["family"], replay_modern)(entry, directory, source)
        ensure_uniform(runs)
        coverage_rows.append(coverage(entry, runs, windows, planned, expected_windows))
        all_runs.extend(runs)
        all_windows.extend(windows)
        sources.append({**entry, "summary_sha256": inventory_hash["summary.json"]})
    for pending in spec["pending"]:
        item = dict.fromkeys(coverage_rows[0])
        item.update(archive=pending["id"], purpose="formal", status="pending-environment", failure=pending["reason"])
        coverage_rows.append(item)
    process_stats, repetitions = series(all_runs)
    return sources, coverage_rows, all_runs, all_windows, process_stats, repetitions


def output_files(catalog):
    sources, rows, runs, windows, process_stats, repeats = run_catalog(catalog)
    files = {"coverage.csv": as_csv(rows), "processes.csv": as_csv([run for run, _, _ in runs]),
             "idle-windows.csv": as_csv(windows), "idle-coverage.csv": as_csv(idle_coverage(windows)),
             "process-statistics.csv": as_csv(process_stats),
             "repeat-statistics.csv": as_csv(repeats)}
    summary = dict(schema_version=1, case_id="p1-14-runtime-coverage-v1", status="passed", catalog_sha256=runner.sha256(catalog),
                   native_execution_repeated=False, ranking_allowed=False, sources=sources, coverage=rows,
                   registered_processes=len(runs), process_statistics_rows=len(process_stats),
                   repeated_statistics_rows=len(repeats), idle_windows=len(windows),
                   artifacts={name: digest(data) for name, data in files.items()})
    return {**files, "summary.json": (json.dumps(summary, ensure_ascii=False, indent=2) + "\n").encode("utf-8")}, summary


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--catalog", type=Path, default=FIXTURE)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--audit", action="store_true")
    args = parser.parse_args(argv)
    files, summary = output_files(args.catalog.resolve())
    output = args.output.resolve()
    if args.audit:
        require(set(files) == {p.name for p in output.iterdir()}, "Coverage output inventory differs")
        for name, data in files.items():
            require(runner.sha256(r4.artifact_file(output, name)) == digest(data), f"Coverage output differs: {name}")
    else:
        output.mkdir(parents=True)
        for name, data in files.items():
            with (output / name).open("xb") as stream:
                stream.write(data)
    print(json.dumps({key: summary[key] for key in ("status", "registered_processes", "process_statistics_rows",
                                                    "repeated_statistics_rows", "idle_windows")}))
    return 0


if __name__ == "__main__":
    sys.exit(main())

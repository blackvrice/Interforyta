"""Qualify P3-02 evidence and measure the same warmed CPU update for seven candidates."""
import argparse
import json
from pathlib import Path
import platform
import tempfile

import controlled_change as c2
from compare_complexity_diagnostics import capture, read, require, sha, write
from phase3_assessment import AXES, CANDIDATES, ROOT, evaluate
from run_experiment import git, source_manifest
from run_phase3_authoring_matrix import verify_list
from run_phase3_nested_editor import FIXTURE as EDITOR_FIXTURE, expected_frames
from verify_dsl_incremental import manifest_digest


PROTOCOL = ROOT / "fixtures/phase3-assessment-protocol.json"
MATRIX = ROOT / "benchmarks/results/phase3/2026-11-23/authoring-matrix-01"
MISSING_PRIMARY = {
    "productivity": "No independent participant has completed the same timed edit and repair on all seven paths.",
    "design": "The common layout and theme checks ran; all-candidate Designer source round-trip and responsiveness beyond the registered resize are absent.",
    "maintenance": "The common ID and recovery checks ran; all-candidate incremental dependencies and compatibility have no common run.",
    "tooling": "Native diagnostic and Preview results exist; uniform IDE, autocomplete and authoring workflow trials are absent.",
}


def p95(samples):
    ordered = sorted(samples)
    require(bool(ordered), "P95 needs samples")
    rank = (95 * len(ordered) + 99) // 100
    return ordered[rank - 1]


def load_matrix(folder):
    index = read(folder / "summary.json")
    require(index["protocol"] == "p3-authoring-matrix-v1" and index["ranking_allowed"] is False
            and set(index["editor"]) == set(index["dashboards"]) == set(CANDIDATES), "Wrong authoring matrix")
    artifacts = index["artifacts_sha256"]
    files = {path.relative_to(folder).as_posix() for path in folder.rglob("*") if path.is_file()} - {"summary.json"}
    require(files == artifacts.keys(), "Authoring matrix artifact set differs")
    for name, digest in artifacts.items():
        require(sha((folder / name).read_bytes()) == digest, f"Authoring matrix digest differs: {name}")
    require(index["nested_fixture_sha256"] == sha(EDITOR_FIXTURE.read_bytes()), "Editor fixture differs from archived matrix")
    return index


def api_evidence(matrix, index, candidate, oracle, conditions):
    rounds = [f"editor-round-{number}/{candidate}.json" for number in (1, 2, 3)]
    snapshots = []
    for relative in rounds:
        receipt = read(matrix / relative)
        require(receipt["exit_code"] == 0 and not receipt["stderr"], "Editor evidence failed")
        result = json.loads(receipt["stdout"])
        c2.equal(result["frames"], oracle, "Editor receipt does not satisfy the common contract")
        c2.equal(result["retained"], oracle[4], "Retained snapshot differs")
        c2.equal(result["retired_handles_rejected"], 4, "Retired input was accepted")
        snapshots.append(result)

    raw_source = f"{candidate}-c2.json" if candidate in "ABC" else f"{candidate}-c2/baseline/process.json"
    dashboard_receipt = read(matrix / raw_source)
    require(dashboard_receipt["exit_code"] == 0, "Settings/Dashboard evidence failed")
    trace = json.loads(dashboard_receipt["stdout"])
    if candidate not in "ABC":
        trace = trace["authoring"]
    c2.equal(trace["frames"], c2.reference("ast", False)["frames"], "Settings/Dashboard receipts do not match the common oracle")
    lists = verify_list(trace, ["loading_to_ready", "reverse_cards", "connection_error", "retry"])
    c2.equal(lists, index["dashboards"][candidate]["list_ids"], "List receipts differ from the matrix index")

    frames = snapshots[0]["frames"]
    settings = [frame for frame in trace["frames"] if frame["workload"] == "settings"]
    dashboard = {frame["event"]: frame for frame in trace["frames"] if frame["workload"] == "dashboard"}
    save_values = [
        node["value"] for frame in settings if frame["event"] == "save"
        for node in frame["nodes"] if node["id"] == "settings.save"
    ]
    affected = index["editor"][candidate]["diagnostics"]
    selection = [node["value"] for node in frames[1]["nodes"] if node["id"].endswith(".selection")]
    checks = dict(
        settings_input_and_save=bool(save_values and save_values[-1] > save_values[0]),
        nested_selection_command=frames[1]["event"] == "select_camera" and selection == ["Camera", "Camera"],
        nested_typed_binding=all(type(value) is str for value in selection) and len(selection) == 2,
        retained_input_after_rejection=all(row["retained"] == row["frames"][4] and row["frames"][5]["event"] == "select_scene"
                                           for row in snapshots),
        dashboard_retry=not lists["connection_error"] and lists["retry"] == lists["reverse_cards"],
    )
    c2.equal(set(checks), set(conditions["checks"]), "Registration and API evidence differ")
    require(all(checks.values()), "Baseline capability failed while qualifying authoring evidence")
    combined_changed = [after["id"] for before, after in zip(frames[1]["nodes"], frames[4]["nodes"], strict=True) if before != after]
    return dict(
        sources=[raw_source, *rounds],
        checks=checks, save_outcomes=save_values,
        design=dict(changed_rows=combined_changed, original_viewport=dashboard["loading_to_ready"]["viewport"],
                    resized_viewport=dashboard["resize_800"]["viewport"], theme_switch_event="switch_light"),
        maintenance=dict(stable_ids=[node["id"] for node in frames[0]["nodes"]],
                         dashboard_list_ids=lists, retired_handles_rejected_per_round=[row["retired_handles_rejected"] for row in snapshots]),
        tooling=dict(diagnostic=affected, source_location_emitted=affected["source"] is not None,
                     retained_preview_verified=True),
        edit_application=dict(samples=index["editor"][candidate]["runs"],
                              median_stage_us=index["editor"][candidate]["median_stage_us"]),
    )


def measure(executables, matrix, output, registration, oracle):
    output.mkdir()
    per_candidate = {name: [] for name in CANDIDATES}
    warmup = registration["warmup_updates"]
    count = registration["samples_per_process"]
    checkpoints = [dict(oracle[4], sequence=warmup + 1, event="select_camera"),
                   dict(oracle[5], sequence=warmup + 2, event="select_scene")]
    commands = {
        "A": [executables["builder"], "--runtime"],
        "C": [executables["hybrid"], "--runtime", matrix / "editor-inputs/C/combined.gstyle"],
        "G": [executables["nested"], "--runtime"],
        **{key: [executables["nested"], "--runtime", matrix / f"editor-inputs/{key}/combined.gui"] for key in "BDEF"},
    }
    all_samples = {name: [] for name in CANDIDATES}
    for index in range(registration["process_rounds"]):
        offset = index * 2 % len(CANDIDATES)
        for key in CANDIDATES[offset:] + CANDIDATES[:offset]:
            name = f"{key}-{index + 1}"
            receipt = capture(output, name, commands[key], ROOT, None, timeout=15)
            require(receipt["exit_code"] == 0 and not receipt["stderr"], f"CPU update probe failed: {receipt['stderr']}")
            result = json.loads(receipt["stdout"])
            c2.equal(result["warmup_updates"], warmup, "Runtime warmup differs")
            c2.equal(result["checkpoints"], checkpoints, "CPU probe produced different checkpoint frames")
            values = result["samples_ns"]
            require(len(values) == count and all(type(value) is int and value > 0 for value in values),
                    "CPU sample count, type or clock resolution differs")
            all_samples[key].extend(values)
            per_candidate[key].append(dict(round=index + 1, receipt=f"runtime/{name}.json", p95_ns=p95(values)))
    return {key: dict(samples=len(values), p95_ns=p95(values), min_ns=min(values), max_ns=max(values), runs=per_candidate[key])
            for key, values in all_samples.items()}


def observation(value, condition, source, confidence):
    return dict(value=value, condition=condition, source=source, confidence=confidence)


def run(executables, matrix, output):
    registration = read(PROTOCOL)
    require(registration["protocol"] == "p3-assessment-evidence-v1" and registration["candidates"] == list(CANDIDATES)
            and set(registration["required_primary_evidence"]) == set(AXES), "Unknown assessment evidence registration")
    index = load_matrix(matrix)
    oracle = expected_frames(read(EDITOR_FIXTURE))
    api = {key: api_evidence(matrix, index, key, oracle, registration["api"]) for key in CANDIDATES}
    output.mkdir(parents=True, exist_ok=False)
    initial_manifest = source_manifest(ROOT)
    runtime = measure(executables, matrix, output / "runtime", registration["runtime"], oracle)
    c2.equal(source_manifest(ROOT), initial_manifest, "Working sources changed during the experiment")

    matrix_source = (matrix / "summary.json").relative_to(ROOT).as_posix()
    observations, qualifications = {}, {}
    for key in CANDIDATES:
        candidate = api[key]
        observations[key] = {axis: None for axis in AXES}
        observations[key]["api"] = observation(sum(candidate["checks"].values()), registration["api"]["condition"],
                                             matrix_source, "verified-five-headless-behavior-checks")
        observations[key]["runtime"] = observation(runtime[key]["p95_ns"], registration["runtime"]["condition"],
                                                 "evidence.json", "verified-single-host-headless-sample")
        qualifications[key] = {
            "productivity": dict(support="unknown", confidence="no-participant-measurement", reason=MISSING_PRIMARY["productivity"],
                                 supplemental="edit_application"),
            "api": dict(support="verified-in-scope", confidence=observations[key]["api"]["confidence"],
                        supplemental="checks", remaining="Independent API authoring and IDE usability."),
            "runtime": dict(support="verified-in-scope", confidence=observations[key]["runtime"]["confidence"],
                            supplemental="runtime", remaining="GPU, input-to-display and product workloads."),
            "design": dict(support="partial", confidence="verified-common-frame-contract", reason=MISSING_PRIMARY["design"],
                           supplemental="design"),
            "maintenance": dict(support="partial", confidence="verified-lifecycle-and-rollback", reason=MISSING_PRIMARY["maintenance"],
                                supplemental="maintenance"),
            "tooling": dict(support="partial", confidence="verified-registered-diagnostic", reason=MISSING_PRIMARY["tooling"],
                            supplemental="tooling"),
        }

    data = dict(case_id="p3-assessment-v1", observations=observations)
    assessment = evaluate(data)
    c2.equal({axis for axis, status in assessment["axes"].items() if status["comparable"]}, {"api", "runtime"},
             "Unexpected qualified axes")
    require(not assessment["ranking_available"] and all(row["scores"] is None and row["leaders"] is None for row in assessment["scenarios"]),
            "Incomplete evidence produced a ranking")
    write(output / "observations.json", data)
    write(output / "assessment.json", assessment)
    write(output / "evidence.json", dict(
        protocol=registration["protocol"], registration_sha256=sha(PROTOCOL.read_bytes()),
        parent_source_commit=git(ROOT, "rev-parse", "HEAD"), source_manifest_sha256=manifest_digest(initial_manifest),
        matrix=dict(path=matrix_source, sha256=sha((matrix / "summary.json").read_bytes()),
                    verified_artifacts=len(index["artifacts_sha256"])),
        machine=dict(platform=platform.platform(), processor=platform.processor(), architecture=platform.machine()),
        executables={key: dict(name=exe.name, sha256=sha(exe.read_bytes())) for key, exe in executables.items()},
        runtime_condition=registration["runtime"], qualifications=qualifications,
        candidates={key: dict(**api[key], runtime=runtime[key]) for key in CANDIDATES},
        artifacts_sha256={path.relative_to(output).as_posix(): sha(path.read_bytes())
                          for path in sorted(output.rglob("*")) if path.is_file()},
    ))
    print(f"{registration['protocol']}: {sum(row['samples'] for row in runtime.values())} measured updates, "
          f"{len(CANDIDATES) * len(AXES)} qualified cells, 2 comparable axes, ranking withheld")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--matrix", type=Path, default=MATRIX)
    names = ("builder", "hybrid", "nested")
    for name in names:
        parser.add_argument(f"--{name}", type=Path, required=True)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--output", type=Path)
    mode.add_argument("--check", action="store_true")
    args = parser.parse_args()
    executables = {name: getattr(args, name).resolve(strict=True) for name in names}
    matrix = args.matrix.resolve(strict=True)
    require(matrix.is_relative_to(ROOT), "Authoring evidence must be under the repository root")
    if args.check:
        with tempfile.TemporaryDirectory(prefix="gui-phase3-evidence-") as directory:
            run(executables, matrix, Path(directory) / "result")
    else:
        run(executables, matrix, args.output.resolve())


if __name__ == "__main__":
    main()

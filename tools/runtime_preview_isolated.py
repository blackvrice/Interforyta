"""Verify accepted R4 preview input and GDI timing on a private Windows desktop."""
import argparse
import json
import os
from pathlib import Path
import subprocess
import sys

import run_experiment as runner
import runtime_components as contract
import verify_runtime_components as preview


EXPECTED_ACTIONS = ("space", "enter", "right", "escape")


def gdi_intervals(stages):
    return [{
        "operation": stage["operation"],
        "request_to_gdi": stage["phase_ns"]["gdi_complete"] - stage["phase_ns"]["request"],
        "rgb_to_gdi": stage["phase_ns"]["gdi_complete"] - stage["phase_ns"]["rgb_ready"],
    } for stage in stages]


def input_intervals(stages):
    if tuple(stage["action"] for stage in stages) != EXPECTED_ACTIONS:
        raise ValueError("Isolated preview accepted a different key sequence")
    transitions = []
    for before, after in zip(stages, stages[1:]):
        accepted = before["phase_ns"]["advance_accepted"]
        phase = after["phase_ns"]
        transitions.append({"from_operation": before["operation"], "to_operation": after["operation"],
                            "action": before["action"], "input_to_request_ns": phase["request"] - accepted,
                            "input_to_gdi_ns": phase["gdi_complete"] - accepted})
    return transitions


def run(build, configuration, qt, output):
    protocol = contract.load_protocol()
    frameworks = protocol["frameworks"]
    count = 100
    controller = build / configuration / "gui_r4_preview_isolated.exe"
    binaries = {name: preview.host_binary(build, configuration, name) for name in frameworks}
    for binary in (controller, *binaries.values()):
        if not binary.is_file():
            raise ValueError(f"Missing preview executable: {binary}")
    env = {**os.environ, "PATH": str(qt / "bin") + os.pathsep + os.environ["PATH"],
           "QT_PLUGIN_PATH": str(qt / "plugins"), "QML2_IMPORT_PATH": str(qt / "qml"), "QML_DISABLE_DISK_CACHE": "1"}
    output.mkdir(parents=True, exist_ok=False)
    jobs = []
    for offset in range(3):
        for framework in frameworks[offset:] + frameworks[:offset]:
            tag = f"round-{offset + 1}-{framework}"
            trace = output / f"{tag}.json"
            errors = output / f"{tag}.stderr.txt"
            command = [controller, binaries[framework], trace, errors]
            job = {"round": offset + 1, "framework": framework, "trace": trace.name, "stderr": errors.name}
            try:
                process = subprocess.run(command, env=env, capture_output=True, encoding="utf-8", errors="replace", timeout=85)
                if process.returncode:
                    raise ValueError(process.stderr.strip() or f"Controller returned {process.returncode}")
                data = json.loads(trace.read_text(encoding="utf-8"))
                preview.validate_window_preview(data, framework, count, protocol, require_input_timing=True)
                stages = data["preview_stages"]
                job["input_intervals_ns"] = input_intervals(stages)
                job["trace_sha256"] = runner.sha256(trace)
                job["gdi_intervals_ns"] = gdi_intervals(stages)
            except (subprocess.TimeoutExpired, OSError, ValueError, KeyError, TypeError) as error:
                job["failure"] = str(error)
            jobs.append(job)
    passed = [job for job in jobs if "failure" not in job]
    summary = {"case_id": "r4-isolated-preview-input-gdi-v2", "desktop": "private-unswitched", "input": "posted-to-child-window",
               "count": count, "configuration": configuration, "processes_passed": len(passed),
               "paint_stages_passed": sum(len(job["gdi_intervals_ns"]) for job in passed),
               "input_transitions_passed": sum(len(job["input_intervals_ns"]) for job in passed),
               "display_scanout_ms": None, "input_to_display_ms": None,
               "source_base_commit": runner.git(preview.ROOT, "rev-parse", "HEAD"),
               "controller_sha256": runner.sha256(controller),
               "executables_sha256": {name: runner.sha256(binary) for name, binary in binaries.items()}, "jobs": jobs}
    preview.write_json(output / "summary.json", summary)
    print(json.dumps({key: summary[key] for key in ("processes_passed", "paint_stages_passed", "input_transitions_passed")}))
    return 0 if len(passed) == len(jobs) else 1


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build", type=Path, required=True)
    parser.add_argument("--configuration", default="Release")
    parser.add_argument("--qt-prefix", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args(argv)
    try:
        return run(args.build.resolve(), args.configuration, args.qt_prefix.resolve(), args.output.resolve())
    except (OSError, ValueError) as error:
        print(str(error), file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())

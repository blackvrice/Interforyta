"""Verify R4 live component observations from the four windowless hosts."""
import argparse
import datetime
import json
import os
from pathlib import Path
import uuid

import run_experiment as runner
import runtime_components as contract

ROOT = Path(__file__).resolve().parents[1]
HOSTS = {
    "qt-quick": ("qt", "qml-grid-repeater-no-window"),
    "slint": ("slint", "manual-grid-slint-live-repeaters-memory-platform"),
    "dear-imgui": ("imgui", "manual-grid-imgui-item-submission"),
    "rmlui": ("rmlui", "rcss-flex-wrap-layout-only"),
}


def write_json(path, data):
    with path.open("x", encoding="utf-8", newline="\n") as stream:
        json.dump(data, stream, ensure_ascii=False, indent=2)
        stream.write("\n")


def check_job(build, configuration, output, framework, count, protocol, source):
    name, variant = HOSTS[framework]
    binary = build / "benchmarks" / "competitors" / framework / configuration / f"gui_components_{name}.exe"
    directory = output / name / str(count)
    receipt_path = directory / "process.json"
    status = runner.main([
        "--id", f"r4-headless-{name}-{count}", "--framework", framework,
        "--workload", "r4-live-component-correctness", "--configuration", configuration,
        "--timeout", "45", "--output", str(receipt_path), "--", str(binary), str(count),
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
        if (not isinstance(data, dict) or data.get("execution_mode") != "headless-correctness"
                or data.get("window_presented") is not False
                or data.get("variant") != variant):
            raise ValueError("R4 headless execution mode or adapter identity differs")
        samples = contract.validate_trace(data, framework, count, pilot=True, protocol=protocol)
        result.update(status="passed", verified_observations=len(samples))
    except (ValueError, KeyError, TypeError) as error:
        result["failure"] = str(error)
    write_json(directory / "evidence.json", result)
    return result


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build", type=Path, required=True)
    parser.add_argument("--configuration", default="Release")
    parser.add_argument("--qt-prefix", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--unique-run", action="store_true")
    args = parser.parse_args(argv)
    protocol = contract.load_protocol()
    output = args.output.resolve()
    if args.unique_run:
        now = datetime.datetime.now(datetime.timezone.utc).strftime("%Y%m%dT%H%M%SZ")
        output = output / f"{now}-{uuid.uuid4().hex[:8]}"
    output.mkdir(parents=True, exist_ok=False)

    qt = args.qt_prefix.resolve()
    os.environ["PATH"] = str(qt / "bin") + os.pathsep + os.environ.get("PATH", "")
    os.environ["QT_PLUGIN_PATH"] = str(qt / "plugins")
    os.environ["QML2_IMPORT_PATH"] = str(qt / "qml")
    os.environ["QML_DISABLE_DISK_CACHE"] = "1"
    source = runner.source_manifest(ROOT)
    jobs = []
    for job in contract.plan(protocol, pilot=True)["jobs"]:
        jobs.append(check_job(args.build.resolve(), args.configuration, output,
                              job["framework"], job["count"], protocol, source))
        if runner.source_manifest(ROOT) != source:
            break

    source_changed = runner.source_manifest(ROOT) != source
    uniform_binaries = all(
        len({job["executable_sha256"] for job in jobs
             if job["framework"] == framework and job["status"] == "passed"}) == 1
        for framework in HOSTS
    )
    passed = (not source_changed and uniform_binaries and len(jobs) == 12
              and all(job["status"] == "passed" for job in jobs))
    summary = dict(schema_version=1, artifact_kind="native-headless-correctness",
                   status="passed" if passed else "failed", source_changed_during_run=source_changed,
                   uniform_executables=uniform_binaries,
                   protocol_sha256=runner.sha256(ROOT / "fixtures/runtime-components.json"),
                   native_observations_verified=passed, foreground_matrix_verified=False,
                   ranking_allowed=False, processes=len(jobs),
                   verified_observations=sum(job["verified_observations"] for job in jobs), jobs=jobs)
    write_json(output / "summary.json", summary)
    print(json.dumps({"status": summary["status"], "summary": str(output / "summary.json")}))
    return 0 if passed else 1


if __name__ == "__main__":
    raise SystemExit(main())

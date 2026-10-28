"""Collect fresh-process R1 ready markers without treating process exit as readiness."""
import argparse
import datetime
import json
import math
import os
from pathlib import Path
import platform
import statistics
import subprocess
import threading
import time

import run_experiment as runner
from verify_settings import FRAMEWORKS, read_rgb, write_png

ROOT = Path(__file__).resolve().parents[1]
MARKER = "GRAPHICSUI_RUNTIME_READY_V1"


def distribution(values):
    if not values or any(not isinstance(x, (float, int)) or isinstance(x, bool) or not math.isfinite(x) or x <= 0 for x in values):
        raise ValueError("Positive finite observations required")
    ordered = sorted(values)
    return {"n": len(values), "min": min(values), "max": max(values), "mean": statistics.mean(values),
            "sample_stdev": statistics.stdev(values) if len(values) > 1 else None,
            **{f"p{q}": ordered[math.ceil(q * len(values) / 100) - 1] for q in (50, 95, 99)}}


def schedule(frameworks, rounds):
    return [(r, f) for r in range(rounds) for f in frameworks[r % len(frameworks):] + frameworks[:r % len(frameworks)]]


def execute(command, timeout, marker=MARKER):
    """Readers timestamp each exact complete stdout line; neither reader waits for process exit."""
    lines, errors, markers = [], [], []
    started = time.perf_counter_ns()
    proc = subprocess.Popen(command, cwd=ROOT, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
        encoding="utf-8", errors="replace", creationflags=subprocess.CREATE_NEW_PROCESS_GROUP if os.name == "nt" else 0)

    def read_stdout():
        for line in proc.stdout:
            observed = time.perf_counter_ns()
            lines.append(line)
            if line.rstrip("\r\n") == marker:
                markers.append((observed - started) / 1e6)

    def read_stderr():
        errors.extend(proc.stderr.readlines())

    readers = [threading.Thread(target=read_stdout, daemon=True), threading.Thread(target=read_stderr, daemon=True)]
    for reader in readers:
        reader.start()
    failure = None
    try:
        proc.wait(timeout=timeout)
    except subprocess.TimeoutExpired:
        failure = "timeout"
        if os.name == "nt":
            subprocess.run(["taskkill", "/PID", str(proc.pid), "/T", "/F"], capture_output=True, timeout=15)
        else:
            proc.kill()
        proc.wait(timeout=15)
    finally:
        for reader in readers:
            reader.join(timeout=15)
    elapsed = (time.perf_counter_ns() - started) / 1e6
    if any(reader.is_alive() for reader in readers):
        failure = "pipe reader did not finish"
    proc.stdout.close()
    proc.stderr.close()
    return {"exit_code": proc.returncode, "failure": failure, "stdout": "".join(lines), "stderr": "".join(errors),
            "ready_markers_ms": markers, "process_wall_ms": elapsed}


def validate(record, host, framework):
    markers = record.get("ready_markers_ms", [])
    if (record.get("exit_code") != 0 or record.get("failure") is not None or len(markers) != 1
            or record.get("source_changed_during_run") is not False or record.get("executable_changed_during_run") is not False):
        raise ValueError("Successful stable process and exactly one ready marker required")
    distribution(markers)
    distribution([record["process_wall_ms"]])
    if markers[0] > record["process_wall_ms"]:
        raise ValueError("Marker received after process accounting ended")
    expected = dict(schema_version=1, case_id="r1-launch-to-observed-update-v1", framework=framework,
        complete=True, native_visible=True, width=1440, height=900, model_latency_ms=42,
        shown_latency="Latency: 42 ms", count=100000, body_px=18, columns=4, medium_px=20,
        component_instances=4, capture_after_marker=True, gpu_ms=None, ttfi_ms=None, input_to_display_ms=None)
    if any(k not in host or host[k] != v for k, v in expected.items()) or not 1 <= host.get("rows", 0) <= 20 or host.get("ticks", 0) < 3:
        raise ValueError("Ready marker lacks the registered window/model/view contract")
    distribution([host.get("host_entry_to_observed_ms")])
    if host["host_entry_to_observed_ms"] > markers[0] + 2:
        raise ValueError("Host interval cannot exceed parent launch-to-receipt interval")


def capture(prefix):
    png = Path(str(prefix) + "-ready.png")
    raw = png if png.exists() else png.with_suffix(".ppm")
    width, height, pixels = read_rgb(raw)
    if (width, height) != (1440, 900):
        raise ValueError("Ready capture dimensions differ")
    tokens = json.loads((ROOT / "fixtures/tokens.json").read_text(encoding="utf-8"))
    for x, y, rgb in [(1430, 890, tokens["dark"]["background"]), (1400, 120, tokens["dark"]["surface"]), (273, 255, "#a778ed")]:
        if "#" + pixels[(y * width + x) * 3:(y * width + x) * 3 + 3].hex() != rgb:
            raise ValueError("Ready capture token probe differs")
    if raw.suffix == ".ppm":
        write_png(png, width, height, pixels)
    return {"path": str(png), "sha256": runner.sha256(png)}


def sample(binary, output, framework, round_index, protocol_path):
    output.mkdir(parents=True, exist_ok=False)
    prefix = output / FRAMEWORKS[framework]
    command = [str(binary), "--runtime-startup", str(prefix)]
    before = runner.source_manifest(ROOT)
    executable = runner.executable_info(str(binary), ROOT)
    record = {"schema_version": 1, "framework": framework, "round": round_index,
        "started_at": datetime.datetime.now(datetime.timezone.utc).isoformat(),
        "case_id": "r1-launch-to-observed-update-v1", "protocol_sha256": runner.sha256(protocol_path),
        "source_commit": runner.git(ROOT, "rev-parse", "HEAD"), "source_dirty": runner.git(ROOT, "status", "--porcelain"),
        "source_sha256": before, "executable": executable, "command": command,
        "dependency": json.loads((ROOT / "dependencies.lock.json").read_text(encoding="utf-8"))[framework],
        "os": platform.platform(), "configuration": "Release", "compiler": "MSVC-19.44 (declared)",
        "actual_backend": None, "vsync": "unknown", "frame_cap": None, "cold_cache": False,
        "ttfi_ms": None, "gpu_ms": None, "input_to_display_ms": None, "status": "failed"}
    try:
        record.update(execute(command, 30))
        record["source_changed_during_run"] = before != runner.source_manifest(ROOT)
        record["executable_changed_during_run"] = executable != runner.executable_info(str(binary), ROOT)
        host_path = Path(str(prefix) + "-startup.json")
        host = json.loads(host_path.read_text(encoding="utf-8"))
        validate(record, host, framework)
        record.update(status="passed", launch_to_observed_marker_ms=record["ready_markers_ms"][0],
            host_entry_to_observed_ms=host["host_entry_to_observed_ms"], host_path=str(host_path),
            host_sha256=runner.sha256(host_path), capture=capture(prefix))
    except (OSError, ValueError, KeyError, TypeError) as error:
        record["status"] = "failed"
        record["validation_failure"] = str(error)
    with (output / "receipt.json").open("x", encoding="utf-8") as stream:
        json.dump(record, stream, ensure_ascii=False, indent=2)
        stream.write("\n")
    print(json.dumps({"framework": framework, "round": round_index, "status": record["status"],
        "launch_ms": record.get("launch_to_observed_marker_ms"), "output": str(output)}), flush=True)
    return record


def summarize(records, rounds):
    results = []
    for framework in FRAMEWORKS:
        group = [r for r in records if r["framework"] == framework]
        passed = [r for r in group if r["status"] == "passed"]
        result = {"framework": framework, "attempts": len(group), "passed": len(passed), "expected": rounds,
                  "excluded_failures": [r["round"] for r in group if r["status"] != "passed"]}
        for metric in ("launch_to_observed_marker_ms", "host_entry_to_observed_ms"):
            result[metric] = distribution([r[metric] for r in passed]) if passed else None
        results.append(result)
    return {"schema_version": 1, "status": "passed" if all(r["passed"] == rounds and r["attempts"] == rounds for r in results) else "failed",
            "results": results, "ranking_allowed": False, "ttfi_ms": None, "gpu_ms": None,
            "scope": "Fresh process to adapter-observed update marker; not displayed pixels or CPU frame/GPU cost"}


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--qt-prefix", type=Path, required=True)
    parser.add_argument("--pilot", action="store_true", help="One process per framework for instrumentation correctness; excluded from registered 10-round run")
    args = parser.parse_args(argv)
    dirty = runner.git(ROOT, "status", "--porcelain", "--", *runner.SOURCE_DIRS, *runner.SOURCE_FILES)
    if dirty is None or dirty:
        raise ValueError("Commit instrumentation source before collecting R1 samples")
    protocol_path = ROOT / "fixtures/runtime-startup.json"
    protocol = json.loads(protocol_path.read_text(encoding="utf-8"))
    if protocol["marker"] != MARKER or protocol["rounds"] != 10 or protocol["frameworks"] != list(FRAMEWORKS):
        raise ValueError("Unexpected startup protocol")
    output = args.output.resolve()
    output.mkdir(parents=True, exist_ok=False)
    qt = args.qt_prefix.resolve()
    os.environ["PATH"] = str(qt / "bin") + os.pathsep + os.environ.get("PATH", "")
    os.environ["QT_PLUGIN_PATH"] = str(qt / "plugins")
    os.environ["QML2_IMPORT_PATH"] = str(qt / "qml")
    manifest = runner.source_manifest(ROOT)
    records = []
    rounds = 1 if args.pilot else protocol["rounds"]
    for round_index, framework in schedule(protocol["frameworks"], rounds):
        binary = (args.build / "benchmarks/competitors" / framework / "Release" / ("gui_competitor_" + FRAMEWORKS[framework] + ".exe")).resolve()
        records.append(sample(binary, output / f"round-{round_index+1:02d}" / FRAMEWORKS[framework], framework, round_index + 1, protocol_path))
        if runner.source_manifest(ROOT) != manifest:
            break
    summary = summarize(records, rounds)
    summary["source_changed_during_matrix"] = manifest != runner.source_manifest(ROOT)
    summary["uniform_executables"] = all(len({r["executable"]["sha256"] for r in records if r["framework"] == framework}) == 1 for framework in FRAMEWORKS)
    if summary["source_changed_during_matrix"] or not summary["uniform_executables"]:
        summary["status"] = "invalid"
    summary.update(pilot=args.pilot, protocol_sha256=runner.sha256(protocol_path),
        environment_path="benchmarks/results/environments/windows-2026-10-27-hardware.json",
        environment_sha256=runner.sha256(ROOT / "benchmarks/results/environments/windows-2026-10-27-hardware.json"))
    with (output / "summary.json").open("x", encoding="utf-8") as stream:
        json.dump(summary, stream, ensure_ascii=False, indent=2)
        stream.write("\n")
    print(json.dumps({"status": summary["status"], "summary": str(output / "summary.json")}), flush=True)
    return 0 if summary["status"] == "passed" else 1


if __name__ == "__main__":
    raise SystemExit(main())

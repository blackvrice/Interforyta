"""Prospective change-trial markers and immutable attempt receipts. No retrospective timing."""
import argparse
import datetime
import json
from pathlib import Path
import platform
import sys
import time

import run_experiment as runner

SCOPES = {name: "benchmarks/competitors/" + name + "/" for name in ("qt-quick", "slint", "dear-imgui", "rmlui")}


def stamp():
    return {"utc": datetime.datetime.now(datetime.timezone.utc).isoformat(), "monotonic_ns": time.monotonic_ns(),
            "wall_ns": time.time_ns(), "host": platform.node()}


def put(path, data):
    with path.open("x", encoding="utf-8") as stream:
        json.dump(data, stream, ensure_ascii=False, indent=2)
        stream.write("\n")


def events(directory):
    result, previous = [], None
    for i, path in enumerate(sorted(directory.glob("event-*.json"))):
        item = json.loads(path.read_text(encoding="utf-8"))
        if path.name != f"event-{i:04d}.json" or item["sequence"] != i or item["previous_sha256"] != previous:
            raise ValueError("Trial event sequence/hash mismatch")
        result.append(item)
        previous = runner.sha256(path)
    return result


def append(directory, kind, data):
    history = events(directory)
    previous = runner.sha256(directory / f"event-{len(history)-1:04d}.json") if history else None
    entry = {"sequence": len(history), "previous_sha256": previous, "kind": kind, "clock": stamp(), **data}
    put(directory / f"event-{len(history):04d}.json", entry)
    return entry


def active(directory):
    history = events(directory)
    if not history or history[0]["kind"] != "begin" or history[-1]["kind"] in ("finish", "abandon"):
        raise ValueError("A live prospective begin marker is required")
    return history


def elapsed_seconds(start, now):
    elapsed = (now["monotonic_ns"] - start["monotonic_ns"]) / 1e9
    wall_elapsed = (now["wall_ns"] - start["wall_ns"]) / 1e9
    if now["host"] != start["host"] or elapsed < 0 or abs(elapsed - wall_elapsed) > 5:
        raise ValueError("Clock/host discontinuity; do not report a retrospective TTM")
    return elapsed


def begin(root, directory, framework, protocol, binary):
    # Documents may contain unrelated user changes; source must be committed before arming.
    paths = [*runner.SOURCE_DIRS, *runner.SOURCE_FILES]
    dirty = runner.git(root, "status", "--porcelain", "--", *paths)
    if dirty:
        raise ValueError("Commit shared preparation and prior implementation source before beginning")
    data = json.loads(protocol.read_text(encoding="utf-8"))
    if framework not in data["framework_order"] or not binary.is_file():
        raise ValueError("Unknown framework or missing baseline executable")
    directory.mkdir(parents=True, exist_ok=False)
    return append(directory, "begin", {"schema_version": 1, "framework": framework,
        "protocol": str(protocol), "protocol_sha256": runner.sha256(protocol), "case_id": data["case_id"],
        "head": runner.git(root, "rev-parse", "HEAD"), "source_before": runner.source_manifest(root),
        "baseline_executable": runner.executable_info(str(binary), root), "binary": str(binary),
        "scope": SCOPES[framework], "cohort": data["cohort"], "ttm_scope": data["timing_scope"],
        "active_edit_s": None, "shared_preparation_s": None, "ranking_allowed": False})


def attempt(root, directory, kind, command):
    history = active(directory)
    if history[-1]["kind"] == "attempt-start":
        raise ValueError("Previous attempt has no completion marker; abandon instead of concealing it")
    start = history[0]
    number = sum(e["kind"] == "attempt-start" for e in history) + 1
    output = directory / f"attempt-{number:03d}.json"
    append(directory, "attempt-start", {"attempt_kind": kind, "command": command, "receipt": output.name})
    code = runner.main(["--id", f"{directory.name}-{kind}-{number}", "--framework", start["framework"],
        "--workload", "m1-prospective-" + kind, "--configuration", "Release", "--compiler", "MSVC-19.44",
        "--timeout", "180", "--output", str(output), "--", *command], workspace=root)
    record = json.loads(output.read_text(encoding="utf-8"))
    append(directory, "attempt-end", {"attempt_kind": kind, "receipt": output.name,
        "receipt_sha256": runner.sha256(output), "status": record["status"],
        "process_wall_ms": record["process_wall_ms"], "target_executable": runner.executable_info(start["binary"], root)})
    return code


def finish(root, directory, evidence):
    import verify_m1
    history = active(directory)
    start = history[0]
    if history[-1]["kind"] != "attempt-end" or history[-1]["attempt_kind"] != "acceptance" or history[-1]["status"] != "passed":
        raise ValueError("Finish requires a completed passing acceptance attempt")
    if runner.sha256(Path(start["protocol"])) != start["protocol_sha256"]:
        raise ValueError("Protocol changed while the trial was active")
    current = runner.source_manifest(root)
    changed = sorted(p for p in set(current) | set(start["source_before"]) if current.get(p) != start["source_before"].get(p))
    if not changed or any(not p.startswith(start["scope"]) for p in changed):
        raise ValueError("Trial must change only its registered framework source; shared edits invalidate it")
    if not evidence.resolve().is_relative_to(directory.resolve()):
        raise ValueError("Evidence must be retained inside this trial")
    data = verify_m1.validate_evidence(evidence)
    record = json.loads(Path(data["ui_receipt"]).read_text(encoding="utf-8"))
    if record["framework"] != start["framework"] or record["source_sha256"] != current:
        raise ValueError("Acceptance does not describe the final source")
    if record["executable"] != runner.executable_info(start["binary"], root):
        raise ValueError("Accepted executable differs from the current target")
    for event in history:
        if event["kind"] == "attempt-end" and runner.sha256(directory / event["receipt"]) != event["receipt_sha256"]:
            raise ValueError("Attempt receipt was modified")
    now = stamp()
    elapsed = elapsed_seconds(start["clock"], now)
    counts = []
    for path in changed:
        if path not in start["source_before"]:
            added, removed = len((root / path).read_bytes().splitlines()), 0
        else:
            output = runner.git(root, "diff", "--numstat", start["head"], "--", path)
            fields = output.split("\t")
            added, removed = (int(fields[0]), int(fields[1])) if len(fields) >= 3 and fields[0] != "-" else (None, None)
        counts.append({"path": path, "added_lines": added, "removed_lines": removed})
    return append(directory, "finish", {"clock": now, "ttm_s": elapsed, "active_edit_s": None, "source_after": current,
        "evidence": str(evidence), "evidence_sha256": runner.sha256(evidence), "files": counts,
        "attempts": [{"kind": e["attempt_kind"], "status": e["status"], "process_wall_ms": e["process_wall_ms"]} for e in history if e["kind"] == "attempt-end"],
        "limitations": ["single sequential AI-assisted integration run; no ranking", "shared preparation and prior learning excluded", "elapsed wall time includes reasoning, tools, waits and review; not active edit time"]})


def main(argv=None):
    root = Path(__file__).resolve().parents[1]
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("action", choices=["begin", "attempt", "finish", "abandon", "view"])
    p.add_argument("--directory", type=Path, required=True)
    p.add_argument("--framework", choices=list(SCOPES))
    p.add_argument("--protocol", type=Path, default=root / "fixtures/m1-dashboard.json")
    p.add_argument("--binary", type=Path)
    p.add_argument("--kind", choices=["build", "acceptance"])
    p.add_argument("--evidence", type=Path)
    p.add_argument("--reason")
    raw = list(sys.argv[1:] if argv is None else argv)
    split = raw.index("--") if "--" in raw else len(raw)
    command = raw[split + 1:]
    a = p.parse_args(raw[:split])
    directory = a.directory.resolve()
    if not directory.is_relative_to(root / "benchmarks/results/m1"):
        p.error("Trial directory must be below benchmarks/results/m1")
    if a.action == "begin":
        if not a.framework or not a.binary:
            p.error("begin requires framework and baseline binary")
        result = begin(root, directory, a.framework, a.protocol.resolve(), a.binary.resolve())
    elif a.action == "attempt":
        if not a.kind or not command:
            p.error("attempt requires kind and command")
        return attempt(root, directory, a.kind, command)
    elif a.action == "finish":
        if not a.evidence:
            p.error("finish requires acceptance evidence")
        result = finish(root, directory, a.evidence.resolve())
    elif a.action == "abandon":
        active(directory)
        if not a.reason:
            p.error("abandon requires a reason")
        result = append(directory, "abandon", {"reason": a.reason, "ttm_s": None})
    else:
        result = events(directory)
    print(json.dumps(result, ensure_ascii=False))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

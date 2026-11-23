"""Record prospective first-implementation checkpoints and audit retained evidence."""
import argparse
from contextlib import contextmanager
import json
from pathlib import Path
import sys

import change_trial as journal
import run_experiment as runner


ROOT = Path(__file__).resolve().parents[1]
PROTOCOL = ROOT / "fixtures/first-implementation.json"
CHECKPOINTS = ("install-ready", "learning-ready", "first-display", "first-interaction", "feature-complete")
METRICS = ("ttfa_s", "ttfi_s", "tfc_s")
MODES = ("prospective", "rehearsal")
SETUPS = ("clean", "cached")


def read(path):
    return json.loads(path.read_text(encoding="utf-8"))


@contextmanager
def writer(directory):
    lock = directory / "writer.lock"
    with lock.open("x", encoding="utf-8") as stream:
        stream.write("first_implementation\n")
    try:
        yield
    finally:
        lock.unlink()


def begin(directory, framework, mode, setup, operator):
    registration = read(PROTOCOL)
    lockfile = ROOT / "dependencies.lock.json"
    if framework not in registration["frameworks"] or mode not in MODES or setup not in SETUPS or not operator.strip():
        raise ValueError("Choose a registered framework, mode, setup and operator alias")
    if tuple(registration["checkpoints"]) != CHECKPOINTS:
        raise ValueError("Unexpected registration checkpoint order")
    directory.mkdir(parents=True, exist_ok=False)
    with writer(directory):
        return journal.append(directory, "begin", {
            "registration": registration, "registration_sha256": runner.sha256(PROTOCOL),
            "framework": framework, "dependency": read(lockfile)[framework],
            "dependency_lock_sha256": runner.sha256(lockfile), "host_source_commit": runner.git(ROOT, "rev-parse", "HEAD"),
            "mode": mode, "setup": setup, "operator": operator,
        })


def evidence_file(directory, relative):
    path = Path(relative)
    base = (directory / "evidence").resolve()
    candidate = (directory / path).resolve()
    if (path.is_absolute() or path.drive or ".." in path.parts or not path.parts
            or path.parts[0] != "evidence" or not base.is_relative_to(directory.resolve())
            or not candidate.is_relative_to(base) or not candidate.is_file()):
        raise ValueError("Evidence must be a retained file under the trial evidence directory")
    return candidate


def observation(directory, relative, expected, checks):
    path = evidence_file(directory, relative)
    record = read(path)
    results = record["checks"]
    if record["checkpoint"] != expected or not record["note"].strip():
        raise ValueError("Observation must name the next checkpoint and describe what happened")
    if not isinstance(results, dict) or results.keys() != set(checks) or any(type(value) is not bool for value in results.values()):
        raise ValueError("Observation must contain one boolean per registered check")
    if not isinstance(record["files"], list):
        raise ValueError("Supporting files must be listed as trial-relative paths")
    files = [Path(name).as_posix() for name in record["files"]]
    if not files or len(set(files)) != len(files) or path in [evidence_file(directory, name) for name in files]:
        raise ValueError("Attach at least one distinct supporting file")
    return {"checkpoint": expected, "passed": all(results.values()), "evidence": relative,
            "evidence_sha256": runner.sha256(path),
            "files_sha256": {name: runner.sha256(evidence_file(directory, name)) for name in files}}


def audit(directory):
    history = journal.events(directory)
    if not history or history[0]["kind"] != "begin":
        raise ValueError("A prospective begin marker is required")
    start = history[0]
    checkpoints = start["registration"]["checkpoints"]
    if tuple(checkpoints) != CHECKPOINTS or start["framework"] not in start["registration"]["frameworks"]:
        raise ValueError("Unexpected registration")
    if start["mode"] not in MODES or start["setup"] not in SETUPS:
        raise ValueError("Unexpected mode or setup")
    elapsed = {}
    evidence_used = set()
    rejected = 0
    stop_reason = None
    previous_clock = start["clock"]
    for event in history[1:]:
        journal.elapsed_seconds(previous_clock, event["clock"])
        previous_clock = event["clock"]
        if len(elapsed) == len(CHECKPOINTS) or stop_reason is not None:
            raise ValueError("Trial has records after its terminal event")
        if event["kind"] == "abandon" and event["reason"].strip():
            stop_reason = event["reason"]
            continue
        if event["kind"] != "observation":
            raise ValueError("Unexpected trial event")
        expected = CHECKPOINTS[len(elapsed)]
        relative = event["evidence"]
        evidence_path = evidence_file(directory, relative)
        if evidence_path in evidence_used:
            raise ValueError("Each observation needs its own evidence record")
        evidence_used.add(evidence_path)
        actual = observation(directory, relative, expected, checkpoints[expected])
        if any(type(event[key]) is not type(value) or event[key] != value for key, value in actual.items()):
            raise ValueError("Recorded observation or evidence hash mismatch")
        if actual["passed"]:
            elapsed[expected] = journal.elapsed_seconds(start["clock"], event["clock"])
        else:
            rejected += 1
    return start, elapsed, evidence_used, rejected, stop_reason


def record(directory, evidence=None, reason=None):
    with writer(directory):
        start, elapsed, evidence_used, _, stop_reason = audit(directory)
        if len(elapsed) == len(CHECKPOINTS) or stop_reason is not None:
            raise ValueError("Trial is already closed")
        clock = journal.stamp()
        journal.elapsed_seconds(journal.events(directory)[-1]["clock"], clock)
        journal.elapsed_seconds(start["clock"], clock)
        if evidence is None:
            if not reason or not reason.strip():
                raise ValueError("An abandonment reason is required")
            return journal.append(directory, "abandon", {"clock": clock, "reason": reason})
        path = evidence_file(directory, evidence)
        if path in evidence_used:
            raise ValueError("Each observation needs its own evidence record")
        expected = CHECKPOINTS[len(elapsed)]
        verified = observation(directory, path.relative_to(directory.resolve()).as_posix(), expected,
                               start["registration"]["checkpoints"][expected])
        return journal.append(directory, "observation", {"clock": clock, **verified})


def summary(directory):
    start, elapsed, _, rejected, stop_reason = audit(directory)
    install = elapsed.get("install-ready")
    implementation = elapsed.get("learning-ready")
    timings = {name: elapsed[step] - implementation if step in elapsed else None
               for name, step in zip(METRICS, CHECKPOINTS[2:])}
    rehearsal = start["mode"] == "rehearsal"
    status = "abandoned" if stop_reason is not None else "complete" if len(elapsed) == len(CHECKPOINTS) else "active"
    return {"case_id": start["registration"]["case_id"], "framework": start["framework"], "mode": start["mode"],
            "setup": start["setup"], "status": status, "stop_reason": stop_reason,
            "checkpoints_passed": list(elapsed), "rejected_observations": rejected,
            "setup_to_ready_s": install, "learning_s": implementation - install if implementation is not None else None,
            "clean_install_s": install if start["setup"] == "clean" and not rehearsal else None,
            "metrics": dict.fromkeys(METRICS) if rehearsal else timings,
            "rehearsal_implementation_s": timings if rehearsal else None,
            "ranking_allowed": False}


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--directory", type=Path, required=True)
    commands = parser.add_subparsers(dest="action", required=True)
    start = commands.add_parser("begin")
    start.add_argument("--framework", required=True, choices=read(PROTOCOL)["frameworks"])
    start.add_argument("--mode", required=True, choices=MODES)
    start.add_argument("--setup", required=True, choices=SETUPS)
    start.add_argument("--operator", required=True)
    commands.add_parser("observe").add_argument("evidence", help="Path relative to the trial directory")
    commands.add_parser("abandon").add_argument("reason")
    commands.add_parser("summary")
    args = parser.parse_args(argv)
    try:
        if args.action == "begin":
            result = begin(args.directory, args.framework, args.mode, args.setup, args.operator)
        elif args.action == "observe":
            result = record(args.directory, evidence=args.evidence)
        elif args.action == "abandon":
            result = record(args.directory, reason=args.reason)
        else:
            result = summary(args.directory)
    except (OSError, ValueError, KeyError, AttributeError, TypeError) as error:
        print(str(error), file=sys.stderr)
        return 2
    print(json.dumps(result, ensure_ascii=True))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

"""Capture reproducible process receipts, without substituting wall time for UI/GPU time."""
import argparse
import datetime
import hashlib
import json
import platform
import os
import shutil
import signal
import subprocess
import time
from pathlib import Path

SOURCE_DIRS = ("include", "src", "cmake", "tools", "tests", "prototypes", "fixtures", "benchmarks/competitors")
SOURCE_FILES = ("CMakeLists.txt", "CMakePresets.json", "dependencies.lock.json")


def sha256(path):
    digest = hashlib.sha256()
    with Path(path).open("rb") as f:
        for block in iter(lambda: f.read(1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


def source_manifest(root):
    paths = [root / f for f in SOURCE_FILES if (root / f).is_file()]
    for directory in SOURCE_DIRS:
        paths.extend(p for p in (root / directory).rglob("*") if p.is_file()
                     and "__pycache__" not in p.parts and p.suffix != ".pyc")
    return {p.relative_to(root).as_posix(): sha256(p) for p in sorted(paths)}


def git(root, *args):
    try:
        r = subprocess.run(["git", "-C", str(root), *args], capture_output=True,
                           encoding="utf-8", errors="replace", timeout=30)
        return r.stdout.strip() if r.returncode == 0 else None
    except (OSError, subprocess.TimeoutExpired):
        return None


def executable_info(command, root):
    path = root / command
    if not path.is_file():
        found = shutil.which(command)
        path = Path(found) if found else None
    return {"path": str(path.resolve()) if path else None, "sha256": sha256(path) if path else None}


def execute(command, root, timeout):
    options = {"creationflags": subprocess.CREATE_NEW_PROCESS_GROUP} if os.name == "nt" else {"start_new_session": True}
    try:
        proc = subprocess.Popen(command, cwd=root, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                                encoding="utf-8", errors="replace", **options)
    except OSError as e:
        return None, "", "", str(e)
    try:
        out, err = proc.communicate(timeout=timeout)
        return proc.returncode, out, err, None
    except subprocess.TimeoutExpired:
        if os.name == "nt":
            subprocess.run(["taskkill", "/PID", str(proc.pid), "/T", "/F"], capture_output=True, timeout=15)
        else:
            try:
                os.killpg(proc.pid, signal.SIGKILL)
            except ProcessLookupError:
                pass
        out, err = proc.communicate(timeout=15)
        return None, out, err, "timeout"


def main(argv=None, *, workspace=None):
    root = Path(workspace or Path(__file__).resolve().parents[1]).resolve()
    lock = json.loads((root / "dependencies.lock.json").read_text(encoding="utf-8"))
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--id", required=True)
    p.add_argument("--framework", required=True, choices=["graphics-ui", *(k for k, v in lock.items() if isinstance(v, dict))])
    p.add_argument("--workload", required=True)
    p.add_argument("--output", required=True, type=Path)
    p.add_argument("--timeout", type=float, default=120)
    p.add_argument("--configuration")
    p.add_argument("--compiler")
    p.add_argument("--environment", type=Path)
    p.add_argument("--backend", help="Requested backend; actual backend must be observed separately")
    p.add_argument("--vsync", choices=["on", "off", "unknown"], default="unknown")
    p.add_argument("--frame-cap", type=float)
    p.add_argument("command", nargs=argparse.REMAINDER)
    a = p.parse_args(argv)
    command = a.command[1:] if a.command[:1] == ["--"] else a.command
    if not command or not (0 < a.timeout < float("inf")):
        p.error("A command and finite positive timeout are required")
    if a.frame_cap is not None and not (0 < a.frame_cap < float("inf")):
        p.error("Frame cap must be finite and positive when supplied")
    output = a.output if a.output.is_absolute() else root / a.output
    environment = None
    if a.environment:
        path = a.environment if a.environment.is_absolute() else root / a.environment
        environment = {"path": str(path), "sha256": sha256(path), "data": json.loads(path.read_text(encoding="utf-8"))}
    before = source_manifest(root)
    executable = executable_info(command[0], root)
    source_commit = git(root, "rev-parse", "HEAD")
    source_dirty = git(root, "status", "--porcelain")
    output.parent.mkdir(parents=True, exist_ok=True)
    try:
        stream = output.open("x", encoding="utf-8")
    except FileExistsError:
        p.error("Output exists; preserve old runs and choose a new filename")
    with stream:
        started_at = datetime.datetime.now(datetime.timezone.utc).isoformat()
        t0 = time.perf_counter()
        code, stdout, stderr, failure = execute(command, root, a.timeout)
        elapsed = (time.perf_counter() - t0) * 1000
        changed = before != source_manifest(root)
        binary_changed = executable != executable_info(command[0], root)
        status = "invalid" if changed or binary_changed else "passed" if code == 0 else "failed"
        record = {"schema_version": 2, "experiment_id": a.id, "started_at": started_at,
                  "finished_at": datetime.datetime.now(datetime.timezone.utc).isoformat(),
                  "framework": a.framework, "dependency": lock.get(a.framework), "workload": a.workload,
                  "source_commit": source_commit, "source_dirty": source_dirty,
                  "source_sha256": before, "source_changed_during_run": changed,
                  "executable": executable, "executable_changed_during_run": binary_changed,
                  "fixture_sha256": {k: v for k, v in before.items() if k.startswith("fixtures/")},
                  "configuration": a.configuration, "compiler": a.compiler, "environment": environment,
                  "requested_backend": a.backend, "actual_backend": None,
                  "vsync": a.vsync, "frame_cap": a.frame_cap,
                  "os": platform.platform(), "command": command, "status": status,
                  "exit_code": code, "process_wall_ms": elapsed, "stdout": stdout, "stderr": stderr,
                  "failure": failure, "metrics": {"gpu_ms": None, "input_to_display_ms": None,
                  "ttfa_s": None, "ttfi_s": None, "tfc_s": None, "ttm_s": None, "memory_bytes": None},
                  "limitations": ["process_wall_ms includes process startup and exit; it is not UI frame time or first-interactive latency",
                                  "GPU, display latency and productivity milestones require independent instrumentation",
                                  "Compiler/configuration/backend options are declared metadata, not runtime backend detection"]}
        json.dump(record, stream, indent=2, ensure_ascii=False)
        stream.write("\n")
    print(json.dumps({"status": status, "process_wall_ms": elapsed, "output": str(output)}))
    return 0 if status == "passed" else 1


if __name__ == "__main__":
    raise SystemExit(main())

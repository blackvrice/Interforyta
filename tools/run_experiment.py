"""Time a real command; preserve outputs and absent metrics rather than inventing them."""
import argparse
import datetime
import hashlib
import json
import platform
import subprocess
import time
from pathlib import Path

root = Path(__file__).resolve().parents[1]
p = argparse.ArgumentParser()
p.add_argument("--id", required=True)
p.add_argument("--framework", required=True)
p.add_argument("--workload", required=True)
p.add_argument("--output", required=True, type=Path)
p.add_argument("--timeout", type=float, default=120)
p.add_argument("command", nargs=argparse.REMAINDER)
a = p.parse_args()
cmd = a.command[1:] if a.command[:1] == ["--"] else a.command
if not cmd:
    p.error("Command required after --")
if a.output.exists():
    p.error("Output exists; preserve old runs and choose a new filename")
def git(*args):
    r = subprocess.run(["git", "-C", str(root), *args], capture_output=True, text=True)
    return r.stdout.strip() if r.returncode == 0 else None
fixtures = {f.name: hashlib.sha256(f.read_bytes()).hexdigest() for f in sorted((root / "fixtures").glob("*.json"))}
lock = json.loads((root / "dependencies.lock.json").read_text())
started_at = datetime.datetime.now(datetime.timezone.utc).isoformat()
t0 = time.perf_counter()
try:
    r = subprocess.run(cmd, cwd=root, capture_output=True, encoding="utf-8", errors="replace", timeout=a.timeout)
    code, stdout, stderr, failure = r.returncode, r.stdout, r.stderr, None
except subprocess.TimeoutExpired as e:
    code, stdout, stderr, failure = None, str(e.stdout or ""), str(e.stderr or ""), "timeout"
except OSError as e:
    code, stdout, stderr, failure = None, "", "", str(e)
elapsed = (time.perf_counter() - t0) * 1000
record = {"schema_version": 1, "experiment_id": a.id, "started_at": started_at,
          "framework": a.framework, "dependency": lock.get(a.framework), "workload": a.workload,
          "source_commit": git("rev-parse", "HEAD"), "source_dirty": git("status", "--porcelain"),
          "fixture_sha256": fixtures, "os": platform.platform(), "command": cmd,
          "status": "passed" if code == 0 else "failed", "exit_code": code,
          "process_wall_ms": elapsed, "stdout": stdout, "stderr": stderr, "failure": failure,
          "metrics": {"gpu_ms": None, "input_to_display_ms": None, "ttfa_s": None, "ttfi_s": None, "tfc_s": None, "ttm_s": None, "memory_bytes": None},
          "limitations": ["process_wall_ms includes process startup and exit; it is not UI frame time or first-interactive latency", "GPU, display latency and productivity milestones require independent instrumentation"]}
a.output.parent.mkdir(parents=True, exist_ok=True)
a.output.write_text(json.dumps(record, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
print(json.dumps({"status": record["status"], "process_wall_ms": elapsed, "output": str(a.output)}))
raise SystemExit(0 if code == 0 else 1)

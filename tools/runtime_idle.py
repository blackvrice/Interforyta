"""R3 CPU/resource windows with state validation and shared-memory GUI counters; OS wakeups stay null."""
import argparse
import csv
import datetime
import json
import math
import mmap
import os
import platform
from pathlib import Path
import statistics
import struct
import subprocess
import threading
import time
import uuid

import run_experiment as runner
from runtime_startup import capture
from verify_settings import FRAMEWORKS

ROOT = Path(__file__).resolve().parents[1]
STATES = ["foreground", "background", "minimized"]
COUNTERS = ["magic", "schema", "pid", "render_hooks", "qt_gui_awake", "ready", "awake_supported",
            "render_supported", "message_dequeues", "gui_thread", "focus_granted"]
MARKER = "GRAPHICSUI_IDLE_READY_V1"


def decode_counter(data, pid):
    values = dict(zip(COUNTERS, struct.unpack_from("<11Q", data)))
    if (values["magic"] != 0x47554949444C4531 or values["schema"] != 1 or values["pid"] != pid
            or values["ready"] != 1 or not values["gui_thread"]
            or any(values[k] not in (0, 1) for k in ("awake_supported", "render_supported", "focus_granted"))):
        raise ValueError("R3 counter ABI/readiness/PID mismatch")
    return values


def matches(state, actual):
    return actual.get("owned") is True and actual.get("visible") is True and (
        (state == "foreground" and actual.get("minimized") is False and actual.get("foreground") == "target") or
        (state == "background" and actual.get("minimized") is False and actual.get("foreground") == "anchor") or
        (state == "minimized" and actual.get("minimized") is True and actual.get("foreground") == "anchor"))


def resource_delta(start, end, cpus):
    if not isinstance(cpus, int) or cpus <= 0:
        raise ValueError("Active logical processor count required")
    elapsed = (end["perf_ns"] - start["perf_ns"]) / 1e9
    if not math.isfinite(elapsed) or elapsed <= 0:
        raise ValueError("R3 elapsed time invalid")
    for key in ("kernel_100ns", "user_100ns"):
        if end[key] < start[key]:
            raise ValueError("R3 process CPU counter regressed")
    for key in ("pid", "gui_thread", "awake_supported", "render_supported", "ready"):
        if start["counter"][key] != end["counter"][key]:
            raise ValueError("R3 counter identity/capability changed")
    delta = {}
    for key in ("render_hooks", "qt_gui_awake", "message_dequeues"):
        value = end["counter"][key] - start["counter"][key]
        if value < 0:
            raise ValueError("R3 GUI counter regressed")
        delta[key] = value
    cpu_ms = ((end["kernel_100ns"]-start["kernel_100ns"]) + (end["user_100ns"]-start["user_100ns"])) / 10000
    for item in (start, end):
        if item["working_set_bytes"] < 0 or item["lifetime_peak_working_set_bytes"] < item["working_set_bytes"]:
            raise ValueError("R3 current/peak memory counters invalid")
    return dict(elapsed_s=elapsed, cpu_ms=cpu_ms, cpu_one_core_percent=cpu_ms / (elapsed * 10),
        cpu_system_capacity_percent=cpu_ms / (elapsed * 10 * cpus), message_dequeues=delta["message_dequeues"],
        message_dequeues_hz=delta["message_dequeues"]/elapsed,
        render_hooks=delta["render_hooks"] if start["counter"]["render_supported"] else None,
        render_hooks_hz=delta["render_hooks"]/elapsed if start["counter"]["render_supported"] else None,
        qt_gui_awake=delta["qt_gui_awake"] if start["counter"]["awake_supported"] else None,
        qt_gui_awake_hz=delta["qt_gui_awake"]/elapsed if start["counter"]["awake_supported"] else None,
        working_set_start_bytes=start["working_set_bytes"], working_set_end_bytes=end["working_set_bytes"],
        process_lifetime_peak_working_set_end_bytes=end["lifetime_peak_working_set_bytes"],
        os_thread_wakeups=None, gpu_ms=None)


def describe(values):
    if not values or any(not isinstance(v, (float, int)) or isinstance(v, bool) or not math.isfinite(v) or v < 0 for v in values):
        raise ValueError("R3 finite nonnegative samples required")
    return dict(n=len(values), median=statistics.median(values), min=min(values), max=max(values),
        mean=statistics.mean(values), sample_stdev=statistics.stdev(values) if len(values)>1 else None)


def validate_window(window, seconds, thread):
    if window["metrics"]["elapsed_s"] < seconds or window["metrics"]["elapsed_s"] > seconds + 2:
        raise ValueError("R3 incomplete or excessively delayed observation window")
    polls = window["state_polls"]
    if len(polls) < math.floor(seconds / 0.1) or any(not matches(window["state"], p) or p.get("thread") != thread for p in polls):
        raise ValueError("R3 native window state/thread was not maintained")
    if any(b["perf_ns"] <= a["perf_ns"] or b["perf_ns"]-a["perf_ns"] > 1_000_000_000 for a,b in zip(polls,polls[1:])):
        raise ValueError("R3 state observation gap exceeds one second")


def observe(win, process, handle, shared, hwnd, anchor, state, seconds, settle, cpus):
    window = dict(state=state, status="failed", observation_complete=False, state_polls=[])
    def snapshot():
        value = win.resources(handle)
        value["counter"] = decode_counter(shared[:88], process.pid)
        value["perf_ns"] = time.perf_counter_ns()
        return value
    try:
        window["transition"] = win.transition(hwnd, process.pid, anchor, state, matches)
        deadline = time.perf_counter() + settle
        while time.perf_counter() < deadline:
            win.pump()
            time.sleep(0.05)
        window["start"] = snapshot()
        next_poll = time.perf_counter()
        deadline = next_poll + seconds
        while True:
            if process.poll() is not None:
                raise ValueError("R3 target exited during idle window")
            win.pump()
            actual = win.state(hwnd, process.pid, anchor)
            actual["perf_ns"] = time.perf_counter_ns()
            window["state_polls"].append(actual)
            if time.perf_counter() >= deadline:
                break
            next_poll += 0.1
            time.sleep(max(0,min(next_poll,deadline)-time.perf_counter()))
        window["end"] = snapshot()
        window["metrics"] = resource_delta(window["start"], window["end"], cpus)
        window["observation_complete"] = True
        validate_window(window, seconds, window["start"]["counter"]["gui_thread"])
        window["status"] = "passed"
    except Exception as error:
        window["failure"] = type(error).__name__+": "+str(error)
        if "start" in window and "end" not in window:
            try:
                window["end"] = snapshot()
                window["metrics"] = resource_delta(window["start"], window["end"], cpus)
            except Exception as snapshot_error:
                window["end_snapshot_error"] = type(snapshot_error).__name__+": "+str(snapshot_error)
    window["process_exit_code_at_end"] = process.poll()
    print(json.dumps({"state": state, "status": window["status"], "cpu_one_core_percent": window.get("metrics",{}).get("cpu_one_core_percent"), "failure": window.get("failure")}), flush=True)
    return window


def collect(binary, output, framework, round_index, pilot, protocol):
    from runtime_idle_win32 import Win32
    win = Win32()
    output.mkdir(parents=True, exist_ok=False)
    mapping = "Local\\GraphicsUI-R3-" + uuid.uuid4().hex
    shared = mmap.mmap(-1, 4096, tagname=mapping, access=mmap.ACCESS_WRITE)
    prefix = output / FRAMEWORKS[framework]
    command = [str(binary), "--runtime-idle", str(prefix), mapping, str(os.getpid())]
    before = runner.source_manifest(ROOT)
    executable = runner.executable_info(str(binary), ROOT)
    result = dict(schema_version=1, framework=framework, round=round_index, pilot=pilot, status="failed", integrity_passed=False, windows=[],
        started_at=datetime.datetime.now(datetime.timezone.utc).isoformat(), command=command, executable=executable,
        source_sha256=before, source_commit=runner.git(ROOT,"rev-parse","HEAD"), source_dirty=runner.git(ROOT,"status","--porcelain"),
        protocol_sha256=runner.sha256(ROOT/"fixtures/runtime-idle.json"), actual_backend=None, vsync="unknown",
        configuration="Release", compiler="MSVC-19.44 (declared)", os_thread_wakeups=None, gpu_ms=None,
        os=platform.platform(),dependency=json.loads((ROOT/"dependencies.lock.json").read_text(encoding="utf-8"))[framework],
        environment_path="benchmarks/results/environments/windows-2026-10-27-hardware.json",
        environment_sha256=runner.sha256(ROOT/"benchmarks/results/environments/windows-2026-10-27-hardware.json"))
    lines, errors, markers = [], [], []
    ready = threading.Event()
    process = handle = hwnd = anchor = None
    readers = []
    try:
        anchor = win.anchor()
        result["focus_setup"]=win.acquire_anchor(anchor)
        process = subprocess.Popen(command, cwd=ROOT, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
            encoding="utf-8", errors="replace", creationflags=subprocess.CREATE_NEW_PROCESS_GROUP)
        def read_stdout():
            for line in process.stdout:
                lines.append(line)
                if line.rstrip("\r\n") == MARKER:
                    markers.append(time.perf_counter_ns())
                    ready.set()
        readers = [threading.Thread(target=read_stdout,daemon=True),threading.Thread(target=lambda:errors.extend(process.stderr.readlines()),daemon=True)]
        for reader in readers: reader.start()
        limit = time.perf_counter()+25
        while not ready.wait(0.05) and time.perf_counter()<limit:
            win.pump()
            if process.poll() is not None: break
        if not ready.is_set(): raise ValueError("R3 preflight ready marker missing")
        counter = decode_counter(shared[:88],process.pid)
        host_path = Path(str(prefix)+"-startup.json")
        host = json.loads(host_path.read_text(encoding="utf-8"))
        if (host.get("complete") is not True or host.get("framework")!=framework or host.get("shown_latency")!="Latency: 42 ms"
                or host.get("model_latency_ms")!=42 or host.get("count")!=100000 or host.get("width")!=1440 or host.get("height")!=900
                or host.get("body_px")!=18 or host.get("columns")!=4 or host.get("medium_px")!=20 or host.get("component_instances")!=4
                or host.get("native_visible") is not True or not 1<=host.get("rows",0)<=20):
            raise ValueError("R3 preflight model/window evidence differs")
        image = capture(prefix)
        hwnd = win.find_window(process.pid)
        if win.window_owner(hwnd)[1] != counter["gui_thread"]: raise ValueError("R3 observed GUI thread differs from target window")
        win.require_owned(hwnd,process.pid)
        win.position(hwnd,None,8,8,0,0,0x0015)
        handle=win.process_handle(process.pid)
        cpus=win.cpu_count(0xffff)
        result.update(pid=process.pid, gui_thread=counter["gui_thread"], logical_processors=cpus,
            preflight_path=str(host_path), preflight_sha256=runner.sha256(host_path), image=image,
            target_rect=win.window_rect(hwnd), anchor_rect=win.window_rect(anchor))
        states = protocol["states"][round_index-1:] + protocol["states"][:round_index-1]
        seconds,settle=(2,0.5) if pilot else (30,2)
        for state in states:
            window=observe(win,process,handle,shared,hwnd,anchor,state,seconds,settle,cpus)
            result["windows"].append(window)
            if not window["observation_complete"]:
                raise ValueError("R3 observation interrupted: "+window.get("failure","unknown"))
        win.require_owned(hwnd,process.pid)
        win.show(hwnd,9)
        win.post(hwnd,0x0010,0,0)
        process.wait(timeout=15)
        for reader in readers: reader.join(timeout=5)
        final_path=Path(str(prefix)+"-idle.json")
        final=json.loads(final_path.read_text(encoding="utf-8"))
        if (process.returncode!=0 or len(markers)!=1 or final.get("complete") is not True or final.get("pid")!=process.pid
                or final.get("framework")!=framework or final.get("gui_thread")!=counter["gui_thread"]
                or any(final.get(k)!=counter[k] for k in ("render_supported","awake_supported"))):
            raise ValueError("R3 successful exit, final metadata and unique marker required")
        result.update(integrity_passed=True, final_path=str(final_path), final_sha256=runner.sha256(final_path), counter_final=decode_counter(shared[:88],process.pid))
        if all(w["status"]=="passed" for w in result["windows"]): result["status"]="passed"
    except Exception as error:
        result["failure"]=type(error).__name__+": "+str(error)
    finally:
        if process is not None and process.poll() is None:
            if hwnd and win.window_owner(hwnd)[0]==process.pid: win.post(hwnd,0x0010,0,0)
            try: process.wait(timeout=5)
            except subprocess.TimeoutExpired:
                subprocess.run(["taskkill","/PID",str(process.pid),"/T","/F"],capture_output=True,timeout=15)
                process.wait(timeout=15)
        for reader in readers: reader.join(timeout=5)
        if process is not None:
            result.update(exit_code=process.returncode,stdout="".join(lines),stderr="".join(errors),ready_marker_count=len(markers))
            process.stdout.close();process.stderr.close()
        final_path=Path(str(prefix)+"-idle.json")
        if final_path.is_file():
            result.update(observed_final_path=str(final_path), observed_final_sha256=runner.sha256(final_path))
        if anchor and win.window_owner(anchor)[0]==os.getpid(): win.destroy(anchor)
        if handle: win.close_handle(handle)
        shared.close()
    result["finished_at"]=datetime.datetime.now(datetime.timezone.utc).isoformat()
    result.update(source_changed_during_run=before!=runner.source_manifest(ROOT), executable_changed_during_run=executable!=runner.executable_info(str(binary),ROOT))
    if result["source_changed_during_run"] or result["executable_changed_during_run"]: result["status"]="invalid";result["integrity_passed"]=False
    with (output/"evidence.json").open("x",encoding="utf-8") as stream: json.dump(result,stream,ensure_ascii=False,indent=2);stream.write("\n")
    print(json.dumps({"framework":framework,"round":round_index,"status":result["status"],"failure":result.get("failure")}),flush=True)
    return result


def summarize(results, rounds):
    groups=[]
    for framework in FRAMEWORKS:
        for state in STATES:
            windows=[(r,w) for r in results if r["framework"]==framework and r.get("integrity_passed") is True for w in r["windows"] if w["state"]==state and w["status"]=="passed"]
            valid=len(windows)==rounds and {r["round"] for r,w in windows}==set(range(1,rounds+1))
            metrics={}
            for metric in ("cpu_one_core_percent","cpu_system_capacity_percent","working_set_end_bytes","message_dequeues_hz","render_hooks_hz","qt_gui_awake_hz"):
                values=[w["metrics"][metric] for r,w in windows]
                metrics[metric]=describe(values) if values and all(v is not None for v in values) else None
            groups.append(dict(framework=framework,state=state,status="passed" if valid else "failed",passed=len(windows),metrics=metrics))
    return dict(schema_version=1,status="passed" if len(results)==4*rounds and all(r["status"]=="passed" for r in results) and all(g["status"]=="passed" for g in groups) else "failed",
        results=groups,ranking_allowed=False,os_thread_wakeups=None,gpu_ms=None)


def main(argv=None):
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build",type=Path,required=True);parser.add_argument("--output",type=Path,required=True)
    parser.add_argument("--qt-prefix",type=Path,required=True);parser.add_argument("--pilot",action="store_true")
    args=parser.parse_args(argv)
    protocol=json.loads((ROOT/"fixtures/runtime-idle.json").read_text(encoding="utf-8"))
    if (protocol["case_id"]!="r3-idle-process-resource-v1" or protocol["frameworks"]!=list(FRAMEWORKS) or protocol["states"]!=STATES
            or (protocol["process_rounds"],protocol["window_seconds"],protocol["settle_seconds"],protocol["state_poll_seconds"])!=(3,30,2,0.1)):
        raise ValueError("Unexpected R3 protocol")
    dirty=runner.git(ROOT,"status","--porcelain","--",*runner.SOURCE_DIRS,*runner.SOURCE_FILES)
    if dirty is None or dirty: raise ValueError("Commit R3 source before collecting windows")
    output=args.output.resolve();output.mkdir(parents=True,exist_ok=False)
    qt=args.qt_prefix.resolve();os.environ["PATH"]=str(qt/"bin")+os.pathsep+os.environ.get("PATH","")
    os.environ["QT_PLUGIN_PATH"]=str(qt/"plugins");os.environ["QML2_IMPORT_PATH"]=str(qt/"qml")
    before=runner.source_manifest(ROOT);results=[];rounds=1 if args.pilot else 3
    for r in range(rounds):
        names=list(FRAMEWORKS);names=names[r%4:]+names[:r%4]
        for framework in names:
            binary=(args.build/"benchmarks/competitors"/framework/"Release"/("gui_competitor_"+FRAMEWORKS[framework]+".exe")).resolve()
            results.append(collect(binary,output/f"round-{r+1:02d}"/FRAMEWORKS[framework],framework,r+1,args.pilot,protocol))
            if runner.source_manifest(ROOT)!=before: break
        if runner.source_manifest(ROOT)!=before: break
    summary=summarize(results,rounds)
    summary.update(pilot=args.pilot,protocol_sha256=runner.sha256(ROOT/"fixtures/runtime-idle.json"),source_changed_during_matrix=before!=runner.source_manifest(ROOT),
        uniform_executables=all(len({r["executable"]["sha256"] for r in results if r["framework"]==f})==1 for f in FRAMEWORKS))
    if summary["source_changed_during_matrix"] or not summary["uniform_executables"]: summary["status"]="invalid"
    with (output/"summary.json").open("x",encoding="utf-8") as stream:json.dump(summary,stream,ensure_ascii=False,indent=2);stream.write("\n")
    print(json.dumps({"status":summary["status"],"summary":str(output/"summary.json")}),flush=True)
    return 0 if summary["status"]=="passed" else 1


if __name__=="__main__":raise SystemExit(main())

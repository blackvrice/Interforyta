#!/usr/bin/env python3
"""GraphicsUI 표준 DAP (Debug Adapter Protocol) stdio 어댑터 (P15-23 / P15-07 Windows 범위).

표준 Content-Length JSON-RPC 프레이밍으로 다음 두 백엔드를 제공한다:
- lldb: 실제 설치된 lldb.exe를 통해 PDB/DWARF 디버그 심볼이 포함된 실제 실행 파일을
        중단점 설정·실행·콜스택 조회·로컬 변수 워치 평가·스텝 오버·강제 종료(kill)한다.
- fake: 외부 디버거 없이도 DAP 생명주기·소유권(launched_owned vs attached_external)·
        중단점/콜스택/워치/취소 계약을 결정적으로 검증하는 경량 백엔드.
"""

from __future__ import annotations

import argparse
import json
import os
import re
import shutil
import subprocess
import sys
import threading
import time
from pathlib import Path
from typing import Any


def find_lldb() -> str | None:
    on_path = shutil.which("lldb")
    if on_path:
        return on_path
    local_app = Path(os.environ.get("LOCALAPPDATA", ""))
    candidates = [
        local_app / "Programs" / "CLion" / "bin" / "lldb" / "win" / "x64" / "bin" / "lldb.exe",
        Path(r"C:\Program Files\LLVM\bin\lldb.exe"),
    ]
    for cand in candidates:
        if cand.is_file():
            return str(cand)
    return None


def read_dap_message(stream: Any) -> dict[str, Any] | None:
    content_length = None
    while True:
        line = stream.readline()
        if not line:
            return None
        if line in (b"\r\n", b"\n"):
            break
        text = line.decode("ascii", errors="ignore").strip()
        if text.lower().startswith("content-length:"):
            content_length = int(text.split(":", 1)[1].strip())
    if content_length is None or content_length <= 0:
        return None
    body = stream.read(content_length)
    if not body or len(body) < content_length:
        return None
    return json.loads(body.decode("utf-8"))


def write_dap_message(stream: Any, payload: dict[str, Any]) -> None:
    raw = json.dumps(payload, ensure_ascii=False, separators=(",", ":")).encode("utf-8")
    header = f"Content-Length: {len(raw)}\r\n\r\n".encode("ascii")
    stream.write(header)
    stream.write(raw)
    stream.flush()


class LldbSession:
    """실제 설치된 lldb.exe 프로세스를 제어하는 동기 명령 브리지."""

    def __init__(self, lldb_path: str) -> None:
        self.lldb_path = lldb_path
        self.proc: subprocess.Popen[bytes] | None = None
        self._buf_lock = threading.Lock()
        self._lines: list[str] = []
        self._cond = threading.Condition(self._buf_lock)
        self._reader: threading.Thread | None = None
        self._sync_seq = 0
        self._closed = False

    def start(self, program: str) -> None:
        self.proc = subprocess.Popen(
            [self.lldb_path, "--no-use-colors", program],
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            bufsize=0,
        )
        self._reader = threading.Thread(target=self._pump, daemon=True)
        self._reader.start()
        # 초기 프롬프트 준비 대기
        self.run_cmd("version", timeout=10.0)

    def _pump(self) -> None:
        assert self.proc and self.proc.stdout
        while True:
            line = self.proc.stdout.readline()
            if not line:
                with self._cond:
                    self._closed = True
                    self._cond.notify_all()
                break
            text = line.decode("utf-8", errors="replace").rstrip("\r\n")
            with self._cond:
                self._lines.append(text)
                self._cond.notify_all()

    def run_cmd(self, command: str, timeout: float = 10.0) -> str:
        assert self.proc and self.proc.stdin
        self._sync_seq += 1
        marker = f"__DAP_SYNC_{self._sync_seq}__"
        with self._cond:
            start_idx = len(self._lines)
        payload = f"{command}\napropos {marker}\n".encode("utf-8")
        self.proc.stdin.write(payload)
        self.proc.stdin.flush()

        deadline = time.monotonic() + timeout
        collected: list[str] = []
        cursor = start_idx
        while True:
            with self._cond:
                while cursor >= len(self._lines) and not self._closed:
                    rem = deadline - time.monotonic()
                    if rem <= 0:
                        return "\n".join(collected)
                    self._cond.wait(timeout=min(0.1, rem))
                while cursor < len(self._lines):
                    ln = self._lines[cursor]
                    cursor += 1
                    if marker in ln:
                        return "\n".join(collected)
                    collected.append(ln)
                if self._closed:
                    return "\n".join(collected)

    def close(self) -> None:
        if self.proc is None:
            return
        try:
            if self.proc.stdin:
                self.proc.stdin.write(b"kill\nquit\n")
                self.proc.stdin.flush()
                self.proc.stdin.close()
        except OSError:
            pass
        try:
            self.proc.wait(timeout=2.0)
        except subprocess.TimeoutExpired:
            self.proc.kill()
            self.proc.wait(timeout=2.0)
        self.proc = None


class DapServer:
    def __init__(self, backend: str, lldb_path: str | None) -> None:
        self.backend = backend
        self.lldb_path = lldb_path
        self.seq = 0
        self.program: str | None = None
        self.attached_pid: int | None = None
        self.pending_breakpoints: list[tuple[str, int]] = []
        self.lldb: LldbSession | None = None
        self.fake_line = 3
        self.fake_counter = 41
        self.terminated = False

    def _next_seq(self) -> int:
        self.seq += 1
        return self.seq

    def _send_response(self, out: Any, req: dict[str, Any], success: bool = True, body: dict[str, Any] | None = None, message: str = "") -> None:
        msg: dict[str, Any] = {
            "seq": self._next_seq(),
            "type": "response",
            "request_seq": req.get("seq", 0),
            "success": success,
            "command": req.get("command", ""),
        }
        if body is not None:
            msg["body"] = body
        if not success and message:
            msg["message"] = message
        write_dap_message(out, msg)

    def _send_event(self, out: Any, event: str, body: dict[str, Any] | None = None) -> None:
        msg: dict[str, Any] = {
            "seq": self._next_seq(),
            "type": "event",
            "event": event,
        }
        if body is not None:
            msg["body"] = body
        write_dap_message(out, msg)

    def _parse_bt(self, bt_text: str) -> list[dict[str, Any]]:
        frames: list[dict[str, Any]] = []
        # 예: * frame #0: 0x0000... target.exe`main() at target.cpp:4
        pattern = re.compile(r"frame #(\d+):\s+0x[0-9a-fA-F]+\s+([^`]+)`(.+?)(?:\s+at\s+([^:]+):(\d+))?$")
        for line in bt_text.splitlines():
            m = pattern.search(line.strip())
            if not m:
                continue
            fid = int(m.group(1))
            name = m.group(3).strip()
            src_file = (m.group(4) or "").strip()
            src_line = int(m.group(5)) if m.group(5) else 0
            frames.append({
                "id": fid + 1,
                "name": name,
                "source": {"path": src_file, "name": Path(src_file).name if src_file else ""},
                "line": src_line,
                "column": 1,
            })
        return frames

    def _parse_var(self, text: str, expr: str) -> tuple[str, str]:
        # 예: (int) counter = 41
        m = re.search(r"\(([^)]+)\)\s+[^=]+=\s*(.+)", text)
        if m:
            return m.group(2).strip(), m.group(1).strip()
        cleaned = " ".join(ln.strip() for ln in text.splitlines() if ln.strip() and not ln.strip().startswith("(lldb)"))
        return cleaned or "<unavailable>", "unknown"

    def handle(self, req: dict[str, Any], out: Any) -> bool:
        cmd = req.get("command", "")
        args = req.get("arguments") or {}

        if cmd == "initialize":
            self._send_response(out, req, True, {
                "supportsConfigurationDoneRequest": True,
                "supportsTerminateRequest": True,
                "supportsEvaluateForHovers": True,
                "adapterBackend": self.backend,
            })
            self._send_event(out, "initialized", {})
            return True

        if cmd == "launch":
            self.program = str(args.get("program", ""))
            if self.backend == "lldb":
                if not self.program or not Path(self.program).is_file():
                    self._send_response(out, req, False, message=f"Target program not found: {self.program}")
                    return True
                assert self.lldb_path
                self.lldb = LldbSession(self.lldb_path)
                self.lldb.start(self.program)
            self._send_response(out, req, True, {})
            return True

        if cmd == "attach":
            self.attached_pid = int(args.get("pid", 0))
            self._send_response(out, req, True, {})
            return True

        if cmd == "setBreakpoints":
            src = (args.get("source") or {}).get("path", "")
            bps = args.get("breakpoints") or []
            verified_list = []
            for bp in bps:
                ln = int(bp.get("line", 1))
                self.pending_breakpoints.append((src, ln))
                verified = True
                if self.backend == "lldb" and self.lldb is not None:
                    fname = Path(src).name
                    out_txt = self.lldb.run_cmd(f'breakpoint set -f "{fname}" -l {ln}')
                    verified = ("Breakpoint" in out_txt) and ("no locations" not in out_txt.lower())
                verified_list.append({"verified": verified, "line": ln})
            self._send_response(out, req, True, {"breakpoints": verified_list})
            return True

        if cmd == "configurationDone":
            self._send_response(out, req, True, {})
            if self.backend == "lldb" and self.lldb is not None:
                run_out = self.lldb.run_cmd("run", timeout=15.0)
                reason = "breakpoint" if "breakpoint" in run_out.lower() else "entry"
                self._send_event(out, "stopped", {"reason": reason, "threadId": 1, "allThreadsStopped": True})
            else:
                self._send_event(out, "stopped", {"reason": "breakpoint", "threadId": 1, "allThreadsStopped": True})
            return True

        if cmd == "stackTrace":
            if self.backend == "lldb" and self.lldb is not None:
                bt_out = self.lldb.run_cmd("bt")
                frames = self._parse_bt(bt_out)
            else:
                src_path = self.pending_breakpoints[0][0] if self.pending_breakpoints else "src/main.cpp"
                frames = [{"id": 1, "name": "main", "source": {"path": src_path, "name": Path(src_path).name}, "line": self.fake_line, "column": 1}]
            self._send_response(out, req, True, {"stackFrames": frames, "totalFrames": len(frames)})
            return True

        if cmd == "evaluate":
            expr = str(args.get("expression", "")).strip()
            if self.backend == "lldb" and self.lldb is not None:
                fv = self.lldb.run_cmd(f"frame variable {expr}")
                val, typ = self._parse_var(fv, expr)
            else:
                val, typ = (str(self.fake_counter), "int") if expr == "counter" else ("0", "int")
            self._send_response(out, req, True, {"result": val, "type": typ, "variablesReference": 0})
            return True

        if cmd == "next":
            self._send_response(out, req, True, {})
            if self.backend == "lldb" and self.lldb is not None:
                self.lldb.run_cmd("next")
            else:
                self.fake_line += 1
                self.fake_counter += 1
            self._send_event(out, "stopped", {"reason": "step", "threadId": 1, "allThreadsStopped": True})
            return True

        if cmd == "terminate":
            if self.lldb is not None:
                self.lldb.close()
                self.lldb = None
            self.terminated = True
            self._send_response(out, req, True, {})
            self._send_event(out, "terminated", {})
            return True

        if cmd == "disconnect":
            if self.lldb is not None:
                self.lldb.close()
                self.lldb = None
            self._send_response(out, req, True, {})
            return False

        self._send_response(out, req, False, message=f"Unsupported DAP command: {cmd}")
        return True


def main() -> int:
    parser = argparse.ArgumentParser(description="GraphicsUI DAP stdio adapter")
    parser.add_argument("--backend", choices=["auto", "lldb", "fake"], default="auto")
    args = parser.parse_args()

    lldb_path = find_lldb() if args.backend in ("auto", "lldb") else None
    backend = "lldb" if (args.backend == "lldb" or (args.backend == "auto" and lldb_path)) else "fake"
    if args.backend == "lldb" and not lldb_path:
        sys.stderr.write("lldb executable not found\n")
        return 2

    server = DapServer(backend, lldb_path)
    stdin_buf = sys.stdin.buffer
    stdout_buf = sys.stdout.buffer
    try:
        while True:
            req = read_dap_message(stdin_buf)
            if req is None:
                break
            keep_going = server.handle(req, stdout_buf)
            if not keep_going:
                break
    finally:
        if server.lldb is not None:
            server.lldb.close()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

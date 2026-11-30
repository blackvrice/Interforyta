"""P13-07 LSP/clangd vs 자체 언어 서비스 실측 비교 드라이버.

실제 설치된 GXML LSP(tools/gxml_lsp.py), 실제 clangd(존재 시), 그리고 경량 자체 C++ 렉시컬
심볼 인덱서를 동일한 멀티파일 C++23 / GXML 프로젝트에 대해 구동하여 프로토콜 정확성,
크로스 파일 정의 이동, 자동완성, 호버, 의미 진단, 취소($/cancelRequest), 지연 시간을 기록한다.
"""

from __future__ import annotations

import argparse
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import time
from typing import Any


ROOT = Path(__file__).resolve().parents[1]


def to_file_uri(path: Path) -> str:
    return path.resolve().as_uri()


class StdioLspClient:
    """표준 LSP Content-Length 프레이밍 기반 동기 테스트 클라이언트."""

    def __init__(self, command: list[str], cwd: Path) -> None:
        self.proc = subprocess.Popen(
            command,
            cwd=str(cwd),
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
        )
        self.next_id = 1
        self.diagnostics: dict[str, list[dict[str, Any]]] = {}
        self.diagnostic_versions: dict[str, int | None] = {}

    def _send(self, payload: dict[str, Any]) -> None:
        assert self.proc.stdin is not None
        body = json.dumps({"jsonrpc": "2.0", **payload}, separators=(",", ":")).encode("utf-8")
        header = f"Content-Length: {len(body)}\r\n\r\n".encode("ascii")
        self.proc.stdin.write(header + body)
        self.proc.stdin.flush()

    def _read_message(self, timeout_s: float = 15.0) -> dict[str, Any]:
        assert self.proc.stdout is not None
        deadline = time.monotonic() + timeout_s
        headers: dict[str, str] = {}
        while True:
            if time.monotonic() > deadline:
                raise TimeoutError("LSP header read timed out")
            line = self.proc.stdout.readline()
            if not line:
                raise EOFError("LSP server closed stdout unexpectedly")
            if line == b"\r\n":
                break
            key, _, val = line.decode("ascii", errors="replace").partition(":")
            headers[key.strip().lower()] = val.strip()
        length = int(headers["content-length"])
        body = b""
        while len(body) < length:
            chunk = self.proc.stdout.read(length - len(body))
            if not chunk:
                raise EOFError("LSP body truncated")
            body += chunk
        return json.loads(body.decode("utf-8"))

    def notify(self, method: str, params: Any) -> None:
        self._send({"method": method, "params": params})

    def request(self, method: str, params: Any, timeout_s: float = 15.0) -> tuple[dict[str, Any], float]:
        req_id = self.next_id
        self.next_id += 1
        t0 = time.perf_counter()
        self._send({"id": req_id, "method": method, "params": params})
        while True:
            msg = self._read_message(timeout_s=timeout_s)
            if msg.get("method") == "textDocument/publishDiagnostics":
                p = msg.get("params", {})
                uri = p.get("uri", "")
                self.diagnostics[uri] = p.get("diagnostics", [])
                self.diagnostic_versions[uri] = p.get("version")
                continue
            if msg.get("id") == req_id:
                elapsed_ms = (time.perf_counter() - t0) * 1000.0
                return msg, elapsed_ms

    def send_raw_request(self, method: str, params: Any) -> int:
        req_id = self.next_id
        self.next_id += 1
        self._send({"id": req_id, "method": method, "params": params})
        return req_id

    def wait_for_diagnostics(self, uri: str, min_count: int | None = None, timeout_s: float = 15.0) -> list[dict[str, Any]]:
        deadline = time.monotonic() + timeout_s
        while time.monotonic() < deadline:
            if uri in self.diagnostics and (min_count is None or len(self.diagnostics[uri]) >= min_count):
                return self.diagnostics[uri]
            msg = self._read_message(timeout_s=max(0.5, deadline - time.monotonic()))
            if msg.get("method") == "textDocument/publishDiagnostics":
                p = msg.get("params", {})
                u = p.get("uri", "")
                self.diagnostics[u] = p.get("diagnostics", [])
                self.diagnostic_versions[u] = p.get("version")
        return self.diagnostics.get(uri, [])

    def close(self) -> int:
        try:
            self.request("shutdown", None, timeout_s=5.0)
            self.notify("exit", None)
        except Exception:
            pass
        try:
            rc = self.proc.wait(timeout=5.0)
        except subprocess.TimeoutExpired:
            self.proc.kill()
            rc = self.proc.wait()
        for stream in (self.proc.stdin, self.proc.stdout, self.proc.stderr):
            if stream is not None:
                try:
                    stream.close()
                except Exception:
                    pass
        return rc


def find_clangd(explicit: str | None = None) -> str | None:
    if explicit and Path(explicit).is_file():
        return explicit
    on_path = shutil.which("clangd")
    if on_path:
        return on_path
    local_app = Path(os.environ.get("LOCALAPPDATA", ""))
    candidates = [
        local_app / "Programs" / "CLion" / "bin" / "clang" / "win" / "x64" / "bin" / "clangd.exe",
        local_app / "Programs" / "CLion" / "bin" / "clang" / "win" / "x64" / "clangd.exe",
        Path(r"C:\Program Files\LLVM\bin\clangd.exe"),
    ]
    for c in candidates:
        if c.is_file():
            return str(c)
    return None


def evaluate_gxml_lsp() -> dict[str, Any]:
    with tempfile.TemporaryDirectory(prefix="p13_07_gxml_") as tmp:
        ws = Path(tmp)
        gxml_file = ws / "sample.gxml"
        gcss_file = ws / "sample.gcss"
        gcss_file.write_text(".title { color: #ffffff; }\n", encoding="utf-8")
        gxml_src = (
            '<Window id="root" title="Demo">\n'
            '  <TextBlock id="heading" text="Hello"/>\n'
            '  <Button id="save" text="Save"/>\n'
            '</Window>\n'
        )
        gxml_file.write_text(gxml_src, encoding="utf-8")
        uri = to_file_uri(gxml_file)

        client = StdioLspClient([sys.executable, str(ROOT / "tools" / "gxml_lsp.py")], cwd=ROOT)
        try:
            init_resp, init_ms = client.request(
                "initialize",
                {"processId": None, "rootUri": to_file_uri(ws), "capabilities": {}},
            )
            client.notify("initialized", {})
            client.notify(
                "textDocument/didOpen",
                {"textDocument": {"uri": uri, "languageId": "gxml", "version": 0, "text": gxml_src}},
            )
            comp_resp, comp_ms = client.request(
                "textDocument/completion",
                {"textDocument": {"uri": uri}, "position": {"line": 1, "character": 3}},
            )
            hover_resp, hover_ms = client.request(
                "textDocument/hover",
                {"textDocument": {"uri": uri}, "position": {"line": 1, "character": 5}},
            )
            # 오류 유도 후 진단 확인
            bad_src = '<Window id="root"><UnknownWidget/></Window>\n'
            client.notify(
                "textDocument/didChange",
                {"textDocument": {"uri": uri, "version": 1}, "contentChanges": [{"text": bad_src}]},
            )
            diags = client.wait_for_diagnostics(uri, min_count=1, timeout_s=5.0)
            exit_code = client.close()

            server_name = init_resp.get("result", {}).get("serverInfo", {}).get("name", "")
            comp_items = comp_resp.get("result") or []
            if isinstance(comp_items, dict):
                comp_items = comp_items.get("items", [])
            return {
                "available": True,
                "server_name": server_name,
                "initialize_ms": round(init_ms, 2),
                "completion_ms": round(comp_ms, 2),
                "completion_count": len(comp_items),
                "hover_ms": round(hover_ms, 2),
                "hover_present": hover_resp.get("result") is not None,
                "diagnostic_error_detected": len(diags) >= 1,
                "exit_code": exit_code,
            }
        finally:
            if client.proc.poll() is None:
                client.proc.kill()


def evaluate_own_cpp_indexer(project_files: list[Path], query_symbol: str) -> dict[str, Any]:
    """외부 컴파일러 없이 헤더/소스를 정규식·어휘 스캔하는 경량 자체 C++ 인덱서 기준선."""
    t0 = time.perf_counter()
    pattern = re.compile(r"\b(?:class|struct|enum\s+class)\s+([A-Za-z_][A-Za-z0-9_]*)\b")
    symbols: dict[str, list[tuple[str, int]]] = {}
    for path in project_files:
        text = path.read_text(encoding="utf-8", errors="replace")
        for idx, line in enumerate(text.splitlines()):
            for match in pattern.finditer(line):
                symbols.setdefault(match.group(1), []).append((str(path), idx))
    index_ms = (time.perf_counter() - t0) * 1000.0

    t1 = time.perf_counter()
    hits = symbols.get(query_symbol, [])
    query_ms = (time.perf_counter() - t1) * 1000.0
    return {
        "index_ms": round(index_ms, 2),
        "definition_query_ms": round(query_ms, 3),
        "definition_found": len(hits) > 0,
        "type_error_diagnostics": False,
        "template_overload_resolution": False,
        "macro_expansion": False,
        "indexed_symbol_count": len(symbols),
    }


def evaluate_clangd(clangd_path: str) -> dict[str, Any]:
    with tempfile.TemporaryDirectory(prefix="p13_07_cpp_") as tmp:
        ws = Path(tmp)
        header_file = ws / "widget_math.hpp"
        source_file = ws / "main.cpp"

        header_file.write_text(
            "#pragma once\n"
            "namespace demo {\n"
            "struct DocumentMetric {\n"
            "    int line_count;\n"
            "    int byte_count;\n"
            "    int totalScore(int weight) const noexcept { return line_count * weight + byte_count; }\n"
            "};\n"
            "} // namespace demo\n",
            encoding="utf-8",
        )
        valid_cpp = (
            '#include "widget_math.hpp"\n'
            "int computeMetric() {\n"
            "    demo::DocumentMetric metric{10, 200};\n"
            "    return metric.totalScore(3);\n"
            "}\n"
        )
        source_file.write_text(valid_cpp, encoding="utf-8")

        compile_commands = [
            {
                "directory": str(ws),
                "file": str(source_file),
                "arguments": ["clang++", "-std=c++23", f"-I{ws}", "-c", str(source_file)],
            }
        ]
        (ws / "compile_commands.json").write_text(json.dumps(compile_commands, indent=2), encoding="utf-8")

        uri = to_file_uri(source_file)
        header_uri = to_file_uri(header_file)

        ver_out = subprocess.check_output([clangd_path, "--version"], text=True, stderr=subprocess.STDOUT).splitlines()[0]
        client = StdioLspClient([clangd_path, f"--compile-commands-dir={ws}", "--background-index=false"], cwd=ws)
        try:
            init_resp, init_ms = client.request(
                "initialize",
                {
                    "processId": None,
                    "rootUri": to_file_uri(ws),
                    "capabilities": {"textDocument": {"publishDiagnostics": {"versionSupport": True}}},
                },
            )
            client.notify("initialized", {})
            client.notify(
                "textDocument/didOpen",
                {"textDocument": {"uri": uri, "languageId": "cpp", "version": 0, "text": valid_cpp}},
            )

            # 1) 크로스 파일 정의 이동: main.cpp의 totalScore -> widget_math.hpp
            def_resp, def_ms = client.request(
                "textDocument/definition",
                {"textDocument": {"uri": uri}, "position": {"line": 3, "character": 20}},
            )
            def_result = def_resp.get("result") or []
            if isinstance(def_result, dict):
                def_result = [def_result]
            cross_file_def_ok = any(
                Path(loc.get("uri", "").replace("file:///", "")).name.lower() == "widget_math.hpp"
                or loc.get("uri", "").lower() == header_uri.lower()
                for loc in def_result
            )

            # 2) 멤버 자동완성: metric. -> totalScore / line_count / byte_count
            comp_resp, comp_ms = client.request(
                "textDocument/completion",
                {"textDocument": {"uri": uri}, "position": {"line": 3, "character": 18}},
            )
            comp_res = comp_resp.get("result") or {}
            comp_items = comp_res.get("items", []) if isinstance(comp_res, dict) else comp_res
            labels = {item.get("label", "") for item in comp_items}
            completion_ok = any("totalScore" in lbl for lbl in labels)

            # 3) 호버 시그니처 조회
            hover_resp, hover_ms = client.request(
                "textDocument/hover",
                {"textDocument": {"uri": uri}, "position": {"line": 3, "character": 20}},
            )
            hover_ok = hover_resp.get("result") is not None

            # 4) 명시적 취소($/cancelRequest) + 의미적 타입 오류 진단 검증
            cancel_id = client.send_raw_request(
                "textDocument/completion",
                {"textDocument": {"uri": uri}, "position": {"line": 3, "character": 18}},
            )
            client.notify("$/cancelRequest", {"id": cancel_id})
            # 취소 응답(-32800 RequestCancelled 또는 정상 응답) 소비
            cancel_reply_ok = False
            deadline = time.monotonic() + 5.0
            while time.monotonic() < deadline:
                msg = client._read_message(timeout_s=5.0)
                if msg.get("method") == "textDocument/publishDiagnostics":
                    p = msg.get("params", {})
                    client.diagnostics[p.get("uri", "")] = p.get("diagnostics", [])
                    continue
                if msg.get("id") == cancel_id:
                    cancel_reply_ok = True
                    break

            broken_cpp = (
                '#include "widget_math.hpp"\n'
                "int computeMetric() {\n"
                "    demo::DocumentMetric metric{10, 200};\n"
                '    return metric.totalScore("not_an_int");\n'
                "}\n"
            )
            client.diagnostics.pop(uri, None)
            client.notify(
                "textDocument/didChange",
                {"textDocument": {"uri": uri, "version": 1}, "contentChanges": [{"text": broken_cpp}]},
            )
            diags = client.wait_for_diagnostics(uri, min_count=1, timeout_s=10.0)
            semantic_type_error_ok = len(diags) >= 1

            own_baseline = evaluate_own_cpp_indexer([header_file, source_file], "DocumentMetric")
            exit_code = client.close()

            return {
                "available": True,
                "version": ver_out,
                "server_name": init_resp.get("result", {}).get("serverInfo", {}).get("name", "clangd"),
                "initialize_ms": round(init_ms, 2),
                "definition_ms": round(def_ms, 2),
                "cross_file_definition_ok": cross_file_def_ok,
                "completion_ms": round(comp_ms, 2),
                "completion_ok": completion_ok,
                "completion_count": len(comp_items),
                "hover_ms": round(hover_ms, 2),
                "hover_ok": hover_ok,
                "cancellation_protocol_ok": cancel_reply_ok,
                "semantic_type_error_detected": semantic_type_error_ok,
                "exit_code": exit_code,
                "own_cpp_indexer_baseline": own_baseline,
            }
        finally:
            if client.proc.poll() is None:
                client.proc.kill()


def main() -> int:
    parser = argparse.ArgumentParser(description="Run P13-07 LSP/clangd comparison")
    parser.add_argument("--clangd", default=None, help="Explicit path to clangd executable")
    parser.add_argument("--output", default=None, help="Optional JSON output file")
    args = parser.parse_args()

    clangd_bin = find_clangd(args.clangd)
    report: dict[str, Any] = {
        "task_id": "P13-07",
        "gxml_lsp": evaluate_gxml_lsp(),
        "clangd": evaluate_clangd(clangd_bin) if clangd_bin else {"available": False},
    }

    text = json.dumps(report, indent=2, ensure_ascii=False)
    if args.output:
        out_path = Path(args.output)
        out_path.parent.mkdir(parents=True, exist_ok=True)
        out_path.write_text(text + "\n", encoding="utf-8")
    else:
        print(text)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

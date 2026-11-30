"""P14-16: GXML/GCSS 언어 서버(gxml_lsp.py) UTF-16 위치·P12 확장 컨트롤·버전형 소스맵 통합 계약 테스트."""

import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
LSP_SCRIPT = ROOT / "tools" / "gxml_lsp.py"
GXMLC_SCRIPT = ROOT / "tools" / "gxmlc.py"


SAMPLE_MODEL = {
    "format": 1,
    "fields": {
        "source_text": {"type": "text"},
    },
    "commands": {
        "edit_source": {"argument": "text", "writes": "source_text"},
        "run_cmd": {"argument": None},
    },
}

# 이모지(😀: UTF-16 2 units)와 한글을 포함하여 UTF-16 오프셋 계산을 직접 검증한다.
SAMPLE_GXML_V1 = (
    '<Window xmlns="urn:graphics-ui:gxml" id="root" width="900" height="600">\n'
    '  <Resource id="res-ink" type="color" value="#e2e8f0" />\n'
    '  <Toolbar id="tb" orientation="horizontal">\n'
    '    <Button id="run-btn" text="😀한글" onClick="run_cmd" />\n'
    '  </Toolbar>\n'
    '  <CodeEditor id="editor" text="{Binding source_text, Mode=TwoWay}" onChange="edit_source" />\n'
    '  <StatusBar id="sb" orientation="horizontal">\n'
    '    <TextBlock id="status-lbl" text="Ready" />\n'
    '  </StatusBar>\n'
    '</Window>\n'
)

SAMPLE_GXML_V2_BROKEN = SAMPLE_GXML_V1.replace(
    '<Toolbar id="tb" orientation="horizontal">',
    '<Toolbar id="tb" columns="2">',
)

SAMPLE_GXML_V3_FIXED = SAMPLE_GXML_V1.replace(
    'text="Ready"',
    'text="Recovered"',
)

SAMPLE_GCSS = (
    'Window#root { background-color: #0f172a; color: resource(res-ink); }\n'
    'Toolbar#tb { height: 36px; }\n'
    'CodeEditor#editor { color: #cbd5e1; }\n'
)


def utf16_col(line_text, char_index):
    return sum(2 if ord(ch) > 0xFFFF else 1 for ch in line_text[:char_index])


class LspClient:
    def __init__(self):
        self.proc = subprocess.Popen(
            [sys.executable, str(LSP_SCRIPT)],
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
        )
        self.next_id = 1
        self.diagnostics = {}

    def send(self, payload):
        body = json.dumps({"jsonrpc": "2.0", **payload}, separators=(",", ":")).encode("utf-8")
        frame = f"Content-Length: {len(body)}\r\n\r\n".encode("ascii") + body
        self.proc.stdin.write(frame)
        self.proc.stdin.flush()

    def recv(self):
        headers = {}
        while True:
            line = self.proc.stdout.readline()
            if not line:
                raise EOFError("Unexpected EOF from gxml_lsp.py")
            if line == b"\r\n":
                break
            k, _, v = line[:-2].partition(b":")
            headers[k.lower().strip()] = v.strip()
        length = int(headers[b"content-length"])
        body = self.proc.stdout.read(length)
        return json.loads(body.decode("utf-8"))

    def request(self, method, params=None):
        req_id = self.next_id
        self.next_id += 1
        msg = {"id": req_id, "method": method}
        if params is not None:
            msg["params"] = params
        self.send(msg)
        while True:
            reply = self.recv()
            if reply.get("method") == "textDocument/publishDiagnostics":
                p = reply["params"]
                self.diagnostics[p["uri"]] = p
                continue
            if reply.get("id") == req_id:
                return reply

    def notify(self, method, params=None):
        msg = {"method": method}
        if params is not None:
            msg["params"] = params
        self.send(msg)

    def close(self):
        self.request("shutdown")
        self.notify("exit")
        self.proc.stdin.close()
        code = self.proc.wait(timeout=10)
        self.proc.stdout.close()
        self.proc.stderr.close()
        return code


class TestP1416LspSourceMapIntegration(unittest.TestCase):
    def test_utf16_extended_controls_sourcemap_and_versioning(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            gxml_path = root / "ide.gxml"
            gcss_path = root / "ide.gcss"
            model_path = root / "ide.model.json"
            gxml_path.write_text(SAMPLE_GXML_V1, encoding="utf-8", newline="\n")
            gcss_path.write_text(SAMPLE_GCSS, encoding="utf-8", newline="\n")
            model_path.write_text(json.dumps(SAMPLE_MODEL, indent=2), encoding="utf-8", newline="\n")

            # gxmlc --source-map 출력의 topology_hash와 LSP sourceMap의 topologyHash 일치 확인용
            cli_ir = root / "cli.guir"
            cli_map = root / "cli.map.json"
            cli_run = subprocess.run(
                [
                    sys.executable, str(GXMLC_SCRIPT), "--compile-ir",
                    "--markup", str(gxml_path),
                    "--style", str(gcss_path),
                    "--model", str(model_path),
                    "--output", str(cli_ir),
                    "--source-map", str(cli_map),
                ],
                capture_output=True, text=True, encoding="utf-8", check=False,
            )
            self.assertEqual(cli_run.returncode, 0, cli_run.stderr)
            cli_smap = json.loads(cli_map.read_text(encoding="utf-8"))

            gxml_uri = gxml_path.as_uri()
            gcss_uri = gcss_path.as_uri()
            model_uri = model_path.as_uri()

            client = LspClient()
            try:
                # 1) Initialize & VS Code 호환 UTF-16 capabilities 검증
                init = client.request("initialize", {"processId": None, "rootUri": root.as_uri(), "capabilities": {}})
                caps = init["result"]["capabilities"]
                self.assertEqual(caps["positionEncoding"], "utf-16")
                self.assertTrue(caps["hoverProvider"])
                self.assertTrue(caps["definitionProvider"])
                self.assertIn("completionProvider", caps)

                # 2) didOpen(v1) 및 graphicsUI/sourceMap 검증
                client.notify("textDocument/didOpen", {
                    "textDocument": {"uri": gxml_uri, "languageId": "gxml", "version": 1, "text": SAMPLE_GXML_V1},
                })
                client.notify("textDocument/didOpen", {
                    "textDocument": {"uri": gcss_uri, "languageId": "gcss", "version": 1, "text": SAMPLE_GCSS},
                })

                smap_reply = client.request("graphicsUI/sourceMap", {"textDocument": {"uri": gxml_uri}})
                smap = smap_reply["result"]
                self.assertIsNotNone(smap)
                self.assertEqual(smap["format"], 1)
                self.assertEqual(smap["topologyHash"], cli_smap["topology_hash"])
                self.assertEqual(smap["versions"]["markup"], 1)
                self.assertEqual(smap["versions"]["style"], 1)
                node_kinds = {n["id"]: n["kind"] for n in smap["nodes"]}
                self.assertEqual(node_kinds["tb"], "toolbar")
                self.assertEqual(node_kinds["editor"], "code_editor")
                self.assertEqual(node_kinds["sb"], "status_bar")
                self.assertEqual(len(smap["rules"]), 3)
                self.assertEqual(len(smap["resources"]), 1)
                self.assertEqual(client.diagnostics.get(gxml_uri, {}).get("diagnostics", []), [])

                # 3) 이모지(😀 = UTF-16 2 units) 뒤의 onClick="run_cmd"에서 정의 이동 및 호버 검증
                lines = SAMPLE_GXML_V1.splitlines()
                btn_line_idx = 3
                btn_line = lines[btn_line_idx]
                cmd_char_idx = btn_line.index("run_cmd") + 2
                cmd_utf16_col = utf16_col(btn_line, cmd_char_idx)
                # 이모지가 앞에 있으므로 UTF-16 컬럼이 Python 코드포인트 인덱스보다 1 커야 한다.
                self.assertEqual(cmd_utf16_col, cmd_char_idx + 1)

                defn = client.request("textDocument/definition", {
                    "textDocument": {"uri": gxml_uri},
                    "position": {"line": btn_line_idx, "character": cmd_utf16_col},
                })["result"]
                self.assertIsNotNone(defn)
                self.assertEqual(defn["uri"], model_uri)

                hover = client.request("textDocument/hover", {
                    "textDocument": {"uri": gxml_uri},
                    "position": {"line": btn_line_idx, "character": cmd_utf16_col},
                })["result"]
                self.assertIsNotNone(hover)
                self.assertIn("run_cmd", json.dumps(hover))

                # 4) 태그 자동완성에 P12 확장 컨트롤(CodeEditor, Toolbar, MenuBar 등) 포함 검증
                comp = client.request("textDocument/completion", {
                    "textDocument": {"uri": gxml_uri},
                    "position": {"line": 2, "character": 3},
                })["result"]
                labels = {item["label"] for item in comp}
                for expected in ("Toolbar", "CodeEditor", "MenuBar", "NodeGraph", "StatusBar"):
                    self.assertIn(expected, labels)

                # 5) didChange(v2): 잘못된 속성 삽입 -> E_PROPERTY 진단 & sourceMap=None
                client.notify("textDocument/didChange", {
                    "textDocument": {"uri": gxml_uri, "version": 2},
                    "contentChanges": [{"text": SAMPLE_GXML_V2_BROKEN}],
                })
                broken_map = client.request("graphicsUI/sourceMap", {"textDocument": {"uri": gxml_uri}})["result"]
                self.assertIsNone(broken_map)
                diags_v2 = client.diagnostics.get(gxml_uri, {}).get("diagnostics", [])
                self.assertTrue(any(d.get("code") == "E_PROPERTY" for d in diags_v2))

                # 6) didChange(v3): 오류 수정 -> 진단 0개 & sourceMap 버전 3 복구
                client.notify("textDocument/didChange", {
                    "textDocument": {"uri": gxml_uri, "version": 3},
                    "contentChanges": [{"text": SAMPLE_GXML_V3_FIXED}],
                })
                fixed_map = client.request("graphicsUI/sourceMap", {"textDocument": {"uri": gxml_uri}})["result"]
                self.assertIsNotNone(fixed_map)
                self.assertEqual(fixed_map["versions"]["markup"], 3)
                self.assertEqual(client.diagnostics.get(gxml_uri, {}).get("diagnostics", []), [])

                # 7) Stale version(v2 <= 3) didChange 무시 검증
                client.notify("textDocument/didChange", {
                    "textDocument": {"uri": gxml_uri, "version": 2},
                    "contentChanges": [{"text": SAMPLE_GXML_V2_BROKEN}],
                })
                still_v3 = client.request("graphicsUI/sourceMap", {"textDocument": {"uri": gxml_uri}})["result"]
                self.assertIsNotNone(still_v3)
                self.assertEqual(still_v3["versions"]["markup"], 3)
            finally:
                exit_code = client.close()
                self.assertEqual(exit_code, 0)


if __name__ == "__main__":
    unittest.main()

"""Process-level protocol and versioned editor tests for the GraphicsUI LSP."""

from hashlib import sha256
import json
import os
from pathlib import Path
from queue import Empty, Queue
import shutil
import subprocess
import sys
import tempfile
from threading import Thread
import unittest

ROOT = Path(__file__).resolve().parents[1]
TOOLS = ROOT / "tools"
FIXTURES = ROOT / "prototypes/gxml"


def position(text, offset):
    prefix = text[:offset]
    return {"line": prefix.count("\n"), "character": len(prefix.rsplit("\n", 1)[-1].encode("utf-16-le")) // 2}


class Client:
    def __init__(self):
        self.process = subprocess.Popen([sys.executable, "-B", TOOLS / "gxml_lsp.py"], stdin=subprocess.PIPE,
                                        stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        self.messages = Queue()
        self.inbox = []
        self.serial = 0
        self.reader = Thread(target=self.read, daemon=True)
        self.reader.start()

    def read(self):
        stream = self.process.stdout
        try:
            while first := stream.readline():
                count = int(first.removeprefix(b"Content-Length: "))
                if stream.readline() != b"\r\n":
                    raise ValueError("Invalid response header")
                self.messages.put(json.loads(stream.read(count)))
        except (ValueError, OSError) as error:
            self.messages.put(error)
        self.messages.put(EOFError("Language server transport closed"))

    def send(self, message):
        raw = json.dumps({"jsonrpc": "2.0", **message}, ensure_ascii=False).encode()
        self.process.stdin.write(f"Content-Length: {len(raw)}\r\n\r\n".encode() + raw)
        self.process.stdin.flush()

    def wait(self, predicate):
        for index, value in enumerate(self.inbox):
            if predicate(value):
                return self.inbox.pop(index)
        while True:
            try:
                value = self.messages.get(timeout=8)
            except Empty:
                raise AssertionError(f"Timed out, inbox: {self.inbox!r}") from None
            if isinstance(value, Exception):
                raise value
            if predicate(value):
                return value
            self.inbox.append(value)

    def request(self, method, params=None):
        self.serial += 1
        self.send({"id": self.serial, "method": method, "params": params})
        return self.wait(lambda message: message.get("id") == self.serial)

    def notify(self, method, params=None):
        self.send({"method": method, "params": params})

    def diagnostics(self, path, code=None, version=None):
        def matches(message):
            if message.get("method") != "textDocument/publishDiagnostics":
                return False
            value = message["params"]
            return (value["uri"] == path.as_uri() and value.get("version") == version and
                    ([item["code"] for item in value["diagnostics"]] == ([code] if code else [])))
        return self.wait(matches)["params"]["diagnostics"]

    def close(self):
        try:
            if self.process.poll() is None:
                self.request("shutdown")
                self.notify("exit")
                self.process.wait(timeout=8)
        finally:
            if self.process.poll() is None:
                self.process.kill()
                self.process.wait(timeout=8)
            self.reader.join(timeout=3)
            for stream in (self.process.stdin, self.process.stdout, self.process.stderr):
                stream.close()


class LspContracts(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.folder = Path(temporary.name)
        for name in ("core-settings.gxml", "core-settings.gcss", "registered.model.json", ".graphicsui.json"):
            shutil.copyfile(FIXTURES / name, self.folder / name)
        self.xml, self.css, self.model = (self.folder / name for name in (
            "core-settings.gxml", "core-settings.gcss", "registered.model.json"))
        self.client = Client()
        self.addCleanup(self.client.close)
        reply = self.client.request("initialize", {"capabilities": {"general": {"positionEncodings": ["utf-16"]}}})
        self.assertEqual(reply["result"]["capabilities"]["positionEncoding"], "utf-16")
        self.client.notify("initialized", {})

    def open(self, path, text=None):
        if text is None:
            text = path.read_bytes().decode("utf-8")
        self.client.notify("textDocument/didOpen", {"textDocument": {"uri": path.as_uri(), "version": 1, "text": text}})
        return text

    def change(self, path, version, text):
        self.client.notify("textDocument/didChange", {"textDocument": {"uri": path.as_uri(), "version": version},
                                                    "contentChanges": [{"text": text}]})

    def watch(self, path, kind=2):
        self.client.notify("workspace/didChangeWatchedFiles", {"changes": [{"uri": path.as_uri(), "type": kind}]})

    def ask(self, method, path, text=None, offset=None):
        params = {"textDocument": {"uri": path.as_uri()}}
        if text is not None:
            params["position"] = position(text, offset)
        return self.client.request(method, params)["result"]

    def labels(self, path, text, offset=None):
        return {item["label"] for item in self.ask("textDocument/completion", path, text, len(text) if offset is None else offset)}

    def test_nested_schema_and_typed_completion_before_save(self):
        opening = '<Window xmlns="urn:graphics-ui:gxml" id="settings"><Panel id="main">'
        partial = self.open(self.xml, opening + "<Te")
        self.assertEqual(self.labels(self.xml, partial), {"TextBlock", "TextBox"})
        partial = opening + '<TextBox id="entry" text="{Binding '
        self.change(self.xml, 2, partial)
        self.assertEqual(self.labels(self.xml, partial), {"username"})
        partial = opening + '<TextBox id="entry" text="{Binding username, Mode=TwoWay}" onChange="set'
        self.change(self.xml, 3, partial)
        self.assertEqual(self.labels(self.xml, partial), {"set_username"})
        partial = opening + '<Button id="entry" onCl'
        self.change(self.xml, 4, partial)
        response = self.ask("textDocument/completion", self.xml, partial, len(partial))
        self.assertEqual(response, [{"label": "onClick", "kind": 10, "textEdit": {
            "range": {"start": position(partial, len(partial) - 4), "end": position(partial, len(partial))},
            "newText": 'onClick=""'}}])
        partial = ('<Window xmlns="urn:graphics-ui:gxml" id="settings"><Resource id="accent" type="color" value="#ccddee"/>'
                   '<Resource id="copy" type="color" value="{Resource ')
        self.change(self.xml, 5, partial)
        self.assertEqual(self.labels(self.xml, partial), {"accent"})

    def test_gcss_completion_and_cross_file_definitions(self):
        markup = self.open(self.xml)
        stylesheet = self.open(self.css)
        self.assertIn("focus", self.labels(self.css, stylesheet, stylesheet.index(":focus") + 3))
        self.assertIn("background-color", self.labels(self.css, stylesheet, stylesheet.index("background-color") + 4))
        font = stylesheet.index("resource(ui-font)") + len("resource(ui-")
        self.assertEqual(self.labels(self.css, stylesheet, font), {"ui-font"})
        hover = self.ask("textDocument/hover", self.css, stylesheet, stylesheet.index("padding") + 2)
        self.assertIn("GCSS padding property", hover["contents"]["value"])
        for path, text, token, target in ((self.css, stylesheet, "#username", self.xml),
                                          (self.xml, markup, "{Binding status}", self.model),
                                          (self.xml, markup, 'component="summary-card"', self.xml),
                                          (self.css, stylesheet, "var(--ink)", self.css)):
            offset = text.index(token) + len(token) - 2
            with self.subTest(token=token):
                result = self.ask("textDocument/definition", path, text, offset)
                self.assertEqual(result["uri"], target.as_uri())
                self.assertNotEqual(result["range"]["start"], result["range"]["end"])

    def test_versioned_diagnostic_ranges_and_ir_recovery(self):
        self.open(self.xml)
        good = self.open(self.css)
        self.client.diagnostics(self.css, version=1)
        earlier = self.ask("graphicsUI/documentIr", self.xml)
        bad = "/* 한글🙂 */ Button { spelling: 8px; }"
        self.change(self.css, 2, bad)
        diagnostic, = self.client.diagnostics(self.css, "E_GCSS", version=2)
        self.assertEqual(diagnostic["range"]["start"], position(bad, bad.index("spelling")))
        self.assertIsNone(self.ask("graphicsUI/documentIr", self.xml))
        self.change(self.css, 1, good)
        self.assertIsNone(self.ask("graphicsUI/documentIr", self.xml))
        self.change(self.css, 3, good)
        self.client.diagnostics(self.css, version=3)
        revised = self.ask("graphicsUI/documentIr", self.xml)
        self.assertEqual(revised["sha256"], earlier["sha256"])
        self.assertEqual(revised["sources"][1]["version"], 3)

    def test_ir_matches_cli_and_preserves_template_locations(self):
        markup = self.open(self.xml)
        ir = self.ask("graphicsUI/documentIr", self.xml)
        out = self.folder / "compiled.guir"
        subprocess.run([sys.executable, TOOLS / "gxmlc.py", "--compile-ir", "--markup", self.xml,
                        "--style", self.css, "--model", self.model, "--output", out], check=True, capture_output=True)
        self.assertEqual((ir["format"], ir["schema"], ir["sha256"]), (1, 2, sha256(out.read_bytes()).hexdigest()))
        summary = next(node for node in ir["nodes"] if node["id"] == "summary/status")
        self.assertEqual(summary["definition"]["range"]["start"], position(markup, markup.index('<TextBlock id="status"')))
        self.assertEqual(summary["uses"][0]["range"]["start"], position(markup, markup.index('<Use id="summary"')))
        self.assertEqual(len(summary["uses"]), 2)

    def test_watched_companions_close_and_overlay_precedence(self):
        self.open(self.xml)
        self.client.diagnostics(self.xml, version=1)
        css_text = self.open(self.css)
        self.client.diagnostics(self.css, version=1)
        self.css.write_text("Button { unknown: 0; }", encoding="utf-8")
        self.watch(self.css)
        self.assertIsNotNone(self.ask("graphicsUI/documentIr", self.xml))
        self.client.notify("textDocument/didClose", {"textDocument": {"uri": self.css.as_uri()}})
        self.client.diagnostics(self.css, "E_GCSS")
        self.assertIsNone(self.ask("graphicsUI/documentIr", self.xml))
        self.css.write_text(css_text, encoding="utf-8")
        self.watch(self.css)
        self.client.diagnostics(self.css)
        self.assertIsNotNone(self.ask("graphicsUI/documentIr", self.xml))
        model = self.model.read_bytes()
        self.model.unlink()
        self.watch(self.model, 3)
        self.client.diagnostics(self.xml, "E_PROJECT", version=1)
        self.model.write_bytes(model)
        self.watch(self.model, 1)
        self.client.diagnostics(self.xml, version=1)
        self.assertIsNotNone(self.ask("graphicsUI/documentIr", self.xml))

    def test_unknown_request_does_not_interrupt_language_service(self):
        self.assertEqual(self.client.request("mock/unsupported")["error"]["code"], -32601)
        malformed = self.client.request("textDocument/hover", {"textDocument": {"uri": 42}, "position": {}})
        self.assertEqual(malformed["error"]["code"], -32602)
        self.open(self.xml)
        self.assertEqual(self.ask("graphicsUI/documentIr", self.xml)["documentId"], "settings")

    def test_xml_error_position_after_astral_character(self):
        text = ('<Window xmlns="urn:graphics-ui:gxml" id="settings">'
                '<TextBlock id="label" text="한글🙂"/><Bogus id="bad"/></Window>')
        self.open(self.xml, text)
        diagnostic, = self.client.diagnostics(self.xml, "E_TYPE", version=1)
        self.assertEqual(diagnostic["range"]["start"], position(text, text.index("<Bogus")))

    def test_client_percent_encoded_file_uris(self):
        uri = self.xml.as_uri()
        if os.name == "nt":
            uri = uri[:8] + uri[8:9].lower() + "%3A" + uri[10:]
        else:
            uri = uri.replace("core-", "core%2D")
        text = self.xml.read_bytes().decode("utf-8")
        self.client.notify("textDocument/didOpen", {"textDocument": {"uri": uri, "version": 1, "text": text}})
        ir = self.client.request("graphicsUI/documentIr", {"textDocument": {"uri": uri}})["result"]
        self.assertEqual(ir["documentId"], "settings")
        self.assertEqual(ir["sources"][0]["uri"], uri)

    def test_gcss_diagnostic_with_carriage_return_lines(self):
        self.open(self.xml)
        css = self.open(self.css, "/* Header */\rButton { unknown: 0; }")
        diagnostic, = self.client.diagnostics(self.css, "E_GCSS", version=1)
        self.assertEqual(diagnostic["range"]["start"], {"line": 1, "character": css.index("unknown") - css.index("\r") - 1})


if __name__ == "__main__":
    unittest.main()

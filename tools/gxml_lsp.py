"""GraphicsUI's GXML/GCSS language server over LSP stdio."""

import json
import sys

from gxml_authoring import query
import gxml_designer
from gxml_language import Workspace, document_path

MAX_MESSAGE = 1024 * 1024
MAX_REPLY = 4 * MAX_MESSAGE


def read_frame(stream):
    headers = {}
    for index in range(16):
        raw = stream.readline(1024)
        if not raw and index == 0:
            return None
        if raw == b"\r\n":
            break
        if not raw.endswith(b"\r\n"):
            raise ValueError("Invalid LSP header line")
        key, separator, value = raw[:-2].partition(b":")
        key = key.lower()
        if not separator or not key or key in headers:
            raise ValueError("Invalid or duplicate LSP header")
        headers[key] = value.strip()
    else:
        raise ValueError("Too many LSP headers")
    size = headers.get(b"content-length", b"")
    if not size.isdigit() or len(size) > 7 or not 0 < int(size) <= MAX_MESSAGE:
        raise ValueError("Invalid LSP Content-Length")
    size = int(size)
    body = stream.read(size)
    if len(body) != size:
        raise ValueError("Incomplete LSP message")
    return body


class Server:
    def __init__(self, outgoing):
        self.outgoing = outgoing
        self.workspace = Workspace()
        self.state = "new"
        self.exit_status = None

    def send(self, message):
        body = json.dumps({"jsonrpc": "2.0", **message}, separators=(",", ":")).encode("utf-8")
        if len(body) > MAX_REPLY:
            self.error(message.get("id"), -32603, "Result exceeds the 4 MiB response limit")
            return
        self.outgoing.write(f"Content-Length: {len(body)}\r\n\r\n".encode("ascii") + body)
        self.outgoing.flush()

    def error(self, identifier, code, message):
        self.send({"id": identifier, "error": {"code": code, "message": message}})

    def refresh(self):
        for diagnostics in self.workspace.refresh():
            self.send({"method": "textDocument/publishDiagnostics", "params": diagnostics})

    def dispatch(self, message):
        if not isinstance(message, dict) or message.get("jsonrpc") != "2.0" or not isinstance(message.get("method"), str):
            self.error(None, -32600, "Invalid Request")
            return
        method, identifier = message["method"], message.get("id")
        request = "id" in message
        if request and type(identifier) not in (int, str):
            self.error(None, -32600, "Invalid request id")
            return
        params = message.get("params", {})
        if method == "exit" and not request:
            self.exit_status = 0 if self.state == "shutdown" else 1
            return
        if method == "initialize" and self.state == "new" and request:
            self.state = "running"
            self.send({"id": identifier, "result": {
                "serverInfo": {"name": "GraphicsUI GXML/GCSS"},
                "capabilities": {"positionEncoding": "utf-16", "textDocumentSync": {"openClose": True, "change": 1},
                                 "completionProvider": {"triggerCharacters": ["<", " ", '"', "{", ":", ".", "#", "("]},
                                 "hoverProvider": True, "definitionProvider": True}}})
            return
        if self.state != "running":
            if request:
                self.error(identifier, -32002 if self.state == "new" else -32600, "Server unavailable")
            return
        if not request:
            try:
                self.notification(method, params)
            except (KeyError, TypeError, ValueError):
                pass
            return
        try:
            if method == "shutdown":
                self.state, result = "shutdown", None
            elif method in ("textDocument/completion", "textDocument/hover", "textDocument/definition",
                            "graphicsUI/documentIr", "graphicsUI/sourceMap",
                            "graphicsUI/designSnapshot", "graphicsUI/designPatch"):
                path = document_path(params["textDocument"]["uri"])
                if method == "graphicsUI/designPatch":
                    self.refresh()
                analysis = self.workspace.analysis_for(path)
                if method == "graphicsUI/documentIr":
                    result = analysis.ir() if analysis else None
                elif method == "graphicsUI/sourceMap":
                    result = analysis.source_map() if analysis else None
                elif method == "graphicsUI/designSnapshot":
                    result = gxml_designer.snapshot(analysis)
                elif method == "graphicsUI/designPatch":
                    result = gxml_designer.patch(analysis, params["expectedRevision"], params["edit"])
                else:
                    source = self.workspace.open.get(path)
                    result = query(method.rsplit("/", 1)[1], source, params["position"], analysis)
            else:
                self.error(identifier, -32601, "Method not found")
                return
            self.send({"id": identifier, "result": result})
        except (KeyError, TypeError, ValueError):
            self.error(identifier, -32602, "Invalid params")

    def notification(self, method, params):
        if method == "textDocument/didOpen":
            document = params["textDocument"]
            self.workspace.edit(document, document["text"], opened=True)
        elif method == "textDocument/didChange":
            changes = params["contentChanges"]
            if len(changes) != 1 or "range" in changes[0]:
                return
            self.workspace.edit(params["textDocument"], changes[0]["text"])
        elif method == "textDocument/didClose":
            self.workspace.close(params["textDocument"]["uri"])
        elif method == "workspace/didChangeWatchedFiles":
            if not self.workspace.watched(params["changes"]):
                return
        else:
            return
        self.refresh()


def serve(incoming, outgoing):
    server = Server(outgoing)
    while server.exit_status is None:
        try:
            body = read_frame(incoming)
        except ValueError as error:
            print(str(error), file=sys.stderr)
            return 1
        if body is None:
            break
        try:
            message = json.loads(body.decode("utf-8"))
        except (ValueError, RecursionError):
            server.error(None, -32700, "Parse error")
            continue
        server.dispatch(message)
    return server.exit_status if server.exit_status is not None else (0 if server.state == "shutdown" else 1)


if __name__ == "__main__":
    sys.exit(serve(sys.stdin.buffer, sys.stdout.buffer))

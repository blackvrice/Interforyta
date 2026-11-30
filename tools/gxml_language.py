"""Versioned editor buffers and shared GXML/GCSS compiler analysis."""

from bisect import bisect_right
from dataclasses import dataclass, field
from functools import cached_property
from hashlib import sha256
import json
import os
from pathlib import Path
import re
from urllib.parse import urlsplit
from urllib.request import url2pathname

import gcss_core
import gxml_core
import gxml_ir
import gxml_schema as schema

PROJECT = ".graphicsui.json"
NEWLINE = re.compile(r"\r\n|\r|\n")
TOKEN = re.compile(r"<?[A-Za-z_:#.-][\w:.-]*")


def document_path(uri):
    if not isinstance(uri, str):
        raise ValueError("Expected a local file URI")
    parsed = urlsplit(uri)
    if parsed.scheme != "file" or parsed.netloc not in ("", "localhost") or parsed.query or parsed.fragment:
        raise ValueError("Expected a local file URI")
    encoded_path = parsed.path
    if os.name == "nt":
        # VS Code escapes the drive colon. Decode it before url2pathname recognizes the drive.
        encoded_path = re.sub(r"^/([A-Za-z])%3[aA](?=/)", r"/\1:", encoded_path)
    path = Path(url2pathname(encoded_path))
    if not path.is_absolute():
        raise ValueError("Expected an absolute file URI")
    return path


def width(character):
    return 2 if ord(character) > 0xffff else 1


@dataclass(frozen=True)
class Source:
    path: Path
    uri: str
    raw: bytes
    text: str
    version: int | None = None
    issue: tuple[str, str] | None = None

    @classmethod
    def from_bytes(cls, path, raw, uri=None, version=None):
        uri = uri or path.as_uri()
        if len(raw) > schema.MAX_BYTES:
            return cls(path, uri, b"", "", version, ("E_LIMIT", "Source exceeds 64 KiB"))
        try:
            return cls(path, uri, raw, raw.decode("utf-8-sig"), version)
        except UnicodeDecodeError:
            return cls(path, uri, raw, "", version, ("E_ENCODING", "Expected a UTF-8 source file"))

    @classmethod
    def from_editor(cls, path, uri, text, version):
        if len(text) > schema.MAX_BYTES:
            return cls(path, uri, b"", "", version, ("E_LIMIT", "Source exceeds 64 KiB"))
        try:
            return cls.from_bytes(path, text.encode("utf-8"), uri, version)
        except UnicodeEncodeError:
            return cls(path, uri, b"", "", version, ("E_ENCODING", "Expected valid Unicode in the editor buffer"))

    @cached_property
    def lines(self):
        return [0, *(match.end() for match in NEWLINE.finditer(self.text))]

    @cached_property
    def byte_offsets(self):
        result, offset = {0: 0}, 0
        for index, character in enumerate(self.text, 1):
            offset += len(character.encode("utf-8"))
            result[offset] = index
        return result

    def position(self, offset):
        line = bisect_right(self.lines, offset) - 1
        return {"line": line, "character": sum(map(width, self.text[self.lines[line]:offset]))}

    def offset(self, position):
        line, target = position["line"], position["character"]
        if type(line) is not int or type(target) is not int or line < 0 or target < 0:
            raise ValueError("Invalid UTF-16 position")
        if line >= len(self.lines):
            return len(self.text)
        cursor, units = self.lines[line], 0
        while cursor < len(self.text) and self.text[cursor] not in "\r\n" and units < target:
            units += width(self.text[cursor])
            cursor += 1
        return cursor

    def range(self, start, end):
        return {"start": self.position(start), "end": self.position(end)}

    def byte_location(self, span):
        return {"uri": self.uri, "range": self.range(*(self.byte_offsets[offset] for offset in span))}

    def diagnostic(self, code, message, origin=None):
        start = end = 0
        if origin:
            line = min(max(0, origin.line - 1), len(self.lines) - 1)
            beginning = self.lines[line]
            line_end = self.lines[line + 1] if line + 1 < len(self.lines) else len(self.text)
            start = min(beginning + max(0, (origin.column or 1) - 1), line_end)
            match = TOKEN.match(self.text, start)
            end = match.end() if match else min(start + 1, len(self.text))
        return {"source": "GraphicsUI", "severity": 1, "code": code, "message": message, "range": self.range(start, end)}


def read_source(path):
    try:
        with path.open("rb") as stream:
            return Source.from_bytes(path, stream.read(schema.MAX_BYTES + 1))
    except FileNotFoundError:
        return None
    except OSError:
        return Source(path, path.as_uri(), b"", "", issue=("E_IO", "Unable to read this companion file"))


def project_name(value, suffix):
    return isinstance(value, str) and len(value) > len(suffix) and value.endswith(suffix) and not any(
        marker in value for marker in ("/", "\\", ":", "\0"))


def associations(source):
    if not source:
        return {}, []
    if source.issue:
        return {}, [source.diagnostic(*source.issue)]
    try:
        config = json.loads(source.text)
        if not isinstance(config, dict) or set(config) != {"documents"}:
            raise ValueError
        definitions = config["documents"]
        if not isinstance(definitions, dict) or len(definitions) > 128:
            raise ValueError
        suffixes = {"style": ".gcss", "model": ".json"}
        for markup, options in definitions.items():
            if (not project_name(markup, ".gxml") or not isinstance(options, dict) or
                    any(key not in suffixes or not project_name(value, suffixes[key]) for key, value in options.items())):
                raise ValueError
        return definitions, []
    except (KeyError, TypeError, ValueError, RecursionError):
        return {}, [source.diagnostic("E_PROJECT", "Expected documents mapped to sibling .gcss and .json files")]


@dataclass
class Analysis:
    markup: Source | None
    style: Source | None
    model_source: Source | None
    missing: tuple[str, ...]
    model: schema.Model = field(default_factory=schema.Model)
    document: gxml_core.CoreSourceDocument | None = None
    diagnostics: list = field(default_factory=list)

    def compile(self):
        available = [source for source in (self.markup, self.style, self.model_source) if source is not None]
        invalid = [source for source in available if source.issue]
        for source in invalid:
            self.diagnostics.append((source, source.diagnostic(*source.issue)))
        if self.missing:
            source = self.markup
            for name in self.missing:
                self.diagnostics.append((source, source.diagnostic("E_PROJECT", f"Missing configured companion {name}")))
        if invalid or self.missing:
            return
        if not self.markup:
            try:
                gcss_core.parse_core_style(self.style.path.name, self.style.text, {})
            except schema.Diagnostic as error:
                self.record(error, [self.style])
            return
        try:
            if self.model_source:
                self.model = schema.parse_model(self.model_source.path.name, self.model_source.text)
            self.document = gxml_core.compile_document(
                self.markup.path.name, self.markup.text,
                self.style.path.name if self.style else self.markup.path.name, self.style.text if self.style else "",
                self.model)
        except schema.Diagnostic as error:
            self.record(error, available)

    def record(self, error, sources):
        target = next((source for source in sources if error.origin and source.path.name == error.origin.file), sources[0])
        self.diagnostics.append((target, target.diagnostic(error.code or "E_GXML", error.detail, error.origin)))

    def inputs(self):
        return [(role, source) for role, source in enumerate((self.markup, self.style, self.model_source)) if source]

    def encode(self):
        document = self.document
        return gxml_ir.encode(document.nodes, document.rules, self.model, document.resources, document.resource_spans,
                              [(role, source.path.name, source.raw) for role, source in self.inputs()])

    def ir(self):
        if self.document is None:
            return None
        document = self.document
        try:
            compiled = self.encode()
        except schema.Diagnostic:
            return None
        return {"format": gxml_ir.FORMAT, "schema": gxml_ir.SCHEMA, "sha256": sha256(compiled).hexdigest(),
                "documentId": document.nodes[0].id,
                "sources": [{"uri": source.uri, "version": source.version, "sha256": sha256(source.raw).hexdigest()}
                            for _, source in self.inputs()],
                "nodes": [{"id": node.id, "definition": self.markup.byte_location(node.span),
                           "uses": [self.markup.byte_location(span) for span in node.use_spans]} for node in document.nodes],
                "rules": [self.style.byte_location(rule.span) for rule in document.rules]}

    def source_map(self):
        """버전형 에디터 버퍼 기준 IDE 비의존 UTF-16 소스맵 및 토폴로지 해시를 반환한다."""
        if self.document is None or self.markup is None:
            return None
        document = self.document
        topo_hex = gxml_ir.topology_hash(document.nodes).hex()
        return {
            "format": 1,
            "schemaVersion": schema.VERSION,
            "topologyHash": topo_hex,
            "versions": {
                "markup": self.markup.version,
                "style": self.style.version if self.style else None,
                "model": self.model_source.version if self.model_source else None,
            },
            "sources": [
                {
                    "role": role,
                    "uri": source.uri,
                    "file": source.path.name,
                    "version": source.version,
                    "sha256": sha256(source.raw).hexdigest(),
                    "bytes": len(source.raw),
                }
                for role, source in self.inputs()
            ],
            "nodes": [
                {
                    "id": node.id,
                    "kind": node.kind,
                    "span": list(node.span),
                    "location": self.markup.byte_location(node.span),
                }
                for node in document.nodes
            ],
            "rules": [
                {
                    "index": idx,
                    "span": list(rule.span),
                    "location": self.style.byte_location(rule.span) if self.style else None,
                }
                for idx, rule in enumerate(document.rules)
            ],
            "resources": [
                {
                    "id": res_id,
                    "span": list(document.resource_spans[res_id]),
                    "location": self.markup.byte_location(document.resource_spans[res_id]),
                }
                for res_id in sorted(document.resource_spans)
            ],
        }


class Workspace:
    def __init__(self):
        self.open = {}
        self.analyses = {}
        self.published = {}

    def edit(self, document, text, *, opened=False):
        uri, version = document["uri"], document["version"]
        path = document_path(uri)
        if type(version) is not int or not isinstance(text, str):
            raise ValueError("Expected an integer version and full editor text")
        prior = self.open.get(path)
        if (prior and prior.version >= version) or (not prior and not opened):
            return
        self.open[path] = Source.from_editor(path, uri, text, version)

    def close(self, uri):
        self.open.pop(document_path(uri), None)

    def watched(self, changes):
        dependencies = {source.path for analysis in self.analyses.values()
                        for source in (analysis.markup, analysis.style, analysis.model_source) if source}
        directories = {path.parent for path in self.open}
        for event in changes:
            try:
                path = document_path(event["uri"])
            except ValueError:
                continue
            if path in dependencies or (path.parent in directories and (path.suffix in (".gxml", ".gcss", ".json"))):
                return True
        return False

    def analysis_for(self, path):
        direct = self.analyses.get(path)
        if direct:
            return direct
        return next((analysis for analysis in self.analyses.values() if analysis.style and analysis.style.path == path), None)

    def refresh(self):
        files = dict(self.open)
        projects = {}
        pending = {path: (source, []) for path, source in self.open.items()}

        def source(path):
            if path not in files:
                files[path] = read_source(path)
            return files[path]

        for directory in {path.parent for path in self.open}:
            config = source(directory / PROJECT)
            description, issues = associations(config)
            projects[directory] = description
            if config:
                pending[config.path] = (config, issues)

        roots = {path for path in self.open if path.suffix == ".gxml"}
        for path in self.open:
            if path.suffix == ".gcss":
                matches = {path.parent / name for name, options in projects[path.parent].items()
                           if options.get("style", Path(name).with_suffix(".gcss").name) == path.name}
                if matches:
                    roots.update(matches)
                elif source(path.with_suffix(".gxml")):
                    roots.add(path.with_suffix(".gxml"))

        updated = {}

        def analyze(key, inputs):
            old = self.analyses.get(key)
            if old and (old.markup, old.style, old.model_source, old.missing) == inputs:
                updated[key] = old
            else:
                result = Analysis(*inputs)
                result.compile()
                updated[key] = result
            for target, diagnostic in updated[key].diagnostics:
                issues = pending.setdefault(target.path, (target, []))[1]
                if diagnostic not in issues:
                    issues.append(diagnostic)

        covered = set()
        for root in sorted(roots):
            markup = source(root)
            if not markup:
                continue
            options = projects[root.parent].get(root.name, {})
            style = source(root.with_name(options.get("style", root.with_suffix(".gcss").name)))
            model = source(root.with_name(options.get("model", root.with_suffix(".model.json").name)))
            missing = tuple(options[key] for key, member in (("style", style), ("model", model)) if key in options and not member)
            analyze(root, (markup, style, model, missing))
            if style:
                covered.add(style.path)
        for path, item in self.open.items():
            if path.suffix == ".gcss" and path not in covered:
                analyze(path, (None, item, None, ()))
        self.analyses = updated

        current = {}
        for path, (item, diagnostics) in pending.items():
            if diagnostics or path in self.open:
                current[item.uri] = {"uri": item.uri, "diagnostics": diagnostics}
                if item.version is not None:
                    current[item.uri]["version"] = item.version
        changes = [value for uri, value in current.items() if value != self.published.get(uri)]
        changes.extend({"uri": uri, "diagnostics": []} for uri in self.published.keys() - current.keys())
        self.published = current
        return changes

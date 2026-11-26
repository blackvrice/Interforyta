"""Read-only Designer snapshots and validated single-range source transactions."""

from base64 import b64encode
from dataclasses import dataclass
from hashlib import sha256
import json
from xml.sax.saxutils import escape

import gcss_core
import gcss_syntax
from gxml_authoring import tags
from gxml_language import Analysis, Source
import gxml_schema as schema

EDITABLE = frozenset(("width", "height", "text", "color", "font", "orientation", "columns", "enabled", "class"))
PREVIEW_BYTES = 1024 * 1024


def revision(analysis):
    identity = [(role, source.uri, source.version, sha256(source.raw).hexdigest()) for role, source in analysis.inputs()]
    return sha256(json.dumps(identity).encode()).hexdigest()


def xml_definition(analysis, node):
    source = analysis.markup
    start, end = (source.byte_offsets[position] for position in node.span)
    tag, = tags(source.text[start:end])
    return tag, start, end


@dataclass
class Declaration:
    name: str
    value: str
    start: int
    end: int


def style_rules(analysis):
    if not analysis.style:
        return []
    source = analysis.style
    result = []
    for selector, _, declarations, (start, end) in gcss_syntax.rules(
            source.path.name, source.text, gcss_core.HEADER, detailed=True):
        # The scanner reports character offsets; normalized Core spans use UTF-8.
        if not any(not name.startswith("--") for name, _, _ in declarations):
            continue
        entries = {}
        for name, value, origin in declarations:
            if name not in gcss_core.PROPERTIES:
                continue
            match = gcss_syntax.DECLARATION.match(source.text, source.lines[origin.line - 1] + origin.column - 1)
            raw = match[2]
            first, last = match.span(2)
            entries[name] = Declaration(name, value, first + len(raw) - len(raw.lstrip()),
                                        last - (len(raw) - len(raw.rstrip())))
        result.append((selector.strip(), source.range(start, end), entries))
    if len(result) != len(analysis.document.rules):
        raise ValueError("Designer rules disagree with the compiler")
    return result


def snapshot(analysis):
    if not analysis or not analysis.document:
        return {"ready": False, "diagnostics": [
            {"uri": source.uri, **problem} for source, problem in (analysis.diagnostics if analysis else ())]}
    try:
        package = analysis.encode()
    except schema.Diagnostic as error:
        return {"ready": False, "diagnostics": [{"message": str(error)}]}
    if len(package) > PREVIEW_BYTES:
        return {"ready": False, "diagnostics": [{"message": "The Designer preview accepts up to 1 MiB of compiled IR"}]}

    markup = analysis.markup
    nodes = []
    for node in analysis.document.nodes:
        tag, _, _ = xml_definition(analysis, node)
        properties = schema.TYPES[tag.kind].properties
        nodes.append({"id": node.id, "kind": tag.kind, "parent": node.parent,
                      "definition": markup.byte_location(node.span), "shared": bool(node.use_spans),
                      "properties": {name: tag.attributes[name].value if name in tag.attributes else ""
                                     for name in properties if name in EDITABLE}})
    return {"ready": True, "revision": revision(analysis), "sha256": sha256(package).hexdigest(),
            "artifact": b64encode(package).decode("ascii"), "nodes": nodes,
            "rules": [{"index": index, "selector": selector, "source": {"uri": analysis.style.uri, "range": location},
                       "properties": {name: item.value for name, item in declaration.items()}}
                      for index, (selector, location, declaration) in enumerate(style_rules(analysis))]}


def change_markup(analysis, edit):
    name, value = edit["property"], edit["value"]
    node = next((node for node in analysis.document.nodes if node.id == edit["id"]), None)
    if not node or name not in EDITABLE:
        raise ValueError("This component property cannot be edited")
    tag, start, end = xml_definition(analysis, node)
    if name not in schema.TYPES[tag.kind].properties:
        raise ValueError("This property is not registered for the selected component")
    markup = analysis.markup
    encoded = escape(value, {'"': "&quot;", "'": "&apos;", "\n": "&#10;", "\r": "&#13;", "\t": "&#9;"})
    attribute = tag.attributes.get(name)
    if attribute is not None:
        return markup, start + attribute.start, start + attribute.stop, encoded
    insert = end - (2 if markup.text[end - 2:end] == "/>" else 1)
    while markup.text[insert - 1].isspace():
        insert -= 1
    return markup, insert, insert, f' {name}="{encoded}"'


def change_style(analysis, edit):
    rules, index = style_rules(analysis), edit["index"]
    name, value = edit["property"], edit["value"]
    if type(index) is not int or not 0 <= index < len(rules) or any(char in value for char in ";{}\r\n"):
        raise ValueError("Expected an existing stylesheet declaration and one value")
    declaration = rules[index][2].get(name)
    if not declaration or not value.strip():
        raise ValueError("Choose an existing stylesheet declaration")
    return analysis.style, declaration.start, declaration.end, value.strip()


def patch(analysis, expected_revision, edit):
    if not analysis or not analysis.document or expected_revision != revision(analysis):
        return {"ok": False, "message": "The document changed. Wait for the current Preview before editing."}
    try:
        value = edit["value"]
        if not isinstance(value, str) or len(value) > 4096:
            raise ValueError("Expected a property value of up to 4096 characters")
        kind = edit["kind"]
        if kind not in ("markup", "style"):
            raise ValueError("Choose a component or stylesheet property")
        source, start, end, insert = (change_markup if kind == "markup" else change_style)(analysis, edit)
    except (KeyError, TypeError, ValueError) as error:
        return {"ok": False, "message": str(error)}
    text = source.text[:start] + insert + source.text[end:]
    edited = Source.from_editor(source.path, source.uri, text, source.version)
    proposed = Analysis(edited if kind == "markup" else analysis.markup,
                        edited if kind == "style" else analysis.style, analysis.model_source, ())
    proposed.compile()
    if proposed.document is None:
        return {"ok": False, "message": proposed.diagnostics[0][1]["message"]}
    return {"ok": True, "uri": source.uri, "version": source.version, "before": source.text,
            "edit": {"range": source.range(start, end), "newText": insert}}

"""Editable document for the flat Editor Shell study."""
from dataclasses import dataclass, replace
import json
import re
import xml.etree.ElementTree as xml

from phase3_markup import parse_markup


@dataclass(frozen=True)
class Node:
    id: str
    role: str
    bounds: tuple[int, int, int, int] | None
    binding: str
    action: str
    text: str


def check_bounds(bounds):
    if (len(bounds) != 4 or any(type(value) is not int or not 0 <= value <= 1048576 for value in bounds)
            or min(bounds[2:]) == 0):
        raise ValueError("Bounds outside the supported fixed layout range")


def check_text(text):
    if (not isinstance(text, str) or len(text.encode("utf-8")) > 1024
            or any(ord(char) < 32 or char in ";{}" for char in text)):
        raise ValueError("Unsupported Editor text")


def from_xml(path, source):
    root = parse_markup(path, source)
    if root.attributes or len(root.children) != 1:
        raise ValueError("Expected one Editor view")
    view = root.children[0]
    if view.tag != "view" or view.attributes != {"name": "editor"}:
        raise ValueError("Expected one Editor view")
    decoder = json.JSONDecoder()
    nodes = []
    for element in view.children:
        attrs = element.attributes
        if (element.children or element.tag not in ("canvas", "label", "button")
                or attrs.keys() - {"id", "layout", "text", "value", "on"} or not {"id", "layout"} <= attrs.keys()):
            raise ValueError(f"{path}:{element.line}: Unsupported Editor node")
        binding = attrs.get("value", "")
        action = json.loads(attrs.get("on", '""'))
        expression = attrs.get("text", '""')
        text, end = decoder.raw_decode(expression)
        if (binding not in ("", "selected") or action not in ("", "select_camera")
                or expression[end:] != (" + selected" if binding else "")):
            raise ValueError(f"{path}:{element.line}: Unsupported Editor binding or action")
        check_text(text)
        layout = attrs["layout"]
        bounds = None
        if layout != "fill()":
            match = re.fullmatch(r"fixed\(([0-9]{1,7}), ([0-9]{1,7}), ([0-9]{1,7}), ([0-9]{1,7})\)", layout)
            if match is None:
                raise ValueError(f"{path}:{element.line}: Unsupported Editor layout")
            bounds = tuple(map(int, match.groups()))
            check_bounds(bounds)
        nodes.append(Node(attrs["id"], element.tag, bounds, binding, action, text))
    if any(not node.id for node in nodes) or len({node.id for node in nodes}) != len(nodes):
        raise ValueError("Empty or duplicate Editor ID")
    return tuple(nodes)


def to_xml(document):
    root = xml.Element("ui")
    view = xml.SubElement(root, "view", {"name": "editor"})
    for node in document:
        layout = "fill()" if node.bounds is None else f"fixed{node.bounds}"
        element = xml.SubElement(view, node.role, {"id": node.id, "layout": layout})
        if node.text or node.binding:
            expression = json.dumps(node.text, ensure_ascii=False)
            if node.binding:
                expression += f" + {node.binding}"
                element.set("value", node.binding)
            element.set("text", expression)
        if node.action:
            element.set("on", json.dumps(node.action))
    xml.indent(root, space="  ")
    return xml.tostring(root, encoding="unicode") + "\n"


def from_typed_export(source):
    document = []
    for row in source.removesuffix("\n").split("\n"):
        node_id, role, layout, binding, action, text = row.split("\t")
        bounds = None if layout == "fill" else tuple(map(int, layout.split()))
        document.append(Node(node_id, role, bounds, binding, action, text))
    return tuple(document)


def to_typed_input(document):
    return "".join(
        "\t".join((node.id, node.role, "fill" if node.bounds is None else " ".join(map(str, node.bounds)),
                   node.binding, node.action, node.text)) + "\n"
        for node in document
    )


@dataclass(frozen=True)
class Edit:
    id: str
    field: str
    before: object
    after: object


class EditorDocument:
    def __init__(self, nodes):
        self.nodes = nodes
        self.revision = 0
        self.undo_stack = []
        self.redo_stack = []

    def apply(self, expected_revision, edits):
        if expected_revision != self.revision:
            raise ValueError("Revision conflict")
        by_id = {node.id: node for node in self.nodes}
        seen = set()
        for edit in edits:
            key = (edit.id, edit.field)
            if key in seen:
                raise ValueError("Duplicate edit target")
            seen.add(key)
            node = by_id.get(edit.id)
            if node is None or node.bounds is None or edit.field not in ("bounds", "text"):
                raise ValueError("Target is outside the editable Editor properties")
            if getattr(node, edit.field) != edit.before:
                raise ValueError("Previous value conflict")
            if edit.field == "text":
                check_text(edit.after)
            elif not isinstance(edit.after, tuple):
                raise ValueError("Expected fixed bounds")
            else:
                check_bounds(edit.after)
            by_id[node.id] = replace(node, **{edit.field: edit.after})
        if not seen:
            raise ValueError("Empty Editor edit")
        self.undo_stack.append(self.nodes)
        self.nodes = tuple(by_id.values())
        self.redo_stack.clear()
        self.revision += 1

    def undo(self):
        if not self.undo_stack:
            raise ValueError("Nothing to undo")
        self.redo_stack.append(self.nodes)
        self.nodes = self.undo_stack.pop()
        self.revision += 1

    def redo(self):
        if not self.redo_stack:
            raise ValueError("Nothing to redo")
        self.undo_stack.append(self.nodes)
        self.nodes = self.redo_stack.pop()
        self.revision += 1

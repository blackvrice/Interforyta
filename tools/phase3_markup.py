"""Lower the registered XML and HTML-like subsets to the existing Phase 2 DSL."""
from dataclasses import dataclass, field
from html.parser import HTMLParser
import json
import re
from xml.parsers import expat


IDENTIFIER = re.compile(r"[A-Za-z_][A-Za-z0-9_]*\Z")
ROLES = {"canvas", "label", "slider", "toggle", "combo", "input", "button", "metric", "error"}


class Diagnostic(ValueError):
    pass


@dataclass
class Element:
    tag: str
    attributes: dict
    line: int
    children: list = field(default_factory=list)


class Document:
    def __init__(self, path):
        self.path = path
        self.stack = [Element("document", {}, 1)]

    def fail(self, line, message):
        raise Diagnostic(f"{self.path}:{line}: {message}")

    def start(self, tag, attributes, line):
        values = dict(attributes)
        if len(values) != len(attributes) or any(value is None for value in values.values()):
            self.fail(line, "Duplicate or missing attribute value")
        if len(self.stack) >= 32:
            self.fail(line, "Markup nesting limit exceeded")
        element = Element(tag, values, line)
        self.stack[-1].children.append(element)
        self.stack.append(element)

    def end(self, tag, line):
        if len(self.stack) == 1 or self.stack[-1].tag != tag:
            self.fail(line, f"Unexpected closing tag {tag}")
        self.stack.pop()

    def text(self, value, line):
        if value.strip():
            self.fail(line, "Use a text attribute for visible text")

    def root(self):
        if len(self.stack) != 1 or len(self.stack[0].children) != 1 or self.stack[0].children[0].tag != "ui":
            self.fail(1, "Expected one closed ui document")
        return self.stack[0].children[0]


class HtmlSubset(HTMLParser):
    def __init__(self, document):
        super().__init__()
        self.document = document

    def handle_starttag(self, tag, attrs):
        self.document.start(tag, attrs, self.getpos()[0])
        if tag == "input":
            self.document.end(tag, self.getpos()[0])

    def handle_startendtag(self, tag, attrs):
        self.document.start(tag, attrs, self.getpos()[0])
        self.document.end(tag, self.getpos()[0])

    def handle_endtag(self, tag):
        self.document.end(tag, self.getpos()[0])

    def handle_data(self, data):
        self.document.text(data, self.getpos()[0])

    def handle_decl(self, decl):
        self.document.fail(self.getpos()[0], "Markup declarations are outside the subset")

    unknown_decl = handle_decl
    handle_pi = handle_decl


def parse_markup(path, source, html=False):
    document = Document(path)
    if len(source.encode("utf-8")) > 65536:
        document.fail(1, "Markup source limit exceeded")
    if html:
        parser = HtmlSubset(document)
        parser.feed(source)
        parser.close()
    else:
        parser = expat.ParserCreate()
        parser.StartElementHandler = lambda tag, attrs: document.start(tag, attrs, parser.CurrentLineNumber)
        parser.EndElementHandler = lambda tag: document.end(tag, parser.CurrentLineNumber)
        parser.CharacterDataHandler = lambda value: document.text(value, parser.CurrentLineNumber)
        parser.StartDoctypeDeclHandler = lambda *_: document.fail(parser.CurrentLineNumber, "DTD is outside the subset")
        try:
            parser.Parse(source, True)
        except expat.ExpatError as error:
            document.fail(error.lineno, str(error))
    return document.root()


def parse_style(path, source):
    if len(source.encode("utf-8")) > 65536:
        raise Diagnostic(f"{path}:1: Style source limit exceeded")
    layouts, colors = {}, {}
    cursor = 0
    pattern = re.compile(r"\.([a-z][a-z0-9-]*)\s*\{\s*(color|--layout)\s*:\s*([^{};\r\n]+);\s*\}")
    while cursor < len(source):
        if source[cursor].isspace():
            cursor += 1
            continue
        match = pattern.match(source, cursor)
        line = 1 + source.count("\n", 0, cursor)
        if match is None:
            raise Diagnostic(f"{path}:{line}: Expected a supported single-property class rule")
        selector, property_name, value = match.groups()
        value = value.strip()
        if selector in ("dark", "light") and property_name == "color" and re.fullmatch(r"#[0-9a-fA-F]{6}", value):
            target, item = colors, value.lower()
        elif selector not in ("dark", "light") and property_name == "--layout" and value:
            target, item = layouts, (value, f"{path}:{line}")
        else:
            raise Diagnostic(f"{path}:{line}: Unsupported style property or value")
        if selector in target:
            raise Diagnostic(f"{path}:{line}: Duplicate class rule {selector}")
        target[selector] = item
        cursor = match.end()
    return layouts, colors


def lower(path, source, *, html=False, layouts=None):
    root = parse_markup(path, source, html)
    layouts = layouts or {}
    lines, origins = [], []

    def add(text, origin, depth):
        lines.append("  " * depth + text)
        origins.append(origin)

    def emit(element, depth):
        tag, attrs, children = element.tag, element.attributes, element.children
        origin = f"{path}:{element.line}"

        def fail(message):
            raise Diagnostic(f"{origin}: {message}")

        def keys(allowed, required=()):
            if attrs.keys() - set(allowed) or set(required) - attrs.keys():
                fail(f"Unexpected or missing attributes on {tag}")

        def expr(name):
            value = attrs[name]
            if not value.strip() or any(char in value for char in ";{}\r\n"):
                fail(f"Invalid expression in {name}")
            return value

        def identifier(name):
            if not IDENTIFIER.fullmatch(attrs[name]):
                fail(f"Invalid identifier in {name}")
            return attrs[name]

        if tag in ROLES:
            keys(("id", "key", "class", "layout", "text", "value", "enabled", "on"))
            if children or ("id" in attrs) == ("key" in attrs) or ("layout" in attrs) == ("class" in attrs):
                fail("A leaf needs one identity and one layout source")
            if "id" in attrs and not re.fullmatch(r"[a-z][a-z0-9.-]*", attrs["id"]):
                fail("Invalid stable ID")
            identity = json.dumps(attrs["id"]) if "id" in attrs else expr("key")
            add(f"{tag} {identity} {{", origin, depth)
            if "class" in attrs:
                if attrs["class"] not in layouts:
                    fail(f"Unknown layout class {attrs['class']}")
                layout, css_origin = layouts[attrs["class"]]
                add(f"layout: {layout};", css_origin, depth + 1)
            else:
                add(f"layout: {expr('layout')};", origin, depth + 1)
            for name in ("text", "value", "enabled", "on"):
                if name in attrs:
                    add(f"{name}: {expr(name)};", origin, depth + 1)
        else:
            if tag == "use":
                keys(("name", "args"), ("name", "args"))
                if children:
                    fail("Component use cannot contain children")
                add(f"use {identifier('name')}({expr('args')});", origin, depth)
                return
            if tag == "view":
                keys(("name",), ("name",))
                header = f"view {identifier('name')}"
            elif tag == "component":
                keys(("name", "params"), ("name", "params"))
                header = f"component {identifier('name')}({expr('params')})"
            elif tag == "when":
                keys(("test",), ("test",))
                header = f"when {expr('test')}"
            elif tag == "repeat":
                keys(("item", "items"), ("item", "items"))
                header = f"repeat {identifier('item')} in {identifier('items')}"
            else:
                fail(f"Unsupported tag {tag}")
            add(header + " {", origin, depth)
            for child in children:
                emit(child, depth + 1)
        add("}", origin, depth)

    if root.attributes or not root.children or any(child.tag not in ("component", "view") for child in root.children):
        raise Diagnostic(f"{path}:{root.line}: Expected components and a view inside ui")
    for element in root.children:
        emit(element, 0)
    return "\n".join(lines) + "\n", origins

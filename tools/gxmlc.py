"""Compile the Phase 3 GXML/GCSS subset using the existing native DSL backend."""
import argparse
from dataclasses import dataclass
import hashlib
import json
from pathlib import Path
import re
import subprocess
import sys
import tempfile
from xml.parsers import expat

NAMESPACE = "urn:graphics-ui:gxml"
MAX_BYTES = 65536
MAX_NODES = 129  # One Window and 128 leaf elements.
NAME = r"[A-Za-z_][A-Za-z_0-9]*"
NODE_ID = re.compile(r"[a-z][a-z0-9-]{0,63}")
CLASS = re.compile(r"[A-Za-z_][A-Za-z_0-9-]{0,63}")
SELECTOR = re.compile(rf"#(?:{NODE_ID.pattern})|\.(?:{CLASS.pattern})|{NAME}")
BINDING = re.compile(rf"\{{Binding ({NAME})(?:, Mode=(OneWay|TwoWay))?\}}")
ROLES = {"Window": "canvas", "TextBlock": "label", "TextBox": "input", "Button": "button"}
ATTRIBUTES = {
    "Window": {"id", "class"},
    "TextBlock": {"text"},
    "TextBox": {"text", "onChange"},
    "Button": {"text", "enabled", "onClick"},
}
GEOMETRY = {"x", "y", "width", "height"}


class Diagnostic(ValueError):
    pass


@dataclass(frozen=True)
class Origin:
    file: str
    line: int

    def error(self, message):
        raise Diagnostic(f"{self.file}:{self.line}: {message}")


@dataclass(frozen=True)
class Node:
    tag: str
    attributes: dict[str, str]
    origin: Origin


@dataclass(frozen=True)
class Rule:
    selector: str
    values: dict[str, tuple[str, Origin]]


def load(path):
    if not path.is_file():
        raise Diagnostic(f"{path.name}:1: expected a regular input file")
    with path.open("rb") as stream:
        raw = stream.read(MAX_BYTES + 1)
    if len(raw) > MAX_BYTES:
        raise Diagnostic(f"{path.name}:1: source exceeds 64 KiB")
    try:
        return raw, raw.decode("utf-8-sig")
    except UnicodeError as error:
        raise Diagnostic(f"{path.name}:1: expected UTF-8") from error


def parse_gxml(file, source):
    if len(source.encode("utf-8")) > MAX_BYTES:
        Origin(file, 1).error("GXML source exceeds 64 KiB")
    parser = expat.ParserCreate(encoding="UTF-8", namespace_separator="|")
    parser.SetParamEntityParsing(expat.XML_PARAM_ENTITY_PARSING_NEVER)
    depth = 0
    nodes, ids = [], set()

    def origin():
        return Origin(file, parser.CurrentLineNumber)

    def start(qname, attrs):
        nonlocal depth
        uri, _, tag = qname.rpartition("|")
        at = origin()
        if uri != NAMESPACE or tag not in ROLES:
            at.error(f"Unsupported GXML element {qname}")
        if (depth == 0) != (tag == "Window") or depth >= 2 or len(nodes) == MAX_NODES:
            at.error("Expected one Window with at most 128 leaf children")
        allowed = ATTRIBUTES[tag] if tag == "Window" else ATTRIBUTES[tag] | GEOMETRY | {"id", "class"}
        if unexpected := attrs.keys() - allowed:
            at.error(f"Unsupported {tag} attribute {min(unexpected)}")
        identifier = attrs.get("id", "")
        if not NODE_ID.fullmatch(identifier) or identifier in ids:
            at.error(f"Missing, invalid or duplicate id {identifier!r}")
        classes = attrs.get("class", "").split()
        if len(classes) > 8 or any(not CLASS.fullmatch(item) for item in classes):
            at.error("Expected up to eight simple class names")
        ids.add(identifier)
        nodes.append(Node(tag, attrs, at))
        depth += 1

    def end(_):
        nonlocal depth
        depth -= 1

    def characters(value):
        if value.strip():
            origin().error("Set visible content with the text attribute")

    def disallowed(*_):
        origin().error("DTD, entities and processing instructions are prohibited")

    def declaration(version, encoding, _):
        if version != "1.0" or (encoding and encoding.lower() != "utf-8"):
            origin().error("Expected XML 1.0 with UTF-8 encoding")

    parser.StartElementHandler, parser.EndElementHandler = start, end
    parser.CharacterDataHandler = characters
    parser.StartDoctypeDeclHandler = parser.EntityDeclHandler = disallowed
    parser.ExternalEntityRefHandler = parser.ProcessingInstructionHandler = disallowed
    parser.XmlDeclHandler = declaration
    try:
        parser.Parse(source, True)
    except expat.ExpatError as error:
        Origin(file, error.lineno).error(str(error))
    return nodes


def dimension(value, at, minimum):
    if not re.fullmatch(r"[0-9]{1,4}", value) or not minimum <= int(value) <= 4096:
        at.error(f"Expected an integer between {minimum} and 4096")
    return value.lstrip("0") or "0"


def parse_gcss(file, source):
    if len(source.encode("utf-8")) > MAX_BYTES:
        Origin(file, 1).error("GCSS source exceeds 64 KiB")
    spacing = re.compile(r"(?:[ \t\r\n\f]+|/\*[^*]*(?:\*(?!/)[^*]*)*\*/)*")
    declaration = re.compile(r"([a-z-]+)[ \t]*:[ \t]*([^;{}\r\n]+);")
    rules = []
    cursor = 0

    def at():
        return Origin(file, source.count("\n", 0, cursor) + 1)

    def skip():
        nonlocal cursor
        cursor = spacing.match(source, cursor).end()

    while True:
        skip()
        if cursor == len(source):
            return rules
        selector = SELECTOR.match(source, cursor)
        if not selector or len(rules) == 128:
            at().error("Expected a single type, class or ID selector (limit 128 rules)")
        name = selector[0]
        cursor = selector.end()
        skip()
        if source[cursor:cursor + 1] != "{":
            at().error("Expected a GCSS declaration block")
        cursor += 1

        values = {}
        declarations = 0
        while True:
            skip()
            if source[cursor:cursor + 1] == "}":
                cursor += 1
                break
            match = declaration.match(source, cursor)
            if not match or declarations == 16:
                at().error("Expected a property and ';' (limit 16 declarations per rule)")
            key, value = match[1], match[2].strip()
            origin = at()
            if key == "color" and re.fullmatch(r"#[0-9a-fA-F]{6}", value):
                value = value.lower()
            elif key in ("width", "height") and value.endswith("px"):
                value = dimension(value[:-2], origin, 1)
            else:
                origin.error(f"Unsupported GCSS property or value for {key}")
            values[key] = (value, origin)
            cursor = match.end()
            declarations += 1

        if not values:
            at().error("Empty GCSS declaration block")
        rules.append(Rule(name, values))


def cascade(node, rules):
    selectors = {node.tag: 0, "#" + node.attributes["id"]: 2}
    selectors.update({"." + name: 1 for name in node.attributes.get("class", "").split()})
    result = {}
    for rule in rules:
        if rule.selector in selectors:
            priority = selectors[rule.selector]
            for key, (value, origin) in rule.values.items():
                if key not in result or priority >= result[key][0]:
                    result[key] = (priority, value, origin)
    return {key: (value, origin) for key, (_, value, origin) in result.items()}


def binding(value, at, mode):
    match = BINDING.fullmatch(value)
    if match is None or (match[2] or "OneWay") != mode:
        at.error(f"Expected {mode} binding")
    return match[1]


def command(value, at):
    if not re.fullmatch(NAME, value):
        at.error("Expected a registered C++ command identifier")
    return json.dumps(value)


def lower(nodes, rules):
    lines, origins = [], []

    def emit(text, origin):
        lines.append(text)
        origins.append({"source": origin.file, "line": origin.line})

    emit("view settings {", nodes[0].origin)
    for node in nodes:
        attrs, at = node.attributes, node.origin
        styles = cascade(node, rules)
        emit(f"  {ROLES[node.tag]} {json.dumps(attrs['id'])} {{", at)
        if node.tag == "Window":
            if styles:
                next(iter(styles.values()))[1].error("Window style is outside the prototype subset")
            emit("    layout: fill();", at)
        else:
            x = dimension(attrs.get("x", ""), at, 0)
            y = dimension(attrs.get("y", ""), at, 0)
            for key in ("width", "height"):
                if key in attrs:
                    dimension(attrs[key], at, 1)
            width, width_origin = styles["width"] if "width" in styles else (dimension(attrs.get("width", ""), at, 1), at)
            height, height_origin = styles["height"] if "height" in styles else (dimension(attrs.get("height", ""), at, 1), at)
            emit("    layout: fixed(", at)
            emit(f"      {x}, {y},", at)
            emit(f"      {width},", width_origin)
            emit(f"      {height});", height_origin)
            text = attrs.get("text", "")
            if node.tag == "TextBox":
                field = binding(text, at, "TwoWay")
                action = attrs.get("onChange", "")
                if action != "set_" + field:
                    at.error("TwoWay binding requires the Settings setter for the same field")
                emit(f"    value: {field};", at)
                emit(f"    text: {field};", at)
                emit(f"    on: {command(action, at)};", at)
            else:
                if text.startswith("{"):
                    text = binding(text, at, "OneWay")
                else:
                    if any(ord(char) < 32 and char not in "\n\t" for char in text):
                        at.error("Unsupported control character in text")
                    text = json.dumps(text, ensure_ascii=False)
                emit(f"    text: {text};", at)
                if "onClick" in attrs:
                    emit(f"    on: {command(attrs['onClick'], at)};", at)
                if "enabled" in attrs:
                    emit(f"    enabled: {binding(attrs['enabled'], at, 'OneWay')};", at)
            if "color" in styles:
                color, color_origin = styles["color"]
                emit(f"    text_color: {json.dumps(color)};", color_origin)
        emit("  }", at)
    emit("}", nodes[0].origin)
    return "\n".join(lines) + "\n", origins


def sha(raw):
    return hashlib.sha256(raw).hexdigest()


def compile_ui(markup, style, codegen, output):
    if markup.suffix != ".gxml" or style.suffix != ".gcss":
        raise Diagnostic("Expected .gxml and .gcss inputs")
    markup_bytes, xml = load(markup)
    style_bytes, css = load(style)
    ir, origins = lower(parse_gxml(markup.name, xml), parse_gcss(style.name, css))
    output.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=output) as temp:
        stage = Path(temp)
        intermediate = stage / "layout.gui"
        header = stage / "layout.generated.hpp"
        intermediate.write_text(ir, encoding="utf-8", newline="\n")
        run = subprocess.run([str(codegen.resolve(strict=True)), "--output", str(header), str(intermediate)],
                             capture_output=True, encoding="utf-8", errors="replace", timeout=45)
        if run.returncode:
            diagnostic = run.stderr.strip()
            match = re.match(r"layout\.gui:(\d+):\d+: (.*)", diagnostic)
            if match and 1 <= int(match[1]) <= len(origins):
                source = origins[int(match[1]) - 1]
                Origin(source["source"], source["line"]).error(match[2])
            raise Diagnostic(diagnostic or f"Native backend exited with code {run.returncode}")
        native = header.read_bytes()
        header_origins = []
        for index, line in enumerate(native.decode("utf-8").splitlines(), 1):
            if line.startswith("// gui-map "):
                marker = json.loads(line.removeprefix("// gui-map "))
                source = origins[marker["source_line"] - 1]
                header_origins.append({**source, "generated_line": index + 2, "context": marker["context"]})
        source_map = {
            "format": 1,
            "sources": {markup.name: sha(markup_bytes), style.name: sha(style_bytes)},
            "artifacts": {intermediate.name: sha(intermediate.read_bytes()), header.name: sha(native)},
            "intermediate_lines": origins,
            "native_lines": header_origins,
        }
        map_file = stage / "layout.map.json"
        map_file.write_text(json.dumps(source_map, ensure_ascii=False, indent=2) + "\n", encoding="utf-8", newline="\n")
        for file in (intermediate, header, map_file):
            target = output / file.name
            if not target.exists() or target.read_bytes() != file.read_bytes():
                file.replace(target)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--markup", type=Path, required=True)
    parser.add_argument("--style", type=Path, required=True)
    parser.add_argument("--codegen", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    try:
        compile_ui(args.markup, args.style, args.codegen, args.output)
    except (OSError, Diagnostic, subprocess.TimeoutExpired) as error:
        parser.exit(1, f"{error}\n")


if __name__ == "__main__":
    main()

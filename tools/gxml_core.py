"""Lower validated GXML and GCSS into a typed, in-memory Core Document."""

import json

import gcss_core
from gxml_schema import MAX_DEPTH, MAX_NODES, Reference


def resolved_resources(nodes):
    raw = {node.element.attributes["id"]: node.properties for node in nodes if node.element.tag == "Resource"}
    values = {}
    for name, resource in raw.items():
        value = resource["value"]
        while isinstance(value, Reference):
            value = raw[value.name]["value"]
        values[name] = (resource["type"], value)
    return values


def expand(nodes, resources):
    children = [[] for _ in nodes]
    for index, node in enumerate(nodes):
        parent = node.element.parent
        if parent is not None:
            children[parent].append(index)
    templates = {node.element.attributes["id"]: children[index][0] for index, node in enumerate(nodes)
                 if node.element.tag in ("Component", "Template")}
    expanded = []

    def append(index, parent, prefix, depth, instance=None, overrides=None, classes=(), aliases=()):
        node = nodes[index]
        element = node.element
        at, name = element.origin, element.attributes["id"]
        if depth > MAX_DEPTH or len(expanded) == MAX_NODES:
            at.error(f"Expanded document exceeds {MAX_NODES} nodes or depth {MAX_DEPTH}", "E_LIMIT")
        properties = {**node.properties, **(overrides or {})}
        if "x" in properties or "y" in properties:
            at.error("Core documents use flow layout for child positions", "E_CORE")
        joined = f"{prefix}/{name}" if prefix else name
        identity = instance or joined
        passed_classes = tuple(dict.fromkeys((*element.attributes.get("class", "").split(), *classes)))
        if instance and name != instance.rsplit("/", 1)[-1]:
            aliases = (*aliases, name)
        if element.tag == "Use":
            target = templates[node.properties["component"]]
            return append(target, parent, prefix, depth, identity,
                          {key: properties[key] for key in ("width", "height") if key in properties}, passed_classes, aliases)
        kind = gcss_core.TYPES.get(element.tag)
        if not kind:
            at.error(f"No Core document runtime for {element.tag!r}", "E_CORE")

        def resolved(key, default=None):
            raw = properties.get(key, default)
            return resources[raw.name][1] if isinstance(raw, Reference) and raw.category == "resource" else raw

        style = {key: resolved(key) for key in ("width", "height", "color", "font") if key in properties}
        if "font" in style:
            style["font-id"] = style.pop("font")
        text, enabled = resolved("text", ""), resolved("enabled", True)
        command = properties.get("onChange") or properties.get("onClick")
        emitted = len(expanded)
        expanded.append((identity, parent, kind, passed_classes, aliases, properties.get("orientation") == "horizontal",
                         properties.get("columns", 1), style, text, enabled, command.name if command else ""))
        for child in children[index]:
            if nodes[child].slot == "content":
                append(child, emitted, identity if instance else prefix, depth + 1)

    append(0, None, "", 1)
    return expanded


def string(value):
    return json.dumps(value, ensure_ascii=False)


def strings(values):
    return "{" + ", ".join(map(string, values)) + "}"


def style_initializer(properties):
    values = []
    for name in ("width", "height", "gap", "font-size", "padding", "color", "background-color", "font-id"):
        value = properties.get(name)
        if value is None:
            values.append("{}")
        elif name == "padding":
            values.append("LayoutInsets{" + ", ".join(map(str, value)) + "}")
        elif name in ("color", "background-color"):
            values.append("RenderColor{" + ", ".join(str(int(value[i:i + 2], 16)) for i in (1, 3, 5)) + "}")
        elif name == "font-id":
            values.append(str(value) + "ull")
        else:
            values.append(str(value))
    return "{" + ", ".join(values) + "}"


def node_initializer(node):
    identity, parent, kind, classes, aliases, horizontal, columns, style, text, enabled, command = node
    text_field = text.name if isinstance(text, Reference) else ""
    enabled_field = enabled.name if isinstance(enabled, Reference) else ""
    fields = [string(identity), str(parent) if parent is not None else "{}", "DocumentKind::" + kind, strings(classes),
              strings(aliases), str(horizontal).lower(), str(columns), style_initializer(style),
              string("" if text_field else text), string(text_field), string(enabled_field), string(command),
              str(bool(enabled)).lower()]
    return "            {" + ", ".join(fields) + "},"


def rule_initializer(rule):
    parts, style = rule
    selector = []
    for part in parts:
        fields = ["DocumentKind::" + part.kind if part.kind else "{}", string(part.id), strings(part.classes),
                  "DocumentState::" + part.state, str(part.root).lower(), "DocumentRelation::" + part.relation]
        selector.append("{" + ", ".join(fields) + "}")
    return "            {{" + ", ".join(selector) + "}, " + style_initializer(style) + "},"


def emit_header(nodes, css_file, css):
    resources = resolved_resources(nodes)
    expanded = expand(nodes, resources)
    rules = gcss_core.parse_core_style(css_file, css, resources)
    symbol = "document_" + expanded[0][0].replace("-", "_")
    return "\n".join([
        "// Generated from validated GXML/GCSS by gxmlc --compile-core.",
        "#pragma once", "#include <graphics-ui/core/document.hpp>", "",
        "namespace graphics_ui::generated {", f"inline core::Document {symbol}() {{", "    using namespace core;",
        "    return {", "        {", *map(node_initializer, expanded), "        },",
        "        {", *map(rule_initializer, rules), "        }", "    };", "}", "}", "",
    ])

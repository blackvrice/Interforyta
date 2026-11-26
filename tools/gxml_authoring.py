"""Tolerant cursor queries over the compiler's registered types and editor buffers."""

from dataclasses import dataclass
import json
import re

import gcss_core
import gxml_schema as schema

NAME = r"[A-Za-z_][A-Za-z0-9_.:-]*"
TAG = re.compile(rf"</?(?P<name>{NAME})?")
ATTRIBUTE = re.compile(rf'''(?P<name>{NAME})\s*=\s*(?:"(?P<double>[^"]*)(?:"|$)|'(?P<single>[^']*)(?:'|$))''')
WORD = re.compile(r"[A-Za-z0-9_-]")
CSS_COMMENT = re.compile(r"/\*[\s\S]*?(?:\*/|$)")
CSS_TOKEN = re.compile(rf"({gcss_core.TOKEN.pattern})\s*:")
CSS_REFERENCE = re.compile(r"(var|resource)\(\s*([a-z0-9-]*)\Z")


@dataclass
class Attribute:
    value: str
    start: int
    stop: int


@dataclass
class Tag:
    name: str
    start: int
    end: int
    name_end: int
    attributes: dict[str, Attribute]
    parent: str
    closing: bool
    finished: bool

    @property
    def kind(self):
        return self.name.rsplit(":", 1)[-1]


def tags(text):
    result, stack = [], []
    cursor = 0
    while (start := text.find("<", cursor)) != -1:
        for prefix, ending in (("<!--", "-->"), ("<?", "?>")):
            if text.startswith(prefix, start):
                stop = text.find(ending, start + len(prefix))
                cursor = len(text) if stop < 0 else stop + len(ending)
                break
        else:
            match = TAG.match(text, start)
            name = match["name"] or ""
            cursor, quote = match.end(), ""
            while cursor < len(text):
                character = text[cursor]
                if quote and character == quote:
                    quote = ""
                elif not quote and character in "\"'":
                    quote = character
                elif not quote and character in "<>":
                    break
                cursor += 1
            finished = text[cursor:cursor + 1] == ">"
            body = text[match.end():cursor]
            attributes = {}
            for attribute in ATTRIBUTE.finditer(body):
                group = "double" if attribute["double"] is not None else "single"
                attributes[attribute["name"]] = Attribute(attribute[group], match.end() + attribute.start(group),
                                                          match.end() + attribute.end(group))
            closing = text.startswith("</", start)
            tag = Tag(name, start, cursor + finished, match.end(), attributes, stack[-1] if stack else "", closing, finished)
            result.append(tag)
            if finished and name:
                if closing:
                    if stack and stack[-1] == name:
                        stack.pop()
                elif not body.rstrip().endswith("/"):
                    stack.append(name)
            cursor += finished
    return result


def current_tag(parsed, offset):
    return next((tag for tag in parsed if tag.start < offset <= tag.end and (offset < tag.end or not tag.finished)), None)


def attribute_at(tag, offset):
    return next(((name, value) for name, value in tag.attributes.items() if value.start <= offset <= value.stop), (None, None))


def word(text, offset):
    start = end = offset
    while start and WORD.fullmatch(text[start - 1]):
        start -= 1
    while end < len(text) and WORD.fullmatch(text[end]):
        end += 1
    return start, end


def definitions(parsed, kinds=None):
    return {tag.attributes["id"].value: tag for tag in parsed
            if not tag.closing and "id" in tag.attributes and (kinds is None or tag.kind in kinds)}


def typed_resources(parsed, kind):
    return {name: tag for name, tag in definitions(parsed, {"Resource"}).items()
            if "type" in tag.attributes and tag.attributes["type"].value == kind}


def clean_css(text):
    return CSS_COMMENT.sub(lambda comment: re.sub(r"[^\r\n]", " ", comment[0]), text)


def completion_items(source, start, end, cursor, labels, kind, decorate=lambda item: item):
    prefix = source.text[start:cursor]
    return [{"label": label, "kind": kind, "textEdit": {"range": source.range(start, end), "newText": decorate(label)}}
            for label in sorted(set(labels)) if label.lower().startswith(prefix.lower())]


def xml_values(tag, name, parsed, model):
    spec = schema.TYPES.get(tag.kind)
    prop = spec.properties.get(name) if spec else None
    if name == "xmlns" and tag.kind == "Window":
        return [schema.NAMESPACE]
    if name == "component" and tag.kind == "Use":
        return definitions(parsed, {"Component", "Template"})
    if not prop:
        return []
    labels = {"axis": ["vertical", "horizontal"], "bool": ["true", "false"],
              "resource_type": sorted(schema.RESOURCE_TYPES)}.get(prop.kind, [])
    if prop.kind == "slot":
        parent = schema.TYPES.get(tag.parent.rsplit(":", 1)[-1])
        return [key for key, slot in parent.slots.items() if slot.category == spec.category] if parent else []
    if prop.kind == "command":
        binding = tag.attributes.get(prop.writes_binding)
        binding = schema.BINDING.fullmatch(binding.value) if binding else None
        return [key for key, command in model.commands.items() if command.argument == prop.argument and
                (not prop.writes_binding or binding and command.writes == binding[1])]
    if prop.kind == "resource_value" and "type" in tag.attributes:
        own_id = tag.attributes.get("id")
        return ["{Resource " + key + "}" for key in typed_resources(parsed, tag.attributes["type"].value)
                if own_id is None or own_id.value != key]
    if prop.binding:
        mode = ", Mode=TwoWay" if prop.binding == "TwoWay" else ""
        labels.extend("{Binding " + key + mode + "}" for key, field in model.fields.items() if field.kind == prop.kind and
                      (prop.binding != "TwoWay" or field.dependencies is None))
    if prop.resource:
        labels.extend("{Resource " + key + "}" for key in typed_resources(parsed, prop.kind))
    return labels


def xml_completion(source, offset, parsed, model):
    tag = current_tag(parsed, offset)
    if not tag:
        return []
    if offset <= tag.name_end and not tag.closing:
        parent = schema.TYPES.get(tag.parent.rsplit(":", 1)[-1])
        categories = {slot.category for slot in parent.slots.values()} if parent else {"root"}
        labels = [key for key, spec in schema.TYPES.items() if spec.category in categories and
                  (key in gcss_core.TYPES or key == "Use" or spec.category == "definition")]
        return completion_items(source, tag.name_end - len(tag.kind), tag.name_end, offset, labels, 7)
    spec = schema.TYPES.get(tag.kind)
    if not spec or tag.closing:
        return []
    name, value = attribute_at(tag, offset)
    if value:
        labels = xml_values(tag, name, parsed, model)
        before = source.text[value.start:offset]
        if prefix := re.match(r"\{(Binding|Resource)\s+", before):
            category = prefix[1]
            start = value.start + prefix.end()
            end = word(source.text, offset)[1]
            if any(character not in "-_" and not character.isalnum() for character in source.text[start:offset]):
                return []
            choices = [label[len(category) + 2:].split(",")[0].removesuffix("}") for label in labels
                       if label.startswith("{" + category + " ")]
            return completion_items(source, start, end, offset, choices, 12)
        return completion_items(source, value.start, value.stop, offset, labels, 12)
    start, end = word(source.text, offset)
    labels = [key for key in spec.properties if key not in ("x", "y")]
    if tag.kind == "Window":
        labels.append("xmlns")
    labels = [key for key in labels if key not in tag.attributes or key == source.text[start:end]]
    attach = not source.text[end:].lstrip().startswith("=")
    return completion_items(source, start, end, offset, labels, 10, lambda label: label + '=""' if attach else label)


def css_region(text, offset):
    prefix = text[:offset]
    opened, closed = prefix.rfind("{"), prefix.rfind("}")
    return opened > closed, max(opened, closed)


def css_completion(source, offset, markup):
    text = clean_css(source.text)
    if any(match.start() <= offset < match.end() for match in CSS_COMMENT.finditer(source.text)):
        return []
    inside, boundary = css_region(text, offset)
    start, end = word(text, offset)
    if not inside:
        marker = text[start - 1:start] if start else ""
        labels = gcss_core.TYPES
        if marker == "#":
            labels = definitions(markup)
        elif marker == ".":
            labels = [item for tag in markup if "class" in tag.attributes for item in tag.attributes["class"].value.split()]
        elif marker == ":":
            labels = [*gcss_core.STATES, "root"]
        return completion_items(source, start, end, offset, labels, 7)
    statement = max(boundary, text.rfind(";", boundary, offset)) + 1
    before = text[statement:offset]
    if ":" not in before:
        return completion_items(source, start, end, offset, gcss_core.PROPERTIES, 10,
                                lambda name: name if text[end:].lstrip().startswith(":") else name + ": ")
    name = before.split(":", 1)[0].strip()
    if reference := CSS_REFERENCE.search(before):
        labels = ([token[1] for token in CSS_TOKEN.finditer(text)] if reference[1] == "var" else
                  typed_resources(markup, gcss_core.PROPERTIES.get(name)))
        return completion_items(source, start, end, offset, labels, 12)
    kind = gcss_core.PROPERTIES.get(name)
    labels = {"length": ("8px",), "padding": ("0", "8px"), "color": ("#ffffff", "resource("), "font": ("1", "resource(")}
    return completion_items(source, start, end, offset, ["var(", *labels.get(kind, ())], 12)


def json_keys(text, start=0):
    decoder = json.JSONDecoder()
    cursor = re.compile(r"\s*\{\s*").match(text, start)
    if not cursor:
        return
    start = cursor.end()
    while text[start:start + 1] == '"':
        key, end = decoder.raw_decode(text, start)
        value_start = re.compile(r"\s*:\s*").match(text, end).end()
        _, value_end = decoder.raw_decode(text, value_start)
        yield key, start + 1, end - 1, value_start
        comma = re.compile(r"\s*,\s*").match(text, value_end)
        if not comma:
            return
        start = comma.end()


def model_location(source, group, name):
    if source:
        try:
            start = next(item[3] for item in json_keys(source.text) if item[0] == group)
            _, first, last, _ = next(item for item in json_keys(source.text, start) if item[0] == name)
            return {"uri": source.uri, "range": source.range(first, last)}
        except (ValueError, AttributeError, StopIteration):
            pass
    return None


def declaration(source, tag):
    value = tag.attributes["id"]
    return {"uri": source.uri, "range": source.range(value.start, value.stop)}


def xml_details(source, offset, parsed, analysis):
    tag = current_tag(parsed, offset)
    spec = schema.TYPES.get(tag.kind) if tag else None
    if not spec:
        return None, None
    model = analysis.model if analysis else schema.Model()
    if offset <= tag.name_end:
        properties = ", ".join(f"`{key}`" for key, value in spec.properties.items() if value.required)
        return f"`{tag.kind}` · GXML {spec.category}\n\nRequired attributes: {properties or 'none'}", None
    name, value = attribute_at(tag, offset)
    if value:
        if name == "component" and tag.kind == "Use":
            target = definitions(parsed, {"Component", "Template"}).get(value.value)
            return (f"`{value.value}` · GXML {target.kind}", declaration(source, target)) if target else (None, None)
        if resource := schema.RESOURCE.fullmatch(value.value):
            target = definitions(parsed, {"Resource"}).get(resource[1])
            return (f"`{resource[1]}` · GXML resource", declaration(source, target)) if target else (None, None)
        if binding := schema.BINDING.fullmatch(value.value):
            field = model.fields.get(binding[1])
            if field:
                return f"`{binding[1]}` · {field.kind} field ({binding[2] or 'OneWay'})", model_location(
                    analysis.model_source, "fields", binding[1])
        if spec.properties.get(name) and spec.properties[name].kind == "command":
            command = model.commands.get(value.value)
            if command:
                return f"`{value.value}` · command ({command.argument or 'no argument'})", model_location(
                    analysis.model_source, "commands", value.value)
    start, end = word(source.text, offset)
    item = source.text[start:end]
    prop = spec.properties.get(item)
    return (f"`{item}` · {prop.kind} attribute", None) if prop else (None, None)


def css_details(source, offset, markup, markup_source):
    text = clean_css(source.text)
    start, end = word(text, offset)
    token = text[start:end]
    inside, _ = css_region(text, offset)
    prefix = text[:start]
    if inside and token.startswith("--"):
        match = next((item for item in reversed(list(CSS_TOKEN.finditer(text))) if item[1] == token), None)
        if match:
            return f"`{token}` · GCSS theme token", {"uri": source.uri, "range": source.range(*match.span(1))}
    if markup_source and ((not inside and prefix.endswith("#")) or (inside and re.search(r"resource\(\s*$", prefix))):
        tag = definitions(markup, {"Resource"} if inside else None).get(token)
        if tag:
            return f"`{token}` · {tag.kind} in the related GXML document", declaration(markup_source, tag)
    if inside and token in gcss_core.PROPERTIES:
        return f"`{token}` · GCSS {gcss_core.PROPERTIES[token]} property", None
    if not inside and prefix.endswith(":") and (token in gcss_core.STATES or token == "root"):
        return f"`:{token}` · GCSS state selector", None
    if not inside and token in gcss_core.TYPES:
        return f"`{token}` · GCSS type selector", None
    return None, None


def query(kind, source, position, analysis):
    if not source or source.issue:
        return [] if kind == "completion" else None
    offset = source.offset(position)
    markup = analysis.markup if analysis else None
    parsed = tags(markup.text) if markup and not markup.issue else []
    if source.path.suffix == ".gxml":
        if kind == "completion":
            return xml_completion(source, offset, parsed, analysis.model if analysis else schema.Model())
        detail, location = xml_details(source, offset, parsed, analysis)
    elif source.path.suffix == ".gcss":
        if kind == "completion":
            return css_completion(source, offset, parsed)
        detail, location = css_details(source, offset, parsed, markup)
    else:
        return [] if kind == "completion" else None
    return {"contents": {"kind": "markdown", "value": detail}} if kind == "hover" and detail else (
        location if kind == "definition" else None)

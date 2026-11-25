"""Exercise the restricted language front ends, native backend, and both runtime routes."""
import argparse
import json
from pathlib import Path
import random
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import gxmlc
import gcss_core
import gxml_core
import gxml_schema as schema

SAMPLE = ROOT / "prototypes/gxml"
XML = (SAMPLE / "settings.gxml").read_text(encoding="utf-8")
CSS = (SAMPLE / "settings.gcss").read_text(encoding="utf-8")
REGISTERED = (SAMPLE / "registered.gxml").read_text(encoding="utf-8")
MODEL_SOURCE = (SAMPLE / "registered.model.json").read_text(encoding="utf-8")
CORE_XML = (SAMPLE / "core-settings.gxml").read_text(encoding="utf-8")
CORE_CSS = (SAMPLE / "core-settings.gcss").read_text(encoding="utf-8")


class Frontend(unittest.TestCase):
    def check_lower(self, xml=XML, css=CSS):
        return gxmlc.lower(gxmlc.parse_gxml("settings.gxml", xml), gxmlc.parse_gcss("settings.gcss", css))

    def test_specificity_and_order(self):
        ir, origins = self.check_lower()
        self.assertIn("      320,\n", ir)
        self.assertIn('text_color: "#79cfdf";', ir)
        line = ir.splitlines().index('    text_color: "#79cfdf";')
        self.assertEqual(origins[line], {"source": "settings.gcss", "line": 7})
        self.assertIn("      300,\n", self.check_lower(css=CSS.replace("#settings-username { width: 320px; }\n", ""))[0])
        self.assertIn("    value: username;", ir)
        self.assertIn('    on: "set_username";', ir)

    def test_xml_policy(self):
        namespace = 'xmlns="urn:graphics-ui:gxml"'
        invalid = [
            XML.replace(namespace, 'xmlns="urn:other"'),
            XML.replace("<Window", '<!DOCTYPE Window SYSTEM "urn:forbidden"><Window', 1),
            XML.replace("<Window", '<!DOCTYPE Window [<!ENTITY custom "extra">]><Window', 1),
            XML.replace("<Window", '<?xml-stylesheet href="external.gcss"?><Window', 1),
            XML.replace('encoding="UTF-8"', 'encoding="UTF-16"'),
            XML.replace('id="settings-name"', 'id="settings-title"'),
            XML.replace('x="24"', 'x="4097"', 1),
            XML.replace('text="Settings"', 'text="Settings" src="external.png"'),
            XML.replace('text="{Binding username, Mode=TwoWay}"', 'text="{Binding username}"'),
            XML.replace('onChange="set_username"', 'onChange="set_language"'),
            XML.replace('onClick="save"', 'onClick="save()"'),
            XML.replace("<TextBlock", "<Panel><TextBlock", 1),
            XML.replace('text="Settings"', 'text="{Binding username, Mode=OneTime}"'),
            XML.replace('text="Settings"', 'text="&#13;"'),
            XML + (" " * gxmlc.MAX_BYTES),
            f'<Window {namespace} id="root">' +
            "".join(f'<TextBlock id="item-{index}"/>' for index in range(gxmlc.MAX_NODES)) + '</Window>',
        ]
        for index, xml in enumerate(invalid):
            with self.subTest(case=index), self.assertRaises(gxmlc.Diagnostic):
                self.check_lower(xml=xml)

    def test_style_policy(self):
        invalid = [
            '@import "external.gcss";', '.field:hover { color: #112233; }', 'Window Button { color: #112233; }',
            '.field { color: url(somewhere); }', '.field { width: 0px; }', '.field { width: 20%; }',
            '.field { color: #112233 }', '.field { }', '.field { unknown: 2px; }',
            'Window { width: 300px; }', "/* unclosed", " " * (gxmlc.MAX_BYTES + 1),
            ".field { " + "width: 32px; " * 17 + "}", ".none { color: #112233; }\n" * 129,
        ]
        for index, css in enumerate(invalid):
            with self.subTest(case=index), self.assertRaises(gxmlc.Diagnostic):
                self.check_lower(css=css)

    def test_deterministic_mutation_smoke(self):
        rng = random.Random(40801)
        alphabet = ["<", ">", "{", "}", '"', ":", ";", "/", "!", "🙂", "\x00", "&", "\n"]
        for kind, original in enumerate((XML, CSS)):
            for index in range(128):
                start = rng.randrange(len(original))
                mutated = original[:start] + rng.choice(alphabet) + original[start + rng.randrange(3):]
                try:
                    args = {"xml" if kind == 0 else "css": mutated}
                    result = self.check_lower(**args)
                except gxmlc.Diagnostic:
                    continue
                with self.subTest(kind=kind, mutation=index):
                    self.assertEqual(result, self.check_lower(**args))


class RegisteredSchema(unittest.TestCase):
    @staticmethod
    def document(children=""):
        return f'<Window xmlns="{schema.NAMESPACE}" id="root">{children}</Window>'

    def check(self, xml=REGISTERED, model=MODEL_SOURCE):
        return schema.validate_document("ui.gxml", xml, schema.parse_model("model.json", model))

    def test_registered_types_slots_defaults_and_typed_references(self):
        nodes = self.check()
        self.assertEqual(len(nodes), 13)
        by_id = {node.element.attributes["id"]: node for node in nodes}
        self.assertEqual(by_id["settings"].properties, {"columns": 2})
        self.assertEqual(by_id["card-content"].properties, {"orientation": "vertical"})
        self.assertEqual(by_id["summary-card"].slot, "definitions")
        self.assertEqual(by_id["current-summary"].slot, "content")
        self.assertEqual(by_id["accent"].properties["value"], "#3366aa")
        self.assertEqual(by_id["body-font"].properties["value"], 1)
        self.assertEqual(by_id["caption-color"].properties["value"], schema.Reference("resource", "accent"))
        self.assertEqual(by_id["username"].properties["text"], schema.Reference("binding", "username", "TwoWay"))
        self.assertEqual(by_id["status"].properties["font"], schema.Reference("resource", "body-font"))
        descriptions = schema.describe_schema()
        self.assertEqual(descriptions["types"]["ScrollView"]["slots"]["content"]["maximum"], 1)
        self.assertEqual(descriptions["types"]["TextBlock"]["legacy_role"], "label")
        change = descriptions["types"]["TextBox"]["properties"]["onChange"]
        self.assertEqual((change["argument"], change["writes_binding"]), ("text", "text"))

    def test_registered_location_namespace_property_and_slot_errors(self):
        for xml, code in (
            (self.document('\n  <TextBlock xmlns="urn:foreign" id="a"/>'), "E_NAMESPACE"),
            (self.document('\n  <Unregistered id="a"/>'), "E_TYPE"),
            (self.document('\n  <TextBlock id="a" xmlns:x="urn:extra" x:text="text"/>'), "E_PROPERTY"),
            (self.document('\n  <TextBox id="a"/>'), "E_PROPERTY"),
            (self.document('\n  <Grid id="a" columns="0"/>'), "E_VALUE"),
            (self.document('\n  <Panel id="root"/>'), "E_ID"),
            (self.document('\n  <Panel id="a" slot="definitions"/>'), "E_SLOT"),
            (self.document('\n  <ScrollView id="a"/>'), "E_SLOT"),
            (self.document('\n  <Panel id="a"><Resource id="r" type="color" value="#123456"/></Panel>'), "E_SLOT"),
            (self.document('\n  <TextBlock id="a"><TextBlock id="b"/></TextBlock>'), "E_SLOT"),
            (self.document('\n  <ScrollView id="a"><Panel id="b"/><Panel id="c"/></ScrollView>'), "E_SLOT"),
        ):
            with self.subTest(code=code, xml=xml), self.assertRaisesRegex(gxmlc.Diagnostic, rf"^ui\.gxml:2:\d+: {code}:"):
                self.check(xml)
        with self.assertRaisesRegex(gxmlc.Diagnostic, r"^ui\.gxml:2:3: E_TYPE:"):
            self.check(self.document('\n  <Unknown id="new"/>'))

    def test_reference_and_event_types(self):
        for before, after, code in (
            ('{Resource caption-color}', '{Resource missing-color}', 'E_REFERENCE'),
            ('{Resource caption-color}', '{Resource body-font}', 'E_TYPE'),
            ('value="#3366AA"', 'value="https://example.invalid/asset"', 'E_VALUE'),
            ('value="#3366AA"', 'value="{Resource body-font}"', 'E_TYPE'),
            ('component="summary-card"', 'component="missing-card"', 'E_REFERENCE'),
            ('onClick="save"', 'onClick="set_username"', 'E_TYPE'),
            ('onClick="save"', 'onClick="unregistered"', 'E_REFERENCE'),
            ('{Binding valid}', '{Binding username}', 'E_TYPE'),
            ('{Binding status}', '{Binding missing}', 'E_REFERENCE'),
            ('{Binding username, Mode=TwoWay}', '{Binding status, Mode=TwoWay}', 'E_TYPE'),
            ('{Binding username, Mode=TwoWay}', '{Binding username}', 'E_BINDING'),
        ):
            with self.subTest(after=after), self.assertRaisesRegex(gxmlc.Diagnostic, rf"^ui\.gxml:\d+:\d+: {code}:"):
                self.check(REGISTERED.replace(before, after))
        model = json.loads(MODEL_SOURCE)
        model["fields"]["other"] = {"type": "text"}
        model["commands"]["set_username"]["writes"] = "other"
        with self.assertRaisesRegex(gxmlc.Diagnostic, "E_BINDING: TwoWay binding requires"):
            self.check(model=json.dumps(model))

    def test_component_resource_and_binding_cycles(self):
        loop = self.document('<Component id="first"><Use id="next" component="second"/></Component>'
                             '<Component id="second"><Use id="back" component="first"/></Component>')
        with self.assertRaisesRegex(gxmlc.Diagnostic, "E_CYCLE: component cycle: first -> second -> first"):
            self.check(loop)
        with self.assertRaisesRegex(gxmlc.Diagnostic, "E_CYCLE: resource cycle: accent -> caption-color -> accent"):
            self.check(REGISTERED.replace('#3366AA', '{Resource caption-color}'))
        model = json.loads(MODEL_SOURCE)
        model["fields"]["username"]["depends"] = ["status"]
        with self.assertRaisesRegex(gxmlc.Diagnostic, "E_CYCLE: binding cycle: username -> status -> username"):
            self.check(model=json.dumps(model))
        with self.assertRaisesRegex(gxmlc.Diagnostic, "E_REFERENCE: Unknown component 'missing'"):
            self.check(loop.replace('component="first"', 'component="missing"'))

    def test_limits_and_rejects_external_markup(self):
        nested = self.document("".join(f'<Panel id="p-{n}">' for n in range(31)) + "</Panel>" * 31)
        self.assertEqual(len(self.check(nested)), schema.MAX_DEPTH)
        for invalid, code in (
            (nested.replace('</Panel>', '<Panel id="last"/></Panel>', 1), 'E_LIMIT'),
            (self.document('<TextBlock id="a" ' + ' '.join(f'a{n}="x"' for n in range(16)) + '/>'), 'E_LIMIT'),
            (self.document() + " " * schema.MAX_BYTES, 'E_LIMIT'),
            ('<!DOCTYPE Window SYSTEM "https://example.invalid/model.dtd">' + self.document(), 'E_XML'),
            ('<?xml-stylesheet href="unsafe.gcss"?>' + self.document(), 'E_XML'),
        ):
            with self.subTest(code=code), self.assertRaisesRegex(gxmlc.Diagnostic, f"{code}:"):
                self.check(invalid)
        panels = ['<Panel id="p-{0}">{1}</Panel>'.format(group, ''.join(
            f'<TextBlock id="n-{group}-{index}"/>' for index in range(count)))
            for group, count in enumerate((128, 128, 128, 123))]
        self.assertEqual(len(self.check(self.document("".join(panels)))), schema.MAX_NODES)
        panels[-1] = panels[-1].replace('</Panel>', '<TextBlock id="extra"/></Panel>')
        with self.assertRaisesRegex(gxmlc.Diagnostic, "E_LIMIT:"):
            self.check(self.document("".join(panels)))

    def test_untrusted_model_shape_and_dependencies(self):
        for bad, code in (
            ('{"format":1,"format":1,"fields":{},"commands":{}}', 'E_MODEL'),
            ('{"format":true,"fields":{},"commands":{}}', 'E_MODEL'),
            ('{"format":1,"fields":{"valid":{"type":"bool","depends":["missing"]}},"commands":{}}', 'E_REFERENCE'),
            ('{"format":1,"fields":{"valid":{"type":[]}},"commands":{}}', 'E_MODEL'),
            ('{"format":1,"fields":{},"commands":{"save":{"argument":null,"writes":[]}}}', 'E_MODEL'),
            (' ' * (schema.MAX_BYTES + 1), 'E_LIMIT'),
        ):
            with self.subTest(code=code, preview=bad[:100]), self.assertRaisesRegex(gxmlc.Diagnostic, rf"model\.json:1:1: {code}:"):
                schema.parse_model("model.json", bad)

    def test_schema_cli(self):
        cli = [sys.executable, ROOT / "tools/gxmlc.py"]
        description = checked([*cli, "--describe-schema"])
        self.assertEqual(description, json.loads(json.dumps(schema.describe_schema())))
        result = checked([*cli, "--validate", "--markup", SAMPLE / "registered.gxml", "--model", SAMPLE / "registered.model.json"])
        self.assertEqual(result, {"schema": schema.VERSION, "nodes": 13, "components": 1, "resources": 3})
        settings = checked([*cli, "--validate", "--markup", SAMPLE / "settings.gxml", "--model", SAMPLE / "registered.model.json"])
        self.assertEqual(settings, {"schema": schema.VERSION, "nodes": 5, "components": 0, "resources": 0})
        missing_model = run([*cli, "--validate", "--markup", SAMPLE / "registered.gxml"])
        self.assertEqual(missing_model.returncode, 1)
        self.assertRegex(missing_model.stderr, r"^registered\.gxml:8:7: E_REFERENCE: Unknown binding field 'status'")


class CoreFrontend(unittest.TestCase):
    @staticmethod
    def nodes(xml=CORE_XML):
        return schema.validate_document("core.gxml", xml, schema.parse_model("model.json", MODEL_SOURCE))

    @staticmethod
    def header(nodes, css):
        resources = gxml_core.resolved_resources(nodes)
        return gxml_core.emit_header(gxml_core.expand(nodes), gcss_core.parse_core_style("app.gcss", css, resources), resources)

    def test_expanded_component_template_and_resource_types(self):
        nodes = self.nodes()
        resources = gxml_core.resolved_resources(nodes)
        self.assertEqual(resources["ink"], ("color", "#cdd8ef"))
        self.assertEqual((resources["ui-font"], resources["save-label"]), (("font", 2), ("text", "Save")))
        cpp = self.header(nodes, CORE_CSS)
        self.assertIn('document_settings()', cpp)
        self.assertIn('"summary", 1, DocumentKind::stack_panel, {"featured"}, {"caption-card", "card-template"}', cpp)
        self.assertIn('"summary/status"', cpp)
        self.assertIn('"mirror/status"', cpp)
        modified = CORE_XML.replace('component="summary-card" class="featured"', 'component="summary-card" class="featured" width="120"')
        lowered = {node.id: node for node in gxml_core.expand(self.nodes(modified))}
        self.assertEqual(lowered["summary"].style["width"], 120)
        self.assertNotIn("width", lowered["mirror"].style)

    def test_gcss_tokens_and_selectors(self):
        css = (':root { --primary: #aabbcc; --ink: var(--primary); }\n'
               'Grid /* a brace { } */ > TextBox.field:focus { color: var(--ink); padding: 1px 2px 3px 4px; }\n'
               '.featured TextBlock { font-id: resource(ui-font); gap: 0; }')
        resources = {"ui-font": ("font", 2)}
        first, second = gcss_core.parse_core_style("app.gcss", css, resources)
        self.assertEqual((first.selector[1].relation, first.selector[1].state, first.selector[1].classes),
                         ("child", "focus", ["field"]))
        self.assertEqual(first.style, {"color": "#aabbcc", "padding": [4, 1, 2, 3]})
        self.assertEqual((second.selector[1].relation, second.style),
                         ("descendant", {"font-id": schema.Reference("resource", "ui-font"), "gap": 0}))
        for value, code in (
            ('Button > > Panel { width: 1px; }', 'E_GCSS'),
            ('Button, Panel { width: 1px; }', 'E_GCSS'),
            ('Button:hover:pressed { width: 1px; }', 'E_GCSS'),
            ('Button { color: resource(ui-font); }', 'E_GCSS'),
            ('Button { color: url(https://example.invalid/color); }', 'E_GCSS'),
            ('Button { --ink: #111111; }', 'E_GCSS'),
            ('Button { color: var(--unknown); }', 'E_GCSS'),
            (':root { --a: var(--b); --b: var(--a); }', 'E_CYCLE'),
        ):
            with self.subTest(value=value), self.assertRaisesRegex(gxmlc.Diagnostic, rf"^app\.gcss:1:\d+: {code}:"):
                gcss_core.parse_core_style("app.gcss", value, resources)

    def test_expansion_limits_and_unavailable_runtime_type(self):
        templates = ['<Template id="t-0"><TextBlock id="leaf"/></Template>']
        for level in range(1, 10):
            templates.append(f'<Template id="t-{level}"><Panel id="p-{level}">'
                             f'<Use id="left-{level}" component="t-{level - 1}"/>'
                             f'<Use id="right-{level}" component="t-{level - 1}"/></Panel></Template>')
        bounded_xml = RegisteredSchema.document("".join(templates) + '<Use id="instance" component="t-9"/>')
        nodes = self.nodes(bounded_xml)
        self.assertLess(len(nodes), schema.MAX_NODES)
        with self.assertRaisesRegex(gxmlc.Diagnostic, r"E_LIMIT: Expanded document"):
            self.header(nodes, "")
        with self.assertRaisesRegex(gxmlc.Diagnostic, r"E_CORE: No Core document runtime for 'ScrollView'"):
            self.header(self.nodes(REGISTERED), "")
        with self.assertRaisesRegex(gxmlc.Diagnostic, r"E_CORE: Core documents use flow layout"):
            self.header(self.nodes(XML), "")

    def test_core_cli_keeps_the_previous_header_on_failure(self):
        with tempfile.TemporaryDirectory() as directory:
            folder = Path(directory)
            style = folder / "local.gcss"
            target = folder / "screen.hpp"
            style.write_text(CORE_CSS, encoding="utf-8")
            cli = [sys.executable, ROOT / "tools/gxmlc.py", "--compile-core", "--markup", SAMPLE / "core-settings.gxml",
                   "--style", style, "--model", SAMPLE / "registered.model.json", "--output", target]
            compiled = run(cli)
            self.assertEqual((compiled.returncode, compiled.stderr), (0, ""))
            baseline, mtime = target.read_bytes(), target.stat().st_mtime_ns
            self.assertEqual(run(cli).returncode, 0)
            self.assertEqual(target.stat().st_mtime_ns, mtime)
            style.write_text("\nButton { color: var(--missing); }", encoding="utf-8")
            rejected = run(cli)
            self.assertEqual(rejected.returncode, 1)
            self.assertRegex(rejected.stderr, r"^local\.gcss:2:\d+: E_GCSS: Unknown theme token")
            self.assertEqual((target.read_bytes(), target.stat().st_mtime_ns), (baseline, mtime))
            style.write_text(CORE_CSS.replace("100px", "101px"), encoding="utf-8")
            self.assertEqual(run(cli).returncode, 0)
            self.assertNotEqual(target.read_bytes(), baseline)


def run(arguments, *, cwd=None):
    return subprocess.run([str(arg) for arg in arguments], cwd=cwd, capture_output=True,
                          encoding="utf-8", errors="replace", timeout=20)


def checked(arguments, *, cwd=None):
    result = run(arguments, cwd=cwd)
    assert result.returncode == 0 and not result.stderr, (result.returncode, result.stderr)
    return json.loads(result.stdout)


def integration(codegen, exe, generated):
    with tempfile.TemporaryDirectory() as directory:
        root = Path(directory)
        aot = checked([exe, "--aot"], cwd=root)
        preview = checked([exe, "--preview", generated / "layout.gui"], cwd=root)
        assert aot.pop("frontend_calls") == 0 and preview.pop("frontend_calls") == 1
        assert aot == preview
        frames = aot["frames"]
        assert [frame["event"] for frame in frames] == ["initial", "clear", "invalid_save", "edit", "save"]
        assert aot["save_count"] == 1
        views = [{item["id"]: item for item in frame["nodes"]} for frame in frames]
        assert [view["settings-save"]["enabled"] for view in views] == [True, False, False, True, True]
        assert [view["settings-username"]["bounds"][2] for view in views] == [320] * 5
        assert views[1]["settings-username"]["value"] == views[2]["settings-name"]["text"] == ""
        assert views[3]["settings-username"]["value"] == views[4]["settings-name"]["text"] == "한글🙂"
        assert any(item["color"] == "#79cfdf" and item["node"] == "settings-title" and item["op"] == "text"
                   for item in frames[0]["paint"])

        markup, style = root / "settings.gxml", root / "settings.gcss"
        markup.write_text(XML, encoding="utf-8", newline="\n")
        style.write_text(CSS, encoding="utf-8", newline="\n")
        result = root / "compiled"
        gxmlc.compile_ui(markup, style, codegen, result)
        names = ("layout.gui", "layout.generated.hpp", "layout.map.json")
        original = {name: (result / name).read_bytes() for name in names}
        assert original == {name: (generated / name).read_bytes() for name in names}
        timestamps = {name: (result / name).stat().st_mtime_ns for name in names}
        gxmlc.compile_ui(markup, style, codegen, result)
        assert timestamps == {name: (result / name).stat().st_mtime_ns for name in names}
        source_map = json.loads(original["layout.map.json"])
        assert source_map["sources"] == {path.name: gxmlc.sha(path.read_bytes()) for path in (markup, style)}
        assert source_map["artifacts"] == {name: gxmlc.sha(original[name]) for name in names[:2]}
        assert any(line["source"] == "settings.gcss" and line["context"] == "property.text_color"
                   for line in source_map["native_lines"])
        for content, diagnostic in (
            (XML.replace('onClick="save"', 'onClick="missing"'), "E_NAME"),
            (XML.replace('onClick="save"', 'onClick="set_username"'), "E_TYPE"),
            (XML.replace("{Binding username, Mode=TwoWay}", "{Binding volume, Mode=TwoWay}")
                .replace('onChange="set_username"', 'onChange="set_volume"'), "E_TYPE"),
        ):
            markup.write_text(content, encoding="utf-8", newline="\n")
            with unittest.TestCase().assertRaisesRegex(gxmlc.Diagnostic, rf"^settings\.gxml:\d+: {diagnostic}:"):
                gxmlc.compile_ui(markup, style, codegen, result)
            assert original == {name: (result / name).read_bytes() for name in names}
        markup.write_text(REGISTERED, encoding="utf-8", newline="\n")
        with unittest.TestCase().assertRaisesRegex(gxmlc.Diagnostic, r"^settings\.gxml:\d+: Expected one Window"):
            gxmlc.compile_ui(markup, style, codegen, result)
        assert original == {name: (result / name).read_bytes() for name in names}
        markup.write_text(XML, encoding="utf-8", newline="\n")
        style.write_text(CSS.replace("320px", "312px"), encoding="utf-8", newline="\n")
        gxmlc.compile_ui(markup, style, codegen, result)
        edited = checked([exe, "--preview", result / "layout.gui"], cwd=root)
        assert edited["frames"][0]["nodes"][2]["bounds"][2] == 312
    print("GXML/GCSS: 5 matched frames, 3 remapped type/name failures, reproducible outputs and CSS edit")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for flag in ("codegen", "executable", "generated"):
        parser.add_argument(f"--{flag}", type=Path, required=True)
    args = parser.parse_args()
    suite = unittest.defaultTestLoader.loadTestsFromModule(sys.modules[__name__])
    if not unittest.TextTestRunner(stream=sys.stdout).run(suite).wasSuccessful():
        raise SystemExit(1)
    integration(args.codegen.resolve(), args.executable.resolve(), args.generated.resolve())


if __name__ == "__main__":
    main()

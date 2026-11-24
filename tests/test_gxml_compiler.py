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

SAMPLE = ROOT / "prototypes/gxml"
XML = (SAMPLE / "settings.gxml").read_text(encoding="utf-8")
CSS = (SAMPLE / "settings.gcss").read_text(encoding="utf-8")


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
    suite = unittest.defaultTestLoader.loadTestsFromTestCase(Frontend)
    if not unittest.TextTestRunner(stream=sys.stdout).run(suite).wasSuccessful():
        raise SystemExit(1)
    integration(args.codegen.resolve(), args.executable.resolve(), args.generated.resolve())


if __name__ == "__main__":
    main()

"""Designer patch transactions over LSP and the native Core preview executable."""

import argparse
from base64 import b64decode
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest

from test_gxml_lsp import Client, FIXTURES

OPTIONS = None


def offset(text, point):
    lines = text.splitlines(keepends=True)
    line, column = point["line"], point["character"]
    return sum(len(item) for item in lines[:line]) + len(lines[line].encode("utf-16-le")[:column * 2].decode("utf-16-le"))


class DesignerContracts(unittest.TestCase):
    def setUp(self):
        if OPTIONS is None:
            self.skipTest("Run gxml_designer_contracts through CTest for the native preview executable")
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.folder = Path(folder.name)
        for name in ("core-settings.gxml", "core-settings.gcss", "registered.model.json", ".graphicsui.json"):
            shutil.copyfile(FIXTURES / name, self.folder / name)
        self.xml, self.css = (self.folder / name for name in ("core-settings.gxml", "core-settings.gcss"))
        self.client = Client()
        self.addCleanup(self.client.close)
        self.client.request("initialize", {})
        self.client.notify("initialized", {})
        self.markup = self.xml.read_bytes().decode()
        self.style = self.css.read_bytes().decode()
        self.open(self.xml, self.markup)

    def open(self, path, text):
        self.client.notify("textDocument/didOpen", {"textDocument": {"uri": path.as_uri(), "version": 1, "text": text}})

    def change(self, path, version, text):
        self.client.notify("textDocument/didChange", {"textDocument": {"uri": path.as_uri(), "version": version},
                                                    "contentChanges": [{"text": text}]})

    def request(self, method, **params):
        return self.client.request("graphicsUI/" + method, {"textDocument": {"uri": self.xml.as_uri()}, **params})["result"]

    def preview(self, snapshot):
        result = subprocess.run([OPTIONS.preview], input=b64decode(snapshot["artifact"]), capture_output=True, timeout=20)
        self.assertEqual((result.returncode, result.stderr), (0, b""))
        return json.loads(result.stdout)

    def patch(self, snapshot, **edit):
        return self.request("designPatch", expectedRevision=snapshot["revision"], edit=edit)

    def replacement(self, result, original):
        self.assertTrue(result["ok"], result)
        self.assertEqual(result["before"], original)
        edit = result["edit"]
        first, last = (offset(original, edit["range"][key]) for key in ("start", "end"))
        return original[:first] + edit["newText"] + original[last:], original[first:last]

    def test_native_layout_and_display_recording(self):
        snapshot = self.request("designSnapshot")
        self.assertTrue(snapshot["ready"])
        self.assertEqual(snapshot["sha256"], self.request("documentIr")["sha256"])
        self.assertEqual(snapshot["nodes"][0]["id"], "settings")
        self.assertTrue(next(node for node in snapshot["nodes"] if node["id"] == "summary/status")["shared"])
        frame = self.preview(snapshot)
        self.assertEqual(frame["canvas"], [0, 0, 280, 128])
        self.assertEqual({box["id"] for box in frame["boxes"]}, {node["id"] for node in snapshot["nodes"]})
        self.assertEqual(frame["draws"][0]["rgba"], [24, 32, 48, 255])
        self.assertTrue(any(item.get("text") == "[status]" for item in frame["draws"]))

    def test_markup_patch_preserves_surrounding_source_and_escapes_text(self):
        marked = self.markup.replace('<Button id="save"', '<!-- 보존 🙂 --> <Button id="save"')
        self.change(self.xml, 2, marked)
        snapshot = self.request("designSnapshot")
        result = self.patch(snapshot, kind="markup", id="save", property="text", value='한글 & "말"')
        self.assertEqual(result["version"], 2)
        updated, replaced = self.replacement(result, marked)
        self.assertEqual(replaced, "{Resource save-label}")
        self.assertEqual(updated, marked.replace("{Resource save-label}", "한글 &amp; &quot;말&quot;"))
        self.change(self.xml, 3, updated)
        after = self.request("designSnapshot")
        self.assertTrue(any(item.get("text") == '한글 & "말"' for item in self.preview(after)["draws"]))
        self.assertFalse(self.patch(after, kind="markup", id="save", property="width", value="-3")["ok"])
        self.assertEqual(after["revision"], self.request("designSnapshot")["revision"])

    def test_insert_attribute_preserves_self_closing_tag(self):
        marked = self.markup.replace('onClick="save"/>', 'onClick="save"   />')
        self.change(self.xml, 2, marked)
        current = self.request("designSnapshot")
        updated, previous = self.replacement(self.patch(current, kind="markup", id="save", property="width", value="120"), marked)
        self.assertEqual(previous, "")
        self.assertEqual(updated, marked.replace('onClick="save"   />', 'onClick="save" width="120"   />'))

    def test_style_patch_keeps_comments_and_only_replaces_the_value(self):
        style = "/* 보존 🙂 */\r\n" + self.style.replace("background-color: var(--surface);", "background-color:  var(--surface)  ;")
        self.open(self.css, style)
        current = self.request("designSnapshot")
        rule = next(rule for rule in current["rules"] if rule["selector"].endswith(":root"))
        result = self.patch(current, kind="style", index=rule["index"], property="background-color", value="#123456")
        edited, replaced = self.replacement(result, style)
        self.assertEqual(replaced, "var(--surface)")
        self.assertEqual(edited, style.replace("background-color:  var(--surface)  ;", "background-color:  #123456  ;"))
        self.change(self.css, 2, edited)
        self.assertEqual(self.preview(self.request("designSnapshot"))["draws"][0]["rgba"], [18, 52, 86, 255])

    def test_rejects_old_revisions_and_rechecks_unwatched_companions(self):
        baseline = self.request("designSnapshot")
        self.change(self.xml, 2, self.markup)
        revised = self.request("designSnapshot")
        self.assertEqual(revised["sha256"], baseline["sha256"])
        self.assertNotEqual(revised["revision"], baseline["revision"])
        edit = {"kind": "markup", "id": "settings", "property": "width", "value": "300"}
        self.assertFalse(self.patch(baseline, **edit)["ok"])
        self.css.write_text("Button { unknown-property: 0; }", encoding="utf-8")
        self.assertFalse(self.patch(revised, **edit)["ok"])
        invalid = self.request("designSnapshot")
        self.assertFalse(invalid["ready"])
        self.assertEqual(invalid["diagnostics"][0]["code"], "E_GCSS")
        self.css.write_bytes(self.style.encode())
        self.client.notify("workspace/didChangeWatchedFiles", {"changes": [{"uri": self.css.as_uri(), "type": 2}]})
        self.assertEqual(self.request("designSnapshot")["sha256"], baseline["sha256"])

    def test_renderer_rejects_malformed_input(self):
        result = subprocess.run([OPTIONS.preview], input=b"broken", capture_output=True, timeout=20)
        self.assertEqual((result.returncode, result.stdout), (1, b""))
        self.assertIn(b"load preview IR", result.stderr)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(add_help=False)
    parser.add_argument("--preview", type=Path, required=True)
    OPTIONS, remaining = parser.parse_known_args()
    unittest.main(argv=[sys.argv[0], *remaining])

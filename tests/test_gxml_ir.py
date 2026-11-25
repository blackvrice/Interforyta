"""Exercise the compiler and installed-shape Core loader with the same .guir bytes."""

import argparse
from dataclasses import replace
from hashlib import sha256
import json
from pathlib import Path
from struct import pack, pack_into, unpack_from
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
SAMPLE = ROOT / "prototypes/gxml"
INPUTS = [SAMPLE / name for name in ("core-settings.gxml", "core-settings.gcss", "registered.model.json")]
OPTIONS = None
sys.path.insert(0, str(ROOT / "tools"))

import gcss_core
import gxml_core
import gxml_ir
import gxml_schema as schema


def run(arguments):
    return subprocess.run([str(argument) for argument in arguments], capture_output=True, encoding="utf-8",
                          errors="replace", timeout=20)


class IrContracts(unittest.TestCase):
    def setUp(self):
        if OPTIONS is None:
            self.skipTest("Run gxml_ir_contracts through CTest for the native executable and generated fixture")
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.folder = Path(folder.name)
        self.target = self.folder / "settings.guir"

    def compile(self, markup=INPUTS[0], style=INPUTS[1], model=INPUTS[2]):
        arguments = [sys.executable, ROOT / "tools/gxmlc.py", "--compile-ir", "--markup", markup, "--output", self.target]
        if style:
            arguments.extend(("--style", style))
        if model:
            arguments.extend(("--model", model))
        return run(arguments)

    def check(self, data, expected="accepted"):
        self.target.write_bytes(data)
        result = run([OPTIONS.executable, "--check-ir", self.target])
        self.assertEqual((result.returncode, result.stdout.strip(), result.stderr),
                         (0 if expected == "accepted" else 1, expected, ""))

    def test_existing_three_paths_and_source_revisions(self):
        checked = run([OPTIONS.executable, "--verify-ir", OPTIONS.generated, *INPUTS])
        self.assertEqual((checked.returncode, checked.stderr), (0, ""), checked.stderr)
        receipt = json.loads(checked.stdout)
        self.assertEqual(receipt, {"document_ir": "passed", "matched_frames": 7, "entry_paths": 3,
                                   "source_revisions": 3, "template_source_trails": True})
        print(checked.stdout.strip())

    def test_determinism_noop_and_atomic_rejection(self):
        first = self.compile()
        self.assertEqual((first.returncode, first.stderr), (0, ""))
        base, mtime = self.target.read_bytes(), self.target.stat().st_mtime_ns
        self.assertEqual(base, OPTIONS.generated.read_bytes())
        self.assertEqual((base[:8], unpack_from("<HHI", base, 8), base[16:48]),
                         (gxml_ir.MAGIC, (1, 2, len(base) - 48), sha256(base[48:]).digest()))
        self.assertEqual(self.compile().returncode, 0)
        self.assertEqual(self.target.stat().st_mtime_ns, mtime)
        style = self.folder / INPUTS[1].name
        style.write_text("Button { shader: custom; }", encoding="utf-8")
        result = self.compile(style=style)
        self.assertEqual(result.returncode, 1)
        self.assertIn("E_GCSS", result.stderr)
        self.assertEqual((self.target.read_bytes(), self.target.stat().st_mtime_ns), (base, mtime))
        style.write_bytes(INPUTS[1].read_bytes().replace(b"#284567", b"#284568"))
        self.assertEqual(self.compile(style=style).returncode, 0)
        self.assertNotEqual(self.target.read_bytes(), base)
        self.check(self.target.read_bytes())

    def test_source_spans_count_original_utf8_bom_and_crlf(self):
        sources = []
        for path in INPUTS:
            target = self.folder / path.name
            raw = path.read_bytes().removeprefix(b"\xef\xbb\xbf").replace(b"\r\n", b"\n")
            if path.suffix == ".gxml":
                raw = raw.replace(b'<Window ', '<!-- 한글🙂 > -->\n<Window '.encode(), 1)
            elif path.suffix == ".gcss":
                raw = "/* 한글🙂 */\n".encode() + raw
            target.write_bytes(b"\xef\xbb\xbf" + raw.replace(b"\n", b"\r\n"))
            sources.append(target)
        result = self.compile(*sources)
        self.assertEqual((result.returncode, result.stderr), (0, ""))
        checked = run([OPTIONS.executable, "--verify-ir", self.target, *sources])
        self.assertEqual((checked.returncode, checked.stderr), (0, ""), checked.stderr)

    def test_minimal_markup_and_sha_padding_boundaries(self):
        markup = self.folder / "minimal.gxml"

        def emit(length):
            text = ">" + "a" * length
            markup.write_text(f'<Window xmlns="{schema.NAMESPACE}" id="minimal">'
                              f'<TextBlock id="label" text="{text}"/></Window>', encoding="utf-8")
            compiled = self.compile(markup, None, None)
            self.assertEqual((compiled.returncode, compiled.stderr), (0, ""))
            return self.target.read_bytes()

        base_size = len(emit(0)) - gxml_ir.HEADER_BYTES
        for tail in (0, 1, 55, 56, 63):
            with self.subTest(tail=tail):
                data = emit((tail - base_size) % 64)
                self.assertEqual((len(data) - gxml_ir.HEADER_BYTES) % 64, tail)
                self.check(data)

    def test_invalid_envelopes_and_profile(self):
        base = OPTIONS.generated.read_bytes()
        for label, changed in (
            ("empty", b""), ("short header", base[:47]), ("short payload", base[:-1]), ("extra byte", base + b"\0"),
            ("bad magic", b"x" + base[1:]), ("format", base[:8] + pack("<H", 2) + base[10:]),
            ("schema", base[:10] + pack("<H", 3) + base[12:]), ("hash", base[:16] + bytes(32) + base[48:]),
            ("payload", base[:-1] + bytes([base[-1] ^ 0xff])),
            ("profile", self.wrap(bytes([1]) + base[49:])), ("truncated record", self.wrap(base[48:-1])),
            ("trailing record", self.wrap(base[48:] + b"\0")),
        ):
            with self.subTest(case=label):
                self.check(changed, "invalid_argument")
        self.check(bytes(gxml_ir.MAX_FILE + 1), "limit_exceeded")

    @staticmethod
    def wrap(payload):
        return gxml_ir.MAGIC + pack("<HHI", 1, 2, len(payload)) + sha256(payload).digest() + payload

    def test_semantic_validation_after_content_hash(self):
        sources = [(role, path.name, path.read_bytes()) for role, path in enumerate(INPUTS)]
        xml, css, model_json = (raw.decode("utf-8-sig") for _, _, raw in sources)
        model = schema.parse_model(INPUTS[2].name, model_json)
        registered = schema.validate_document(INPUTS[0].name, xml, model)
        resources = gxml_core.resolved_resources(registered)
        resource_spans = {node.element.attributes["id"]: node.element.span
                          for node in registered if node.element.tag == "Resource"}
        nodes = gxml_core.expand(registered)
        rules = gcss_core.parse_core_style(INPUTS[1].name, css, resources)

        def encode(document=nodes, style=rules, registry=model):
            return gxml_ir.encode(document, style, registry, resources, resource_spans, sources)

        self.assertEqual(encode(), OPTIONS.generated.read_bytes())
        for label, changed in (
            ("duplicate ID", [nodes[0], replace(nodes[1], id=nodes[0].id), *nodes[2:]]),
            ("noncanonical ID", [replace(nodes[0], id="settings/"), *nodes[1:]]),
            ("self parent", [nodes[0], replace(nodes[1], parent=1), *nodes[2:]]),
            ("invalid range", [replace(nodes[0], span=(0, len(sources[0][2]) + 1)), *nodes[1:]]),
            ("font used as color", [*nodes[:-1], replace(nodes[-1], style={"color": schema.Reference("resource", "ui-font")})]),
            ("wrong enabled type", [*nodes[:-1], replace(nodes[-1], enabled=schema.Reference("binding", "username"))]),
            ("wrong command signature", [*nodes[:-1], replace(nodes[-1], command="set_username")]),
        ):
            with self.subTest(case=label):
                self.check(encode(document=changed), "invalid_argument")

        first = rules[0]
        self.check(encode(style=[replace(first, selector=[replace(first.selector[0], relation="child")]), *rules[1:]]),
                   "invalid_argument")
        cycle = replace(model, fields={**model.fields, "status": replace(model.fields["status"], dependencies=("status",))})
        self.check(encode(registry=cycle), "dependency_cycle")

        payload = bytearray(encode()[48:])
        index = payload.index(b"\x08\x00\x00\x00settings\xff\xff\x00") + 4
        for offset, byte in ((index, 0xff), (index + 10, 0xff)):
            changed = payload.copy()
            changed[offset] = byte
            self.check(self.wrap(changed), "invalid_argument")
        index = payload.index(b"\x04\x00\x00\x00save\xff\xff")
        changed = payload.copy()
        pack_into("<I", changed, index, 65537)
        self.check(self.wrap(changed), "limit_exceeded")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(add_help=False)
    parser.add_argument("--executable", type=Path, required=True)
    parser.add_argument("--generated", type=Path, required=True)
    OPTIONS, remaining = parser.parse_known_args()
    unittest.main(argv=[sys.argv[0], *remaining])

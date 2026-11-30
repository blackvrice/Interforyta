"""P14-10: GXML Component/Template/Resource 및 GCSS 테마 토큰 오버라이드/순환 검출 계약 테스트."""

import json
from pathlib import Path
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))

import gcss_core
import gxml_core
import gxml_ir
import gxml_schema


SAMPLE_MODEL = {
    "format": 1,
    "fields": {
        "title": {"type": "text"},
    },
    "commands": {
        "apply": {"argument": None},
    },
}

SAMPLE_GXML_TEMPLATE = """\
<Window xmlns="urn:graphics-ui:gxml" id="root" width="800" height="480">
  <Resource id="res-accent" type="color" value="#1e88e5" />
  <Resource id="res-title" type="text" value="Themed Panel" />
  <Resource id="res-font" type="font" value="1" />
  <Template id="primary-button">
    <Button id="tpl-btn" text="Apply" onClick="apply" />
  </Template>
  <Component id="header-card">
    <StackPanel id="card-stack">
      <TextBlock id="card-title" text="{Binding title}" />
      <Use component="primary-button" id="card-action" />
    </StackPanel>
  </Component>
  <Panel id="host">
    <Use component="header-card" id="main-card" />
  </Panel>
</Window>
"""

LIGHT_THEME_GCSS = """\
:root {
  --surface: #f5f7fa;
  --accent: #1e88e5;
  --ink: #111827;
}
Window#root { background-color: var(--surface); color: var(--ink); }
Panel#host { background-color: resource(res-accent); padding: 12px; }
"""

DARK_THEME_GCSS = """\
:root {
  --surface: #12161f;
  --accent: #64b5f6;
  --ink: #e8edf5;
}
Window#root { background-color: var(--surface); color: var(--ink); }
Panel#host { background-color: var(--accent); padding: 12px; }
"""


class TestP1410TemplatesResources(unittest.TestCase):
    def test_component_template_resource_roundtrip_and_theme_override(self):
        model_json = json.dumps(SAMPLE_MODEL)
        model = gxml_schema.parse_model("theme.model.json", model_json)

        light_compiled = gxml_core.compile_document(
            "templates_light.gxml", SAMPLE_GXML_TEMPLATE, "light.gcss", LIGHT_THEME_GCSS, model
        )
        dark_compiled = gxml_core.compile_document(
            "templates_dark.gxml", SAMPLE_GXML_TEMPLATE, "dark.gcss", DARK_THEME_GCSS, model
        )

        # 리소스와 확장된 컴포넌트/템플릿 노드 확인
        self.assertIn("res-accent", light_compiled.resources)
        self.assertIn("res-title", light_compiled.resources)
        self.assertIn("res-font", light_compiled.resources)
        light_ids = {node.id: node.kind for node in light_compiled.nodes}
        self.assertEqual(light_ids["root"], "window")
        self.assertEqual(light_ids["host"], "panel")
        self.assertEqual(light_ids["main-card"], "stack_panel")
        self.assertEqual(light_ids["main-card/card-title"], "text_block")
        self.assertEqual(light_ids["main-card/card-action"], "button")

        # 테마 토큰 오버라이드가 컴파일된 규칙과 바이너리 .guir에 결정적으로 반영되는지 검증
        self.assertEqual(light_compiled.rules[0].style["background-color"], "#f5f7fa")
        self.assertEqual(dark_compiled.rules[0].style["background-color"], "#12161f")
        self.assertNotEqual(light_compiled.rules[0].style["background-color"],
                            dark_compiled.rules[0].style["background-color"])

        light_sources = [
            (0, "templates_light.gxml", SAMPLE_GXML_TEMPLATE.encode("utf-8")),
            (1, "light.gcss", LIGHT_THEME_GCSS.encode("utf-8")),
            (2, "theme.model.json", model_json.encode("utf-8")),
        ]
        dark_sources = [
            (0, "templates_dark.gxml", SAMPLE_GXML_TEMPLATE.encode("utf-8")),
            (1, "dark.gcss", DARK_THEME_GCSS.encode("utf-8")),
            (2, "theme.model.json", model_json.encode("utf-8")),
        ]
        light_ir = gxml_ir.encode(
            light_compiled.nodes, light_compiled.rules, model,
            light_compiled.resources, light_compiled.resource_spans, light_sources,
        )
        dark_ir = gxml_ir.encode(
            dark_compiled.nodes, dark_compiled.rules, model,
            dark_compiled.resources, dark_compiled.resource_spans, dark_sources,
        )
        self.assertTrue(light_ir.startswith(gxml_ir.MAGIC))
        self.assertTrue(dark_ir.startswith(gxml_ir.MAGIC))
        self.assertNotEqual(light_ir, dark_ir)

    def test_detects_component_and_resource_cycles(self):
        model = gxml_schema.parse_model("theme.model.json", json.dumps(SAMPLE_MODEL))

        component_cycle_gxml = """\
<Window xmlns="urn:graphics-ui:gxml" id="root">
  <Component id="comp-a"><Use component="comp-b" id="u1" /></Component>
  <Component id="comp-b"><Use component="comp-a" id="u2" /></Component>
  <Use component="comp-a" id="entry" />
</Window>
"""
        with self.assertRaises(gxml_schema.Diagnostic) as comp_ctx:
            gxml_core.compile_document("cycle_comp.gxml", component_cycle_gxml, "c.gcss", "", model)
        self.assertEqual(comp_ctx.exception.code, "E_CYCLE")

        resource_cycle_gxml = """\
<Window xmlns="urn:graphics-ui:gxml" id="root">
  <Resource id="r1" type="color" value="{Resource r2}" />
  <Resource id="r2" type="color" value="{Resource r1}" />
</Window>
"""
        with self.assertRaises(gxml_schema.Diagnostic) as res_ctx:
            gxml_core.compile_document("cycle_res.gxml", resource_cycle_gxml, "c.gcss", "", model)
        self.assertEqual(res_ctx.exception.code, "E_CYCLE")

    def test_detects_gcss_token_cycle_and_missing_references(self):
        model = gxml_schema.parse_model("theme.model.json", json.dumps(SAMPLE_MODEL))

        # GCSS 테마 토큰 순환 검출
        cycle_gcss = """\
:root {
  --a: var(--b);
  --b: var(--a);
}
Window#root { color: var(--a); }
"""
        with self.assertRaises(gxml_schema.Diagnostic) as css_ctx:
            gxml_core.compile_document("t.gxml", SAMPLE_GXML_TEMPLATE, "cycle.gcss", cycle_gcss, model)
        self.assertEqual(css_ctx.exception.code, "E_CYCLE")

        # 미정의 리소스 참조 검출 (GCSS 단계에서 E_GCSS로 거부)
        missing_res_gcss = """\
Window#root { background-color: resource(does-not-exist); }
"""
        with self.assertRaises(gxml_schema.Diagnostic) as miss_res_ctx:
            gxml_core.compile_document("t.gxml", SAMPLE_GXML_TEMPLATE, "miss.gcss", missing_res_gcss, model)
        self.assertEqual(miss_res_ctx.exception.code, "E_GCSS")

        # 미정의 컴포넌트/템플릿 참조 검출
        missing_ref_gxml = """\
<Window xmlns="urn:graphics-ui:gxml" id="root">
  <Use component="unknown-template" id="u1" />
</Window>
"""
        with self.assertRaises(gxml_schema.Diagnostic) as miss_ref_ctx:
            gxml_core.compile_document("miss_ref.gxml", missing_ref_gxml, "m.gcss", "", model)
        self.assertEqual(miss_ref_ctx.exception.code, "E_REFERENCE")

        # 잘못된 리소스 타입 거부
        bad_type_gxml = """\
<Window xmlns="urn:graphics-ui:gxml" id="root">
  <Resource id="bad" type="image" value="x.png" />
</Window>
"""
        with self.assertRaises(gxml_schema.Diagnostic) as bad_type_ctx:
            gxml_core.compile_document("bad_type.gxml", bad_type_gxml, "m.gcss", "", model)
        self.assertEqual(bad_type_ctx.exception.code, "E_RESOURCE")


if __name__ == "__main__":
    unittest.main()

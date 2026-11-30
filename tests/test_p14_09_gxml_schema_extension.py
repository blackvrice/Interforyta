"""P14-09: GXML/GCSS 확장 컨트롤 스키마·컴파일러·IR 및 부정 속성 검증 테스트."""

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


SAMPLE_GXML = """\
<Window xmlns="urn:graphics-ui:gxml" id="root" width="1280" height="720">
  <MenuBar id="menubar" orientation="horizontal">
    <MenuItem id="file-save" text="Save" enabled="{Binding can_save}" onClick="save_doc" />
  </MenuBar>
  <Toolbar id="toolbar" orientation="horizontal">
    <Button id="run-btn" text="Run" onClick="run_app" />
  </Toolbar>
  <Ribbon id="ribbon" orientation="horizontal" activeTab="home">
    <Panel id="ribbon-group" />
  </Ribbon>
  <Splitter id="main-split" orientation="horizontal">
    <TabControl id="tabs" activeTab="tab-main">
      <TabItem id="tab-main" title="main.cpp" closable="true" dirty="{Binding is_dirty}" pinned="false">
        <CodeEditor id="editor" text="{Binding source_text, Mode=TwoWay}" onChange="edit_source" />
      </TabItem>
    </TabControl>
    <PropertyGrid id="inspector" readOnly="false">
      <TextBlock id="prop-label" text="Properties" />
    </PropertyGrid>
  </Splitter>
  <NodeGraph id="graph">
    <VirtualCanvas id="canvas" />
  </NodeGraph>
  <Dialog id="confirm-dialog" title="Confirm" modal="true">
    <TextBlock id="confirm-msg" text="Proceed?" />
  </Dialog>
  <StatusBar id="statusbar" orientation="horizontal">
    <TextBlock id="status-text" text="Ready" />
  </StatusBar>
</Window>
"""

SAMPLE_GCSS = """\
Window#root { background-color: #10141c; gap: 4px; padding: 8px; }
MenuBar { background-color: #181e2a; height: 28px; }
MenuItem { color: #e8edf5; }
Toolbar { background-color: #1d2433; height: 36px; gap: 6px; }
Ribbon { background-color: #202838; }
Splitter { gap: 6px; }
TabControl { background-color: #141923; }
TabItem { padding: 4px; }
PropertyGrid { width: 280px; }
NodeGraph { height: 180px; }
VirtualCanvas { height: 120px; }
CodeEditor { color: #d8dee9; }
Dialog { background-color: #232b3b; padding: 12px; }
StatusBar { background-color: #12161f; height: 24px; }
"""

SAMPLE_MODEL = {
    "format": 1,
    "fields": {
        "can_save": {"type": "bool"},
        "is_dirty": {"type": "bool"},
        "source_text": {"type": "text"},
    },
    "commands": {
        "save_doc": {"argument": None},
        "run_app": {"argument": None},
        "edit_source": {"argument": "text", "writes": "source_text"},
    },
}


class TestP1409GxmlSchemaExtension(unittest.TestCase):
    def test_schema_registers_all_p12_controls_and_preserves_legacy(self):
        desc = gxml_schema.describe_schema()
        types = desc["types"]
        for legacy in ("Window", "Panel", "StackPanel", "Grid", "FlexPanel", "TextBlock", "TextBox", "Button"):
            self.assertIn(legacy, types)
        expected_p12 = (
            "MenuBar", "MenuItem", "Toolbar", "StatusBar", "Ribbon", "Dialog",
            "Splitter", "TabControl", "TabItem", "PropertyGrid", "NodeGraph",
            "VirtualCanvas", "CodeEditor",
        )
        for ctrl in expected_p12:
            self.assertIn(ctrl, types)
            self.assertIn(ctrl, gcss_core.TYPES)
            self.assertIn(gcss_core.TYPES[ctrl], gxml_ir.KINDS)

        # 기존 0~7 바이너리 IR 인덱스 하위 호환성 보존
        self.assertEqual(
            gxml_ir.KINDS[:8],
            ("window", "panel", "stack_panel", "grid", "flex_panel", "text_block", "text_box", "button"),
        )

    def test_compile_and_encode_extended_controls_ir(self):
        model_json = json.dumps(SAMPLE_MODEL)
        model = gxml_schema.parse_model("ide.model.json", model_json)
        compiled = gxml_core.compile_document(
            "ide_shell.gxml", SAMPLE_GXML, "ide_shell.gcss", SAMPLE_GCSS, model
        )
        kinds = {node.kind for node in compiled.nodes}
        self.assertTrue({
            "window", "menu_bar", "menu_item", "toolbar", "ribbon", "splitter",
            "tab_control", "tab_item", "code_editor", "property_grid", "node_graph",
            "virtual_canvas", "dialog", "status_bar",
        }.issubset(kinds))

        sources = [
            (0, "ide_shell.gxml", SAMPLE_GXML.encode("utf-8")),
            (1, "ide_shell.gcss", SAMPLE_GCSS.encode("utf-8")),
            (2, "ide.model.json", model_json.encode("utf-8")),
        ]
        raw_ir = gxml_ir.encode(
            compiled.nodes, compiled.rules, model, compiled.resources, compiled.resource_spans, sources
        )
        self.assertTrue(raw_ir.startswith(gxml_ir.MAGIC))
        self.assertGreater(len(raw_ir), gxml_ir.HEADER_BYTES)

    def test_rejects_invalid_properties_and_values(self):
        empty_model = gxml_schema.parse_model("empty.model.json", json.dumps({"format": 1, "fields": {}, "commands": {}}))
        bad_cases = [
            # Toolbar에 지원하지 않는 속성
            '<Window xmlns="urn:graphics-ui:gxml" id="r"><Toolbar id="t" columns="2" /></Window>',
            # MenuItem의 bool 속성에 잘못된 리터럴
            '<Window xmlns="urn:graphics-ui:gxml" id="r"><MenuItem id="m" text="X" checked="maybe" /></Window>',
            # Dialog의 modal에 잘못된 값
            '<Window xmlns="urn:graphics-ui:gxml" id="r"><Dialog id="d" title="T" modal="yes" /></Window>',
            # Splitter의 orientation에 잘못된 값
            '<Window xmlns="urn:graphics-ui:gxml" id="r"><Splitter id="s" orientation="diagonal" /></Window>',
            # 알 수 없는 태그
            '<Window xmlns="urn:graphics-ui:gxml" id="r"><UnknownWidget id="u" /></Window>',
        ]
        for idx, markup in enumerate(bad_cases):
            with self.subTest(case=idx):
                with self.assertRaises(gxml_schema.Diagnostic):
                    gxml_core.compile_document("bad.gxml", markup, "bad.gcss", "", empty_model)


if __name__ == "__main__":
    if len(sys.argv) == 3 and sys.argv[1] == "--emit-ir":
        model_json = json.dumps(SAMPLE_MODEL)
        model = gxml_schema.parse_model("ide.model.json", model_json)
        compiled = gxml_core.compile_document(
            "ide_shell.gxml", SAMPLE_GXML, "ide_shell.gcss", SAMPLE_GCSS, model
        )
        sources = [
            (0, "ide_shell.gxml", SAMPLE_GXML.encode("utf-8")),
            (1, "ide_shell.gcss", SAMPLE_GCSS.encode("utf-8")),
            (2, "ide.model.json", model_json.encode("utf-8")),
        ]
        raw_ir = gxml_ir.encode(
            compiled.nodes, compiled.rules, model, compiled.resources, compiled.resource_spans, sources
        )
        out_path = Path(sys.argv[2])
        out_path.parent.mkdir(parents=True, exist_ok=True)
        out_path.write_bytes(raw_ir)
        sys.exit(0)
    unittest.main()

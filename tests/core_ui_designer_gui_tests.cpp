#include <graphics-ui/core/ui_designer_gui.hpp>

#include <iostream>
#include <string_view>

namespace {

int g_failures = 0;

void expect(bool cond, std::string_view msg) {
    if (!cond) {
        std::cerr << "FAIL: " << msg << "\n";
        ++g_failures;
    }
}

} // namespace

int main() {
    using namespace graphics_ui::core;

    auto tm_res = ThemeManager::create();
    auto tpl_res = ControlTemplateRegistry::create();
    expect(tm_res && tpl_res, "Created ThemeManager and ControlTemplateRegistry");
    if (!tm_res || !tpl_res) return 1;

    std::shared_ptr<ThemeManager> tm = std::move(*tm_res);
    std::shared_ptr<ControlTemplateRegistry> tpl = std::move(*tpl_res);

    auto ws_res = UiDesignerWorkspace::create(tm, tpl);
    expect(static_cast<bool>(ws_res), "Created UiDesignerWorkspace");
    if (!ws_res) return 1;
    auto& ws = **ws_res;

    expect(ws.toolbox().size() >= 15u, "Toolbox contains 15+ standard controls");

    // 1) 초기 GXML/GCSS 문서 로드.
    const std::string init_gxml =
        "<Window id=\"winMain\" x=\"16\" y=\"16\" width=\"480\" height=\"300\">"
        "<Button id=\"btnOk\" label=\"OK\" x=\"32\" y=\"48\" width=\"112\" height=\"36\"/>"
        "</Window>";
    const std::string init_gcss =
        ":root { --brand-accent: #2563eb; }\n"
        "Button { background: #1e293b; color: #f8fafc; }\n";
    auto rev1 = ws.loadDocument(init_gxml, init_gcss);
    expect(static_cast<bool>(rev1) && *rev1 == 1u, "Loaded initial GXML/GCSS document");

    // 2) Toolbox Drag & Drop + Grid Snap(8px: 155 -> 152, 53 -> 56).
    ws.setSnapConfig(DesignerSnapConfig{true, 8.0});
    auto rev2 = ws.dropToolboxItem("winMain", "TextBox", "txtName", 155.0, 53.0);
    expect(static_cast<bool>(rev2) && *rev2 == 2u, "Dropped TextBox from Toolbox with grid snap");
    const auto txt_rect = ws.surfaceNodeBounds("txtName");
    expect(txt_rect && txt_rect->x == 152.0 && txt_rect->y == 56.0, "Dropped TextBox snapped to 8px grid (152, 56)");

    // 3) Multi-Selection + 일괄 이동(단일 Undo 트랜잭션, 스냅 적용).
    expect(static_cast<bool>(ws.selectNode("btnOk", false)), "Selected btnOk");
    expect(static_cast<bool>(ws.selectNode("txtName", true)), "Additive multi-selected txtName");
    expect(ws.inspectorSnapshot().selected_ids.size() == 2u, "Multi-selection tracks 2 nodes");

    auto rev3 = ws.moveSelectedNodes(17.0, 9.0); // btnOk: 32+17=49->48, 48+9=57->56; txtName: 152+17=169->168, 56+9=65->64
    expect(static_cast<bool>(rev3), "Moved multi-selected nodes in one transaction");
    const auto ok_after = ws.surfaceNodeBounds("btnOk");
    const auto txt_after = ws.surfaceNodeBounds("txtName");
    expect(ok_after && ok_after->x == 48.0 && ok_after->y == 56.0 &&
           txt_after && txt_after->x == 168.0 && txt_after->y == 64.0,
           "Multi-selected move applied 8px snap to both nodes");

    // 4) Resize + 6대 Inspector(Hierarchy/Property/Style/Resource/Event/Binding) + ControlTemplate 편집.
    expect(static_cast<bool>(ws.resizeNode("btnOk", 141.0, 42.0)), "Resized btnOk with snap (144x40)");
    expect(ws.surfaceNodeBounds("btnOk")->width == 144.0 && ws.surfaceNodeBounds("btnOk")->height == 40.0,
           "Resized dimensions snapped to 144x40");

    expect(static_cast<bool>(ws.selectNode("btnOk", false)), "Selected btnOk for Inspector edits");
    expect(static_cast<bool>(ws.editProperty("btnOk", "label", "Save Changes")), "Property Inspector edited label");
    expect(static_cast<bool>(ws.editStyle("Button", "background", "#2563eb")), "Style Inspector edited Button background");
    expect(static_cast<bool>(ws.bindEvent("btnOk", "onClick", "handleSave")), "Event Inspector bound onClick");
    expect(static_cast<bool>(ws.bindData("btnOk", "tooltip", "{Binding SaveTooltip}")), "Binding Inspector bound tooltip");
    expect(static_cast<bool>(ws.editControlTemplate("Button", "<Panel id=\"PART_Border\"><ContentPresenter/></Panel>")),
           "Edited ControlTemplate in designer");

    const auto insp = ws.inspectorSnapshot();
    expect(insp.hierarchy.size() >= 3u, "Hierarchy Inspector lists Window/Button/TextBox");
    expect(insp.properties.contains("label") && insp.properties.at("label") == "Save Changes", "Property Inspector reflects updated label");
    expect(!insp.style_properties.empty(), "Style Inspector reflects GCSS rules");
    expect(insp.resource_tokens.contains("--brand-accent"), "Resource Inspector reflects :root token");
    expect(insp.event_bindings.contains("onClick") && insp.event_bindings.at("onClick") == "handleSave", "Event Inspector reflects onClick handler");
    expect(insp.data_bindings.contains("tooltip") && insp.data_bindings.at("tooltip") == "{Binding SaveTooltip}", "Binding Inspector reflects {Binding}");
    expect(insp.diagnostic_error_count == 0u, "Zero GXML/GCSS diagnostics errors");

    // 5) Split View 모드 전환 및 DisplayList 생성 검증.
    ws.setViewMode(DesignerViewMode::split_horizontal);
    auto dl_split = ws.renderDesignerGui(LayoutSize{1024.0, 640.0});
    expect(dl_split && !dl_split->commands().empty(), "Rendered Designer GUI DisplayList in Split View");

    ws.setViewMode(DesignerViewMode::design_only);
    auto dl_design = ws.renderDesignerGui(LayoutSize{1024.0, 640.0});
    expect(dl_design && !dl_design->commands().empty(), "Rendered Designer GUI DisplayList in Design-Only View");

    // 6) Undo / Redo 왕복 검증.
    const std::string gxml_before_undo = ws.gxmlSource();
    expect(ws.canUndo(), "canUndo is true after edits");
    expect(static_cast<bool>(ws.undo()), "Undo 1 (ControlTemplate) succeeded");
    expect(ws.gxmlSource().find("<ControlTemplate") == std::string::npos, "ControlTemplate reverted by Undo");
    expect(ws.canRedo(), "canRedo is true after Undo");
    expect(static_cast<bool>(ws.redo()), "Redo restored ControlTemplate");
    expect(ws.gxmlSource() == gxml_before_undo, "Redo restored exact GXML source");

    // 7) P31-03: 양방향 소스 동기화(유효 -> 오류 -> 수정 왕복) + 사용자 주석(<!-- -->, /* */) + @keyframes 보존 검증.
    {
        const std::string commented_gxml =
            "<!-- Main Window Comment -->\n"
            "<Window id=\"syncWin\" x=\"16\" y=\"16\" width=\"480\" height=\"320\">\n"
            "  <!-- Primary Action Comment -->\n"
            "  <Button id=\"syncBtn\" label=\"Start\" x=\"24\" y=\"40\" width=\"120\" height=\"36\"/>\n"
            "</Window>";
        const std::string commented_gcss =
            "/* Brand Theme Styles */\n"
            "@keyframes fadeIn { from { opacity: 0.0; } to { opacity: 1.0; } }\n"
            "/* Button Accent Comment */\n"
            "Button { background: #1e293b; color: #f8fafc; }\n";

        expect(static_cast<bool>(ws.loadDocument(commented_gxml, commented_gcss)), "Loaded commented GXML/GCSS with @keyframes");
        // 시각적 편집 후 GXML/GCSS 사용자 주석 및 @keyframes 100% 보존 확인.
        expect(static_cast<bool>(ws.editProperty("syncBtn", "label", "Launch")), "Visual property edit with comments succeeded");
        expect(static_cast<bool>(ws.editStyle("Button", "background", "#0ea5e9")), "Visual style edit with comments succeeded");
        expect(ws.gxmlSource().find("<!-- Main Window Comment -->") != std::string::npos &&
               ws.gxmlSource().find("<!-- Primary Action Comment -->") != std::string::npos,
               "GXML user comments preserved after visual edit");
        expect(ws.gcssSource().find("/* Brand Theme Styles */") != std::string::npos &&
               ws.gcssSource().find("/* Button Accent Comment */") != std::string::npos &&
               ws.gcssSource().find("@keyframes fadeIn") != std::string::npos,
               "GCSS user comments & @keyframes preserved after visual edit");

        // 유효 -> 오류 소스 입력 시 마지막 정상 상태·리비전·주석 100% 보존 + 진단 반환.
        const std::uint64_t good_rev = ws.revision();
        const std::string good_gxml = ws.gxmlSource();
        const std::string good_gcss = ws.gcssSource();

        const auto err_sync = ws.syncFromSourceEdit(
            "<!-- Broken -->\n<Window id=\"syncWin\"><Button id=\"syncBtn\"></Window>",
            "/* Broken GCSS */\nButton { background: #222; ");
        expect(!err_sync.synced && err_sync.preserved_last_good &&
               err_sync.active_revision == good_rev && err_sync.diagnostics.hasErrors(),
               "Invalid source edit rejected with diagnostics and last-good preserved");
        expect(ws.revision() == good_rev && ws.gxmlSource() == good_gxml && ws.gcssSource() == good_gcss,
               "Last-good GXML/GCSS/revision untouched after invalid edit");

        // 오류 -> 수정(유효) 소스 입력 시 즉시 동기화 복원 + 사용자 주석 유지.
        const std::string fixed_gxml =
            "<!-- Main Window Comment -->\n"
            "<Window id=\"syncWin\" x=\"16\" y=\"16\" width=\"480\" height=\"320\">\n"
            "  <!-- Fixed Action Comment -->\n"
            "  <Button id=\"syncBtn\" label=\"Recovered\" x=\"24\" y=\"40\" width=\"120\" height=\"36\"/>\n"
            "</Window>";
        const auto ok_sync = ws.syncFromSourceEdit(fixed_gxml, good_gcss);
        expect(ok_sync.synced && !ok_sync.preserved_last_good &&
               ok_sync.active_revision > good_rev && !ok_sync.diagnostics.hasErrors(),
               "Fixed source edit resynchronized cleanly");
        expect(ws.gxmlSource().find("<!-- Fixed Action Comment -->") != std::string::npos,
               "Recovered GXML preserved user comments");
        expect(static_cast<bool>(ws.selectNode("syncBtn", false)) &&
               ws.inspectorSnapshot().properties.at("label") == "Recovered",
               "Inspector reflected recovered label after valid->error->fix roundtrip");
    }

    if (g_failures == 0) {
        std::cout << "core_ui_designer_gui_contracts PASS (toolbox=" << ws.toolbox().size()
                  << ", inspectors=6/6, snap_multi_select=true, split_view=true, undo_redo=true, bidirectional_sync_comments=true)\n";
        return 0;
    }
    std::cerr << "core_ui_designer_gui_contracts FAILED (" << g_failures << " failures)\n";
    return 1;
}

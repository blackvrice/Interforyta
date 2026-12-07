// P27-01: 공통 컨트롤 아키텍처 통합(ComponentTree/Property/Binding/Style/Theme/Template/Layout/Input/Render/A11y)
// 및 C++ UI <-> GXML UI 단일 Runtime 파이프라인 계약 검증 테스트.

#include <graphics-ui/core/official_themes.hpp>
#include <graphics-ui/core/ui_control_runtime.hpp>

#include <iostream>
#include <memory>

using namespace graphics_ui::core;

namespace {

int g_failures = 0;

void expect(bool cond, const char* msg) {
    if (!cond) {
        std::cerr << "FAIL: " << msg << "\n";
        ++g_failures;
    }
}

} // namespace

int main() {
    auto mgr_u = ThemeManager::create();
    auto tpl_u = ControlTemplateRegistry::create();
    if (!mgr_u || !tpl_u) return 1;
    std::shared_ptr<ThemeManager> mgr = std::move(*mgr_u);
    std::shared_ptr<ControlTemplateRegistry> tpl = std::move(*tpl_u);
    expect(static_cast<bool>(registerAllOfficialThemes(*mgr)), "Official themes registered");
    expect(static_cast<bool>(mgr->setTheme("fluent2.dark")), "Set fluent2.dark");

    // -----------------------------------------------------------------------
    // 1) C++ UI 경로: Lifecycle + Property + Layout Invalidation + Input + A11y + Render
    // -----------------------------------------------------------------------
    auto host_res = UiControlHost::create(mgr, tpl);
    expect(static_cast<bool>(host_res), "UiControlHost created");
    if (!host_res) return 1;
    auto& host = **host_res;

    UiElementSpec root{};
    root.id = "root";
    root.kind = TemplateControlKind::card_panel;
    root.focusable = false;
    root.layout_style.kind = LayoutKind::column;
    root.layout_style.preferred_width = 400.0;
    root.layout_style.preferred_height = 300.0;
    root.layout_style.gap = 8.0;
    root.layout_style.padding = LayoutInsets{10.0, 10.0, 10.0, 10.0};
    expect(static_cast<bool>(host.createElement(root)), "Create root panel");

    UiElementSpec btn{};
    btn.id = "btn_save";
    btn.parent_id = "root";
    btn.kind = TemplateControlKind::button;
    btn.text = "Save";
    btn.layout_style.preferred_width = 140.0;
    btn.layout_style.preferred_height = 36.0;
    expect(static_cast<bool>(host.createElement(btn)), "Create Save button");

    UiElementSpec chk{};
    chk.id = "chk_auto";
    chk.parent_id = "root";
    chk.kind = TemplateControlKind::check_box;
    chk.text = "Auto Save";
    chk.layout_style.preferred_width = 160.0;
    chk.layout_style.preferred_height = 32.0;
    expect(static_cast<bool>(host.createElement(chk)), "Create Auto Save checkbox");

    UiElementSpec disabled_btn{};
    disabled_btn.id = "btn_disabled";
    disabled_btn.parent_id = "root";
    disabled_btn.kind = TemplateControlKind::button;
    disabled_btn.text = "Locked";
    disabled_btn.enabled = false;
    disabled_btn.layout_style.preferred_width = 120.0;
    disabled_btn.layout_style.preferred_height = 32.0;
    expect(static_cast<bool>(host.createElement(disabled_btn)), "Create disabled button");

    // Layout Invalidation 검증.
    auto lf1 = host.layout({400.0, 300.0});
    expect(static_cast<bool>(lf1) && host.layoutPassCount() == 1, "Initial layout pass = 1");
    auto lf2 = host.layout({400.0, 300.0});
    expect(static_cast<bool>(lf2) && host.layoutPassCount() == 1, "Unchanged viewport reuses cached layout");
    expect(static_cast<bool>(host.setProperty("btn_save", "text", StateValue{std::string{"Save Now"}})),
           "Render-only property update");
    (void)host.layout({400.0, 300.0});
    expect(host.layoutPassCount() == 1, "Render-only property does not trigger layout pass");
    expect(static_cast<bool>(host.setProperty("btn_save", "width", StateValue{180.0})),
           "Layout-affecting property update");
    auto lf3 = host.layout({400.0, 300.0});
    expect(static_cast<bool>(lf3) && host.layoutPassCount() == 2, "Layout property invalidates and recomputes");

    // Data Binding 검증.
    expect(static_cast<bool>(host.bindProperty("btn_save", "text", "save_label")), "Bind btn_save.text");
    auto updated = host.notifyFieldChanged("save_label", StateValue{std::string{"Commit"}});
    expect(updated && *updated == 1, "notifyFieldChanged updated 1 bound property");
    auto prop_val = host.getProperty("btn_save", "text");
    expect(prop_val && std::get<std::string>(*prop_val) == "Commit", "Bound text property reflects model");

    // HitTest + Pointer Capture + Hover/Pressed/Click + CheckBox Toggle + Disabled Guard.
    int save_clicks = 0;
    int chk_toggles = 0;
    int disabled_clicks = 0;
    host.onEvent("btn_save", UiEventKind::click, [&](const UiEvent&) { ++save_clicks; });
    host.onEvent("chk_auto", UiEventKind::value_changed, [&](const UiEvent&) { ++chk_toggles; });
    host.onEvent("btn_disabled", UiEventKind::click, [&](const UiEvent&) { ++disabled_clicks; });

    // btn_save는 (10, 10) ~ (190, 46)에 배치된다.
    expect(host.hitTest(30.0, 24.0) == std::optional<std::string>{"btn_save"}, "HitTest hits btn_save");
    expect(static_cast<bool>(host.dispatchPointerMove(30.0, 24.0)), "PointerMove to btn_save");
    expect(host.visualStateOf("btn_save") == ThemeControlState::hover, "Hover state active");
    expect(static_cast<bool>(host.dispatchPointerDown(30.0, 24.0)), "PointerDown on btn_save");
    expect(host.visualStateOf("btn_save") == ThemeControlState::pressed &&
           host.capturedElementId() == "btn_save" &&
           host.focusedElementId() == "btn_save",
           "Pressed + PointerCapture + Focus active");
    expect(static_cast<bool>(host.dispatchPointerUp(30.0, 24.0)), "PointerUp on btn_save");
    expect(save_clicks == 1 && host.capturedElementId().empty(), "Click fired and capture released");

    // chk_auto 클릭 (y = 10 + 36 + 8 = 54 .. 86).
    expect(host.hitTest(30.0, 64.0) == std::optional<std::string>{"chk_auto"}, "HitTest hits chk_auto");
    expect(static_cast<bool>(host.dispatchPointerDown(30.0, 64.0)) &&
           static_cast<bool>(host.dispatchPointerUp(30.0, 64.0)), "Click chk_auto");
    auto chk_val = host.getProperty("chk_auto", "checked");
    expect(chk_toggles == 1 && chk_val && std::get<bool>(*chk_val), "CheckBox toggled via pointer click");

    // btn_disabled 클릭 (y = 54 + 32 + 8 = 94 .. 126) -> 차단되어야 함.
    expect(static_cast<bool>(host.dispatchPointerDown(30.0, 104.0)) &&
           static_cast<bool>(host.dispatchPointerUp(30.0, 104.0)), "Click disabled button");
    expect(disabled_clicks == 0 && host.focusedElementId() == "chk_auto",
           "Disabled control blocks click and focus");

    // Keyboard Navigation (Tab -> btn_save -> Enter -> click).
    expect(static_cast<bool>(host.dispatchKeyDown(9, KeyModifiers::none)), "Tab navigates focus");
    expect(host.focusedElementId() == "btn_save", "Tab wrapped focus back to btn_save");
    expect(static_cast<bool>(host.dispatchKeyDown(13, KeyModifiers::none)), "Enter activates focused button");
    expect(save_clicks == 2, "Enter triggered click on btn_save");

    // DisplayList + Accessibility SemanticSnapshot 동기화 검증.
    auto dl = host.buildDisplayListForViewport({400.0, 300.0}, 1);
    expect(static_cast<bool>(dl) && !dl->commands().empty(), "DisplayList built from unified ControlTemplate pipeline");
    const auto sem = host.semanticSnapshot();
    expect(sem.nodes.size() == 4 && sem.focused_id.has_value(), "SemanticTree synchronized with 4 elements and focus");

    // 서브트리 파괴 시 수명/포커스/핸들 원자 정리.
    expect(static_cast<bool>(host.destroyElement("root")), "Destroy root subtree");
    expect(host.elementCount() == 0 && host.focusedElementId().empty(), "Subtree destroy cleared elements and focus");

    // -----------------------------------------------------------------------
    // 2) GXML UI 경로: 동일한 UiControlHost 런타임 파이프라인 공유 검증
    // -----------------------------------------------------------------------
    const char* gxml = R"(
        <Panel id="gxml_root" text="Root" />
        <Button id="gxml_ok" text="Confirm" />
        <CheckBox id="gxml_chk" text="Accept" />
    )";
    auto pkg = parseGxmlGcssRuntime(gxml, "Button { opacity: 1.0; }");
    expect(static_cast<bool>(pkg), "GXML parsed");
    if (pkg) {
        auto mounted = host.mountGxmlPackage(*pkg, {}, {});
        expect(mounted && *mounted == 3, "GXML mounted 3 runtime controls into same UiControlHost");
        int gxml_clicks = 0;
        host.onEvent("gxml_ok", UiEventKind::click, [&](const UiEvent&) { ++gxml_clicks; });
        auto gxml_dl = host.buildDisplayListForViewport({480.0, 320.0}, 1);
        expect(static_cast<bool>(gxml_dl) && !gxml_dl->commands().empty(), "GXML UI rendered via same DisplayList");
        expect(static_cast<bool>(host.setFocus("gxml_ok")) &&
               static_cast<bool>(host.dispatchKeyDown(32, KeyModifiers::none)) &&
               gxml_clicks == 1,
               "GXML control receives focus & Space activation via identical runtime");
    }

    if (g_failures == 0) {
        std::cout << "core_ui_control_runtime_contracts PASS "
                  << "(lifecycle, property_invalidation, binding, hittest, capture, keyboard, a11y, cpp_and_gxml_unified)\n";
        return 0;
    }
    std::cerr << "core_ui_control_runtime_contracts FAILED (" << g_failures << " failures)\n";
    return 1;
}

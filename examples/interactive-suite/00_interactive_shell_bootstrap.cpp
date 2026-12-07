// P32-00: Interactive GUI 스위트 부트스트랩 검증 앱이다.
// 오직 공개 API(GraphicsUI::Core)만으로 UiControlHost 상호작용·테마 전환·렌더링을 검증한다.

#include "interactive_app_shell.hpp"

#include <iostream>
#include <string>

using namespace graphics_ui::core;
using namespace graphics_ui::examples::interactive;

int main() {
    InteractiveAppConfig cfg;
    cfg.title = "GraphicsUI Interactive Shell Bootstrap";
    cfg.viewport = {960.0, 600.0};
    cfg.dpi_scale = 1.25;
    cfg.initial_theme_id = "fluent2.dark";

    auto shell_res = InteractiveAppShell::create(cfg);
    if (!shell_res) {
        std::cerr << "InteractiveAppShell::create failed\n";
        return 1;
    }
    auto& shell = **shell_res;
    auto& host = shell.host();

    // 1) 루트 패널 + 버튼 + 체크박스 + 텍스트박스 구성.
    UiElementSpec root;
    root.id = "root";
    root.kind = TemplateControlKind::card_panel;
    root.control_kind = UiControlKind::panel;
    root.layout_mode = UiLayoutMode::flow_column;
    root.layout_style.preferred_width = 960.0;
    root.layout_style.preferred_height = 600.0;
    root.layout_style.padding = {16.0, 16.0, 16.0, 16.0};
    root.layout_style.gap = 10.0;
    if (!host.createElement(root)) return 2;

    UiElementSpec btn;
    btn.id = "btnAction";
    btn.parent_id = "root";
    btn.kind = TemplateControlKind::button;
    btn.control_kind = UiControlKind::button;
    btn.text = "Apply";
    btn.layout_style.preferred_width = 160.0;
    btn.layout_style.preferred_height = 36.0;
    if (!host.createElement(btn)) return 3;

    UiElementSpec chk;
    chk.id = "chkFeature";
    chk.parent_id = "root";
    chk.kind = TemplateControlKind::check_box;
    chk.control_kind = UiControlKind::check_box;
    chk.text = "Enable Preview";
    chk.layout_style.preferred_width = 200.0;
    chk.layout_style.preferred_height = 28.0;
    if (!host.createElement(chk)) return 4;

    UiElementSpec txt;
    txt.id = "txtInput";
    txt.parent_id = "root";
    txt.kind = TemplateControlKind::text_box;
    txt.control_kind = UiControlKind::text_box;
    txt.layout_style.preferred_width = 280.0;
    txt.layout_style.preferred_height = 32.0;
    if (!host.createElement(txt)) return 5;

    int clicks = 0;
    host.onEvent("btnAction", UiEventKind::click, [&](const UiEvent&) { ++clicks; });

    // 2) 실제 포인터 클릭 및 텍스트 입력 디스패치.
    if (!shell.clickElementCenter("btnAction")) return 6;
    if (!shell.clickElementCenter("chkFeature")) return 7;
    if (!shell.typeTextInto("txtInput", "Interactive GUI")) return 8;
    if (clicks != 1) return 9;

    // 3) 실시간 테마 전환 + 렌더링 검증.
    if (!shell.switchTheme("material3.light")) return 10;
    auto report = shell.renderFrame();
    if (!report) return 11;
    if (report->draw_command_count == 0 || report->semantic_node_count < 4 ||
        report->active_theme_id != "material3.light" || report->input_events_dispatched < 8) {
        return 12;
    }

    std::cout << "interactive_shell_bootstrap OK "
              << "commands=" << report->draw_command_count
              << " semantic=" << report->semantic_node_count
              << " inputs=" << report->input_events_dispatched
              << " theme=" << report->active_theme_id << "\n";
    return 0;
}

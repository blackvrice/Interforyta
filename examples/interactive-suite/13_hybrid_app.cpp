// P32-01 Interactive 13: Hybrid App (GXML 마운트 + C++ 동적 컨트롤 + 양방향 바인딩).
#include "interactive_app_shell.hpp"
#include <graphics-ui/core/gxml_advanced.hpp>
#include <iostream>

using namespace graphics_ui::core;
using namespace graphics_ui::examples::interactive;

int main() {
    auto shell_res = InteractiveAppShell::create({"13 Hybrid App", {960.0, 600.0}, 1.0, "fluent2.dark"});
    if (!shell_res) return 1;
    auto& shell = **shell_res;
    auto& host = shell.host();

    auto pkg = parseGxmlGcssRuntime(
        "<Panel id=\"hyRoot\" width=\"960\" height=\"600\">"
        "<Button id=\"hyBtn\" label=\"Commit\" width=\"160\" height=\"36\"/></Panel>",
        "Button { background: theme(accent); }");
    if (!pkg || !host.mountGxmlPackage(*pkg, {}, {})) return 2;

    // C++ 코드로 동일 트리에 동적 입력 컨트롤 추가.
    if (!shell.addTextBox("hyCppInput", "hyRoot", "", 280.0, 32.0)) return 3;
    if (!host.bindProperty("hyBtn", "text", "action_text", BindingMode::one_way)) return 4;

    host.onEvent("hyBtn", UiEventKind::click, [&](const UiEvent&) {
        (void)host.notifyFieldChanged("action_text", std::string("Committed"));
    });

    if (!shell.typeTextInto("hyCppInput", "Hybrid Payload")) return 5;
    if (!shell.clickElementCenter("hyBtn")) return 6;

    auto report = shell.renderFrame();
    if (!report || report->draw_command_count == 0) return 7;
    std::cout << "IEX13_HYBRID_APP_PASS commands=" << report->draw_command_count << "\n";
    return 0;
}

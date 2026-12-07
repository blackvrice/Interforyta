// P32-01 Interactive 01: Hello World (실제 입력·상태 전환·DisplayList 렌더링).
#include "interactive_app_shell.hpp"
#include <iostream>

using namespace graphics_ui::core;
using namespace graphics_ui::examples::interactive;

int main() {
    auto shell_res = InteractiveAppShell::create({"01 Hello World", {800.0, 480.0}, 1.0, "fluent2.dark"});
    if (!shell_res) return 1;
    auto& shell = **shell_res;
    auto& host = shell.host();

    if (!shell.addPanel("root", "", UiLayoutMode::flow_column, 800.0, 480.0)) return 2;
    if (!shell.addButton("btnGreet", "root", "Say Hello", 180.0, 40.0)) return 3;
    if (!shell.addTextBox("txtName", "root", "", 260.0, 34.0)) return 4;

    int clicks = 0;
    host.onEvent("btnGreet", UiEventKind::click, [&](const UiEvent&) { ++clicks; });

    if (!shell.hoverElementCenter("btnGreet")) return 5;
    if (host.visualStateOf("btnGreet") != ThemeControlState::hover) return 6;
    if (!shell.clickElementCenter("btnGreet")) return 7;
    if (!shell.typeTextInto("txtName", "GraphicsUI")) return 8;
    if (clicks != 1) return 9;

    auto report = shell.renderFrame();
    if (!report || report->draw_command_count == 0 || report->semantic_node_count < 3) return 10;
    std::cout << "IEX01_HELLO_WORLD_PASS commands=" << report->draw_command_count
              << " inputs=" << report->input_events_dispatched << "\n";
    return 0;
}

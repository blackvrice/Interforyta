// P32-01 Interactive 08: Docking (DockPanel 레이아웃 + 대화형 패널 토글).
#include "interactive_app_shell.hpp"
#include <iostream>

using namespace graphics_ui::core;
using namespace graphics_ui::examples::interactive;

int main() {
    auto shell_res = InteractiveAppShell::create({"08 Docking", {1280.0, 720.0}, 1.0, "visual_studio.dark"});
    if (!shell_res) return 1;
    auto& shell = **shell_res;

    if (!shell.addPanel("root", "", UiLayoutMode::dock_panel, 1280.0, 720.0)) return 2;
    if (!shell.addControl("dockExplorer", "root", UiControlKind::docking_panel, "Explorer", 240.0, 680.0)) return 3;
    if (!shell.addControl("dockCenter", "root", UiControlKind::tab_control, "Editor Tabs", 760.0, 680.0)) return 4;
    if (!shell.addButton("btnAutoHide", "root", "Toggle Auto-Hide", 180.0, 34.0)) return 5;

    int toggled = 0;
    shell.host().onEvent("btnAutoHide", UiEventKind::click, [&](const UiEvent&) { ++toggled; });
    if (!shell.clickElementCenter("btnAutoHide")) return 6;

    auto report = shell.renderFrame();
    if (!report || toggled != 1 || report->draw_command_count == 0) return 7;
    std::cout << "IEX08_DOCKING_PASS commands=" << report->draw_command_count << "\n";
    return 0;
}

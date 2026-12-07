// P32-01 Interactive 15: Game Runtime UI (HUD 오버레이 + 액션 버튼 + 체력 게이지).
#include "interactive_app_shell.hpp"
#include <iostream>

using namespace graphics_ui::core;
using namespace graphics_ui::examples::interactive;

int main() {
    auto shell_res = InteractiveAppShell::create({"15 Game Runtime UI", {1280.0, 720.0}, 1.0, "game_editor.dark"});
    if (!shell_res) return 1;
    auto& shell = **shell_res;
    auto& host = shell.host();

    if (!shell.addPanel("hudRoot", "", UiLayoutMode::overlay_panel, 1280.0, 720.0)) return 2;
    if (!shell.addControl("hpBar", "hudRoot", UiControlKind::progress_bar, "HP", 320.0, 24.0)) return 3;
    if (!shell.addButton("btnSkill1", "hudRoot", "Cast Skill [Q]", 160.0, 42.0)) return 4;

    if (!host.setProperty("hpBar", "progress", 0.85)) return 5;
    int casts = 0;
    host.onEvent("btnSkill1", UiEventKind::click, [&](const UiEvent&) {
        ++casts;
        (void)host.setProperty("hpBar", "progress", 0.65);
    });
    if (!shell.clickElementCenter("btnSkill1")) return 6;

    auto report = shell.renderFrame();
    if (!report || casts != 1 || report->draw_command_count == 0) return 7;
    std::cout << "IEX15_GAME_RUNTIME_UI_PASS commands=" << report->draw_command_count << "\n";
    return 0;
}

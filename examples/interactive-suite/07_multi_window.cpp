// P32-01 Interactive 07: Multi-Window (독립 2창 DPI·창별 테마·입력 상호작용).
#include "interactive_app_shell.hpp"
#include <iostream>

using namespace graphics_ui::core;
using namespace graphics_ui::examples::interactive;

int main() {
    auto win1_res = InteractiveAppShell::create({"Main Window", {960.0, 600.0}, 1.0, "fluent2.dark"});
    auto win2_res = InteractiveAppShell::create({"Inspector Window", {480.0, 600.0}, 1.5, "material3.light"});
    if (!win1_res || !win2_res) return 1;
    auto& w1 = **win1_res;
    auto& w2 = **win2_res;

    if (!w1.addPanel("root1", "", UiLayoutMode::flow_column, 960.0, 600.0)) return 2;
    if (!w1.addButton("btnSync", "root1", "Sync to Inspector")) return 3;
    if (!w2.addPanel("root2", "", UiLayoutMode::flow_column, 480.0, 600.0)) return 4;
    if (!w2.addTextBox("txtStatus", "root2", "Idle")) return 5;

    w1.host().onEvent("btnSync", UiEventKind::click, [&](const UiEvent&) {
        (void)w2.typeTextInto("txtStatus", "Synced");
    });

    if (!w1.clickElementCenter("btnSync")) return 6;
    auto r1 = w1.renderFrame();
    auto r2 = w2.renderFrame();
    if (!r1 || !r2 || r1->active_theme_id == r2->active_theme_id) return 7;
    if (r1->draw_command_count == 0 || r2->draw_command_count == 0) return 8;

    std::cout << "IEX07_MULTI_WINDOW_PASS w1_cmds=" << r1->draw_command_count
              << " w2_cmds=" << r2->draw_command_count << "\n";
    return 0;
}

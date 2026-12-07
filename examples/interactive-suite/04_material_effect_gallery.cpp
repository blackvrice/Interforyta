// P32-01 Interactive 04: Material & Effect Gallery (소재 테마 전환·품질 토글).
#include "interactive_app_shell.hpp"
#include <iostream>

using namespace graphics_ui::core;
using namespace graphics_ui::examples::interactive;

int main() {
    auto shell_res = InteractiveAppShell::create({"04 Material Gallery", {960.0, 600.0}, 1.0, "fluent2.dark"});
    if (!shell_res) return 1;
    auto& shell = **shell_res;

    if (!shell.addPanel("root", "", UiLayoutMode::flow_column, 960.0, 600.0)) return 2;
    if (!shell.addButton("btnAcrylic", "root", "Acrylic / Mica")) return 3;
    if (!shell.addButton("btnGlass", "root", "Aero / macOS Glass")) return 4;
    if (!shell.addCheckBox("chkLowPower", "root", "Low-Power Fallback")) return 5;

    if (!shell.clickElementCenter("btnAcrylic")) return 6;
    if (!shell.switchTheme("aero.glass")) return 7;
    if (!shell.clickElementCenter("btnGlass")) return 8;
    if (!shell.switchTheme("macos.glass.dark")) return 9;
    if (!shell.clickElementCenter("chkLowPower")) return 10;

    auto report = shell.renderFrame();
    if (!report || report->draw_command_count == 0 || report->active_theme_id != "macos.glass.dark") return 11;
    std::cout << "IEX04_MATERIAL_GALLERY_PASS commands=" << report->draw_command_count
              << " theme=" << report->active_theme_id << "\n";
    return 0;
}

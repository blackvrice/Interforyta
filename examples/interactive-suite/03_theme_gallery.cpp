// P32-01 Interactive 03: Theme Gallery (실시간 공식 테마 전환·WCAG 대비·프레임 렌더링).
#include "interactive_app_shell.hpp"
#include <iostream>

using namespace graphics_ui::core;
using namespace graphics_ui::examples::interactive;

int main() {
    auto shell_res = InteractiveAppShell::create({"03 Theme Gallery", {1024.0, 640.0}, 1.0, "fluent2.dark"});
    if (!shell_res) return 1;
    auto& shell = **shell_res;

    if (!shell.addPanel("root", "", UiLayoutMode::flow_column, 1024.0, 640.0)) return 2;
    if (!shell.addButton("btnSwitch", "root", "Switch Theme")) return 3;
    if (!shell.addCheckBox("chkContrast", "root", "Verify WCAG AA", true)) return 4;
    if (!shell.addTextBox("txtSample", "root", "Theme Preview")) return 5;

    std::size_t switched = 0;
    for (const char* tid : {"fluent2.dark", "material3.light", "macos.modern.dark", "adwaita.light", "nord.dark"}) {
        if (!shell.switchTheme(tid)) return 6;
        if (!shell.clickElementCenter("btnSwitch")) return 7;
        const auto active = shell.themeManager().activeTheme();
        if (computeContrastRatio(active.colors.text_primary, active.colors.surface) < 4.5) return 8;
        auto rep = shell.renderFrame();
        if (!rep || rep->draw_command_count == 0 || rep->active_theme_id != tid) return 9;
        ++switched;
    }

    std::cout << "IEX03_THEME_GALLERY_PASS switched=" << switched
              << " total_registered=" << shell.themeManager().registeredThemeIds().size() << "\n";
    return 0;
}

// P32-01 Interactive 05: Theme Designer Demo (세션 편집 + 대화형 UI 반영).
#include "interactive_app_shell.hpp"
#include <graphics-ui/core/theme_designer.hpp>
#include <iostream>

using namespace graphics_ui::core;
using namespace graphics_ui::examples::interactive;

int main() {
    auto shell_res = InteractiveAppShell::create({"05 Theme Designer", {1024.0, 640.0}, 1.0, "fluent2.dark"});
    if (!shell_res) return 1;
    auto& shell = **shell_res;

    if (!shell.addPanel("root", "", UiLayoutMode::flow_column, 1024.0, 640.0)) return 2;
    if (!shell.addButton("btnApplyAccent", "root", "Apply Brand Accent")) return 3;
    if (!shell.addButton("btnUndo", "root", "Undo")) return 4;

    auto session_res = ThemeDesignerSession::createFromClone(
        shell.themeManager(), "fluent2.dark", "custom.interactive.dark", "Interactive Dark");
    if (!session_res) return 5;
    auto& session = **session_res;

    bool accent_applied = false;
    bool undone = false;
    shell.host().onEvent("btnApplyAccent", UiEventKind::click, [&](const UiEvent&) {
        if (session.setColorSlot(ThemeColorSlot::accent, RenderColor{37, 99, 235, 255})) {
            accent_applied = true;
        }
    });
    shell.host().onEvent("btnUndo", UiEventKind::click, [&](const UiEvent&) {
        if (session.undo()) undone = true;
    });

    if (!shell.clickElementCenter("btnApplyAccent") || !accent_applied) return 6;
    if (!shell.clickElementCenter("btnUndo") || !undone) return 7;
    if (!session.redo()) return 8;

    auto aot = session.buildBinaryAot();
    auto report = shell.renderFrame();
    if (!aot || aot->empty() || !report || report->draw_command_count == 0) return 9;
    std::cout << "IEX05_THEME_DESIGNER_PASS aot_bytes=" << aot->size()
              << " commands=" << report->draw_command_count << "\n";
    return 0;
}

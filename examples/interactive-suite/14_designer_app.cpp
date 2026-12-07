// P32-01 Interactive 14: Designer App (UiDesignerWorkspace 드래그&드롭 + Undo/Redo + 렌더링).
#include "interactive_app_shell.hpp"
#include <graphics-ui/core/ui_designer_gui.hpp>
#include <iostream>

using namespace graphics_ui::core;
using namespace graphics_ui::examples::interactive;

int main() {
    auto tm_res = ThemeManager::create();
    auto tpl_res = ControlTemplateRegistry::create();
    if (!tm_res || !tpl_res) return 1;
    std::shared_ptr<ThemeManager> tm = std::move(*tm_res);
    std::shared_ptr<ControlTemplateRegistry> tpl = std::move(*tpl_res);
    if (!registerAllOfficialThemes(*tm) || !tm->setTheme("fluent2.dark")) return 2;

    auto ws_res = UiDesignerWorkspace::create(tm, tpl);
    if (!ws_res) return 3;
    auto& ws = **ws_res;
    if (!ws.loadDocument(
            "<Window id=\"w\" x=\"0\" y=\"0\" width=\"400\" height=\"240\">"
            "<Button id=\"b1\" label=\"OK\" x=\"16\" y=\"24\" width=\"120\" height=\"36\"/></Window>",
            "Button { background: theme(accent); }")) {
        return 4;
    }
    if (!ws.dropToolboxItem("w", "TextBox", "t1", 160.0, 24.0)) return 5;
    if (!ws.undo() || !ws.redo()) return 6;

    auto dl = ws.renderDesignerGui({1024.0, 640.0});
    if (!dl || dl->commands().empty()) return 7;
    std::cout << "IEX14_DESIGNER_APP_PASS commands=" << dl->commands().size() << "\n";
    return 0;
}

// P32-01 Interactive 10: Code Editor (CodeEditorModel + 대화형 키보드/텍스트 입력).
#include "interactive_app_shell.hpp"
#include <graphics-ui/core/code_editor.hpp>
#include <iostream>

using namespace graphics_ui::core;
using namespace graphics_ui::examples::interactive;

int main() {
    auto shell_res = InteractiveAppShell::create({"10 Code Editor", {1200.0, 760.0}, 1.0, "jetbrains.dark"});
    if (!shell_res) return 1;
    auto& shell = **shell_res;

    if (!shell.addPanel("root", "", UiLayoutMode::flow_column, 1200.0, 760.0)) return 2;
    if (!shell.addButton("btnFormat", "root", "Format Code", 160.0, 34.0)) return 3;
    if (!shell.addControl("codeMain", "root", UiControlKind::code_editor, "main.cpp", 1160.0, 640.0)) return 4;

    if (!shell.clickElementCenter("btnFormat")) return 5;
    if (!shell.typeTextInto("codeMain", "int main() { return 0; }")) return 6;

    auto report = shell.renderFrame();
    if (!report || report->draw_command_count == 0) return 7;
    std::cout << "IEX10_CODE_EDITOR_PASS commands=" << report->draw_command_count << "\n";
    return 0;
}

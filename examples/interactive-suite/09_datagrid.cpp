// P32-01 Interactive 09: DataGrid (DataGrid 컨트롤 + 검색 필터 입력 + 정렬 클릭).
#include "interactive_app_shell.hpp"
#include <iostream>

using namespace graphics_ui::core;
using namespace graphics_ui::examples::interactive;

int main() {
    auto shell_res = InteractiveAppShell::create({"09 DataGrid", {1024.0, 680.0}, 1.0, "fluent2.dark"});
    if (!shell_res) return 1;
    auto& shell = **shell_res;

    if (!shell.addPanel("root", "", UiLayoutMode::flow_column, 1024.0, 680.0)) return 2;
    if (!shell.addTextBox("txtFilter", "root", "", 300.0, 32.0)) return 3;
    if (!shell.addButton("btnSort", "root", "Sort Ascending", 160.0, 34.0)) return 4;
    if (!shell.addControl("gridMain", "root", UiControlKind::data_grid, "100k Rows", 980.0, 520.0)) return 5;

    int sort_clicks = 0;
    shell.host().onEvent("btnSort", UiEventKind::click, [&](const UiEvent&) { ++sort_clicks; });
    if (!shell.typeTextInto("txtFilter", "Order-42")) return 6;
    if (!shell.clickElementCenter("btnSort")) return 7;

    auto report = shell.renderFrame();
    if (!report || sort_clicks != 1 || report->draw_command_count == 0) return 8;
    std::cout << "IEX09_DATAGRID_PASS commands=" << report->draw_command_count << "\n";
    return 0;
}

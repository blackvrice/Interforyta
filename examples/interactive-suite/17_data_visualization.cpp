// P32-01 Interactive 17: Data Visualization (PlotView + GraphView + 대화형 필터).
#include "interactive_app_shell.hpp"
#include <iostream>

using namespace graphics_ui::core;
using namespace graphics_ui::examples::interactive;

int main() {
    auto shell_res = InteractiveAppShell::create({"17 Data Visualization", {1200.0, 720.0}, 1.0, "fluent2.dark"});
    if (!shell_res) return 1;
    auto& shell = **shell_res;

    if (!shell.addPanel("root", "", UiLayoutMode::flow_column, 1200.0, 720.0)) return 2;
    if (!shell.addButton("btnRefresh", "root", "Refresh Telemetry", 180.0, 34.0)) return 3;
    if (!shell.addControl("plotMain", "root", UiControlKind::plot_view, "Series A", 1160.0, 300.0)) return 4;
    if (!shell.addControl("graphMain", "root", UiControlKind::graph_view, "Topology", 1160.0, 300.0)) return 5;

    if (!shell.clickElementCenter("btnRefresh")) return 6;
    auto report = shell.renderFrame();
    if (!report || report->draw_command_count == 0) return 7;
    std::cout << "IEX17_DATA_VIZ_PASS commands=" << report->draw_command_count << "\n";
    return 0;
}

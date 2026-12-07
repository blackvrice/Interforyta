// P32-01 Interactive 18: Industrial Control Dashboard (산업용 테마 + 알람 승인 + 텔레메트리).
#include "interactive_app_shell.hpp"
#include <iostream>

using namespace graphics_ui::core;
using namespace graphics_ui::examples::interactive;

int main() {
    auto shell_res = InteractiveAppShell::create({"18 Industrial Dashboard", {1280.0, 760.0}, 1.0, "industrial.control"});
    if (!shell_res) return 1;
    auto& shell = **shell_res;
    auto& host = shell.host();

    if (!shell.addPanel("root", "", UiLayoutMode::flow_column, 1280.0, 760.0)) return 2;
    if (!shell.addButton("btnAckAlarm", "root", "ACK ALARM [P1]", 200.0, 42.0)) return 3;
    if (!shell.addControl("prgTemp", "root", UiControlKind::progress_bar, "Reactor Temp", 360.0, 28.0)) return 4;
    if (!shell.addControl("tblAlarms", "root", UiControlKind::table_editor, "Alarm Log", 1220.0, 280.0)) return 5;
    if (!shell.addControl("pltPressure", "root", UiControlKind::plot_view, "Pressure", 1220.0, 280.0)) return 6;

    if (!host.setProperty("prgTemp", "progress", 0.72)) return 7;
    bool acked = false;
    host.onEvent("btnAckAlarm", UiEventKind::click, [&](const UiEvent&) { acked = true; });
    if (!shell.clickElementCenter("btnAckAlarm")) return 8;

    auto report = shell.renderFrame();
    if (!report || !acked || report->draw_command_count == 0) return 9;
    std::cout << "IEX18_INDUSTRIAL_DASHBOARD_PASS commands=" << report->draw_command_count << "\n";
    return 0;
}

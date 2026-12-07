// P32-01 Interactive 12: Pure C++ App (순수 C++ UI + 바인딩 + 연속 클릭 카운터).
#include "interactive_app_shell.hpp"
#include <iostream>

using namespace graphics_ui::core;
using namespace graphics_ui::examples::interactive;

int main() {
    auto shell_res = InteractiveAppShell::create({"12 Pure C++ App", {800.0, 480.0}, 1.0, "material3.dark"});
    if (!shell_res) return 1;
    auto& shell = **shell_res;
    auto& host = shell.host();

    if (!shell.addPanel("root", "", UiLayoutMode::flow_column, 800.0, 480.0)) return 2;
    if (!shell.addButton("btnInc", "root", "Count: 0", 180.0, 40.0)) return 3;
    if (!host.bindProperty("btnInc", "text", "counter_label", BindingMode::one_way)) return 4;

    int count = 0;
    host.onEvent("btnInc", UiEventKind::click, [&](const UiEvent&) {
        ++count;
        (void)host.notifyFieldChanged("counter_label", std::string("Count: ") + std::to_string(count));
    });

    for (int i = 0; i < 3; ++i) {
        if (!shell.clickElementCenter("btnInc")) return 5;
    }
    auto prop = host.getProperty("btnInc", "text");
    if (!prop || std::get<std::string>(*prop) != "Count: 3") return 6;

    auto report = shell.renderFrame();
    if (!report || report->draw_command_count == 0) return 7;
    std::cout << "IEX12_CPP_APP_PASS count=" << count << " commands=" << report->draw_command_count << "\n";
    return 0;
}

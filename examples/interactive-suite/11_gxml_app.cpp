// P32-01 Interactive 11: GXML App (GXML/GCSS 런타임 마운트 + 실제 클릭/렌더링).
#include "interactive_app_shell.hpp"
#include <graphics-ui/core/gxml_advanced.hpp>
#include <iostream>

using namespace graphics_ui::core;
using namespace graphics_ui::examples::interactive;

int main() {
    auto shell_res = InteractiveAppShell::create({"11 GXML App", {960.0, 600.0}, 1.0, "fluent2.dark"});
    if (!shell_res) return 1;
    auto& shell = **shell_res;
    auto& host = shell.host();

    const std::string gxml =
        "<Panel id=\"gxmlRoot\" width=\"960\" height=\"600\">"
        "<Button id=\"gxmlBtn\" label=\"Run GXML\" width=\"180\" height=\"40\"/>"
        "<CheckBox id=\"gxmlChk\" label=\"Active\" width=\"180\" height=\"28\"/>"
        "</Panel>";
    const std::string gcss =
        "Button { background: theme(accent); color: theme(text_primary); }\n"
        "Button:hover { background: theme(accent_hover); }\n";

    auto pkg = parseGxmlGcssRuntime(gxml, gcss);
    if (!pkg) return 2;
    if (!host.mountGxmlPackage(*pkg, {}, {})) return 3;

    int clicks = 0;
    host.onEvent("gxmlBtn", UiEventKind::click, [&](const UiEvent&) { ++clicks; });
    if (!shell.clickElementCenter("gxmlBtn")) return 4;
    if (!shell.clickElementCenter("gxmlChk")) return 5;

    auto report = shell.renderFrame();
    if (!report || clicks != 1 || report->draw_command_count == 0) return 6;
    std::cout << "IEX11_GXML_APP_PASS commands=" << report->draw_command_count
              << " elements=" << host.elementCount() << "\n";
    return 0;
}

// P32-01 Interactive 16: Image Viewer (ImageViewer 컨트롤 + 줌/회전 버튼 상호작용).
#include "interactive_app_shell.hpp"
#include <iostream>

using namespace graphics_ui::core;
using namespace graphics_ui::examples::interactive;

int main() {
    auto shell_res = InteractiveAppShell::create({"16 Image Viewer", {1024.0, 700.0}, 1.0, "professional.dark"});
    if (!shell_res) return 1;
    auto& shell = **shell_res;

    if (!shell.addPanel("root", "", UiLayoutMode::flow_column, 1024.0, 700.0)) return 2;
    if (!shell.addButton("btnZoomIn", "root", "Zoom In (+)", 140.0, 34.0)) return 3;
    if (!shell.addButton("btnRotate", "root", "Rotate 90", 140.0, 34.0)) return 4;
    if (!shell.addControl("imgCanvas", "root", UiControlKind::image_viewer, "Canvas", 980.0, 560.0)) return 5;

    int ops = 0;
    shell.host().onEvent("btnZoomIn", UiEventKind::click, [&](const UiEvent&) { ++ops; });
    shell.host().onEvent("btnRotate", UiEventKind::click, [&](const UiEvent&) { ++ops; });
    if (!shell.clickElementCenter("btnZoomIn")) return 6;
    if (!shell.clickElementCenter("btnRotate")) return 7;

    auto report = shell.renderFrame();
    if (!report || ops != 2 || report->draw_command_count == 0) return 8;
    std::cout << "IEX16_IMAGE_VIEWER_PASS ops=" << ops << " commands=" << report->draw_command_count << "\n";
    return 0;
}

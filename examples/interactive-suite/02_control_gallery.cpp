// P32-01 Interactive 02: Control Gallery (다중 컨트롤 클릭·토글·입력·오버레이).
#include "interactive_app_shell.hpp"
#include <iostream>

using namespace graphics_ui::core;
using namespace graphics_ui::examples::interactive;

int main() {
    auto shell_res = InteractiveAppShell::create({"02 Control Gallery", {1024.0, 720.0}, 1.0, "fluent2.light"});
    if (!shell_res) return 1;
    auto& shell = **shell_res;
    auto& host = shell.host();

    if (!shell.addPanel("root", "", UiLayoutMode::flow_column, 1024.0, 720.0)) return 2;
    if (!shell.addButton("btnPrimary", "root", "Primary")) return 3;
    if (!shell.addCheckBox("chkOpt", "root", "Enable Auto-Save")) return 4;
    if (!shell.addTextBox("txtSearch", "root", "")) return 5;
    if (!shell.addControl("sldVolume", "root", UiControlKind::slider, "Volume")) return 6;
    if (!shell.addControl("prgBuild", "root", UiControlKind::progress_bar, "Build")) return 7;
    if (!shell.addControl("cmbMode", "root", UiControlKind::combo_box, "Mode")) return 8;

    int clicks = 0;
    host.onEvent("btnPrimary", UiEventKind::click, [&](const UiEvent&) { ++clicks; });
    if (!shell.clickElementCenter("btnPrimary")) return 9;
    if (!shell.clickElementCenter("chkOpt")) return 10;
    if (!shell.typeTextInto("txtSearch", "slider")) return 11;
    if (!host.setProperty("prgBuild", "progress", 0.75)) return 12;

    UiOverlaySurfaceSpec menu{};
    menu.id = "galleryPopup";
    menu.kind = UiControlKind::context_menu;
    menu.anchor = {24.0, 80.0, 180.0, 32.0};
    menu.items = {"Copy", "Paste", "Inspect"};
    if (!host.openOverlay(menu)) return 13;

    auto report = shell.renderFrame();
    if (!report || clicks != 1 || report->draw_command_count == 0 || host.openOverlayIds().size() != 1) return 14;
    if (!host.closeTopOverlay()) return 15;

    std::cout << "IEX02_CONTROL_GALLERY_PASS commands=" << report->draw_command_count
              << " controls=" << host.elementCount() << "\n";
    return 0;
}

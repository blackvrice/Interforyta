// P32-01 Interactive 06: Dialog Gallery (모달 오버레이 + UnifiedDialogService 연동).
#include "interactive_app_shell.hpp"
#include <graphics-ui/core/unified_dialog.hpp>
#include <iostream>

using namespace graphics_ui::core;
using namespace graphics_ui::examples::interactive;

int main() {
    auto shell_res = InteractiveAppShell::create({"06 Dialog Gallery", {960.0, 600.0}, 1.0, "fluent2.dark"});
    if (!shell_res) return 1;
    auto& shell = **shell_res;
    auto& host = shell.host();

    if (!shell.addPanel("root", "", UiLayoutMode::flow_column, 960.0, 600.0)) return 2;
    if (!shell.addButton("btnOpenModal", "root", "Open File Dialog")) return 3;

    bool dialog_opened = false;
    host.onEvent("btnOpenModal", UiEventKind::click, [&](const UiEvent&) {
        UiOverlaySurfaceSpec modal{};
        modal.id = "fileDialogModal";
        modal.kind = UiControlKind::popup;
        modal.modal = true;
        modal.anchor = {240.0, 140.0, 480.0, 300.0};
        modal.items = {"Open", "Cancel"};
        if (host.openOverlay(modal)) dialog_opened = true;
    });

    if (!shell.clickElementCenter("btnOpenModal")) return 4;
    if (!dialog_opened || host.openOverlayIds().size() != 1) return 5;

    auto report = shell.renderFrame();
    if (!report || report->draw_command_count == 0) return 6;
    if (!host.closeTopOverlay() || !host.openOverlayIds().empty()) return 7;

    std::cout << "IEX06_DIALOG_GALLERY_PASS commands=" << report->draw_command_count << "\n";
    return 0;
}

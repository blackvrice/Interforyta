// P32-01 Interactive 19: C ABI & Interactive Theme Pack (C ABI .guit 내보내기 -> Interactive UI 적용).
#include "interactive_app_shell.hpp"
#include <graphics-ui/c_api/graphics_ui_c.h>
#include <graphics-ui/core/theme_package.hpp>
#include <iostream>
#include <span>

using namespace graphics_ui::core;
using namespace graphics_ui::examples::interactive;

int main() {
    // 1) C ABI로 공식 테마 등록 및 바이너리 .guit AOT 내보내기.
    gui_theme_manager_t* c_mgr = nullptr;
    if (gui_theme_manager_create(&c_mgr) != GUI_STATUS_OK) return 1;
    size_t count = 0;
    if (gui_theme_manager_register_official_themes(c_mgr, &count) != GUI_STATUS_OK || count < 50) return 2;
    if (gui_theme_manager_set_theme(c_mgr, "nord.dark") != GUI_STATUS_OK) return 3;

    uint8_t* aot = nullptr;
    size_t size = 0;
    if (gui_theme_manager_export_active_aot(c_mgr, &aot, &size) != GUI_STATUS_OK) return 4;
    auto loaded = loadThemeFromBinaryAot(std::span<const uint8_t>(aot, size));
    gui_c_bytes_free(aot);
    gui_theme_manager_destroy(c_mgr);
    if (!loaded || loaded->id != "nord.dark") return 5;

    // 2) 내보낸 테마를 Interactive GUI 셸에 적용해 클릭·렌더링 검증.
    auto shell_res = InteractiveAppShell::create({"19 C ABI Theme Pack", {800.0, 480.0}, 1.0, loaded->id});
    if (!shell_res) return 6;
    auto& shell = **shell_res;
    if (!shell.addPanel("root", "", UiLayoutMode::flow_column, 800.0, 480.0)) return 7;
    if (!shell.addButton("btnApplyCAbi", "root", "C ABI Theme Applied", 220.0, 40.0)) return 8;
    if (!shell.clickElementCenter("btnApplyCAbi")) return 9;

    auto report = shell.renderFrame();
    if (!report || report->draw_command_count == 0 || report->active_theme_id != "nord.dark") return 10;
    std::cout << "IEX19_C_ABI_INTERACTIVE_PASS abi=" << gui_c_abi_version()
              << " aot_bytes=" << size << " commands=" << report->draw_command_count << "\n";
    return 0;
}

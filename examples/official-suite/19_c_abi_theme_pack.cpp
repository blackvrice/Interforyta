// 19. C ABI & Optional Theme Pack (.guit AOT 번들)
#include <graphics-ui/c_api/graphics_ui_c.h>
#include <graphics-ui/core/theme_package.hpp>
#include <iostream>
#include <span>

int main() {
    gui_theme_manager_t* mgr = nullptr;
    if (gui_theme_manager_create(&mgr) != GUI_STATUS_OK) return 1;
    size_t count = 0;
    if (gui_theme_manager_register_official_themes(mgr, &count) != GUI_STATUS_OK || count < 50) return 2;
    if (gui_theme_manager_set_theme(mgr, "nord.dark") != GUI_STATUS_OK) return 3;

    uint8_t* aot = nullptr;
    size_t size = 0;
    if (gui_theme_manager_export_active_aot(mgr, &aot, &size) != GUI_STATUS_OK) return 4;
    auto loaded = graphics_ui::core::loadThemeFromBinaryAot(std::span<const uint8_t>(aot, size));
    gui_c_bytes_free(aot);
    gui_theme_manager_destroy(mgr);
    if (!loaded || loaded->id != "nord.dark") return 5;
    std::cout << "EX19_C_ABI_THEME_PACK_PASS abi=" << gui_c_abi_version() << " aot_bytes=" << size << "\n";
    return 0;
}

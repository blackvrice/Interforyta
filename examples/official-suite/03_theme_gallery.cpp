// 03. Theme Gallery (50종 공식 테마 전환 + WCAG 대비 감사)
#include <graphics-ui/core/official_themes.hpp>
#include <graphics-ui/core/theme_engine.hpp>
#include <iostream>

using namespace graphics_ui::core;

int main() {
    auto mgr = ThemeManager::create();
    if (!mgr || !registerAllOfficialThemes(**mgr)) return 1;
    const auto ids = (*mgr)->registeredThemeIds();
    if (ids.size() < 50) return 2;
    for (const char* id : {"fluent2.dark", "material3.light", "macos.glass.dark", "adwaita.light", "aero.glass"}) {
        if (!(*mgr)->setTheme(id)) return 3;
        const auto active = (*mgr)->activeTheme();
        if (computeContrastRatio(active.colors.text_primary, active.colors.surface) < 4.5) return 4;
    }
    std::cout << "EX03_THEME_GALLERY_PASS themes=" << ids.size() << "\n";
    return 0;
}

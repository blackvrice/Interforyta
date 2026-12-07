// 04. Material & Effect Gallery (Acrylic/Mica/Frosted/Aero/Glossy 및 품질 폴백)
#include <graphics-ui/core/official_themes.hpp>
#include <graphics-ui/core/theme_engine.hpp>
#include <iostream>

using namespace graphics_ui::core;

int main() {
    auto mgr = ThemeManager::create();
    if (!mgr || !registerAllOfficialThemes(**mgr)) return 1;
    if (!(*mgr)->setTheme("macos.glass.dark") || !(*mgr)->setEffectQuality(EffectQuality::high)) return 2;
    const auto high_mat = (*mgr)->activeTheme().surface_material;
    if (!(*mgr)->setEffectQuality(EffectQuality::disabled)) return 3;
    const auto low_mat = (*mgr)->activeTheme().surface_material;
    if (high_mat.blur_radius <= 0.0 || low_mat.blur_radius != 0.0) return 4;
    std::cout << "EX04_MATERIAL_EFFECT_GALLERY_PASS high_blur=" << high_mat.blur_radius
              << " fallback_blur=" << low_mat.blur_radius << "\n";
    return 0;
}

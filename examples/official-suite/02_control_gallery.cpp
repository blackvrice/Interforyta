// 02. Control Gallery (확장 범용 컨트롤 + 컨트롤 템플릿 레지스트리)
#include <graphics-ui/core/control_templates.hpp>
#include <graphics-ui/core/extended_controls.hpp>
#include <graphics-ui/core/official_themes.hpp>
#include <iostream>

using namespace graphics_ui::core;

int main() {
    auto mgr = ThemeManager::create();
    auto tpl = ControlTemplateRegistry::create();
    if (!mgr || !tpl || !registerAllOfficialThemes(**mgr)) return 1;

    NumericUpDownModel spin(0.0, 100.0, 5.0, 0);
    if (!spin.setValue(25.0)) return 2;
    spin.increment();
    if (spin.value() != 30.0) return 3;

    RangeSliderModel range(0.0, 100.0, 20.0, 80.0);
    if (!range.setRange(25.0, 75.0)) return 4;

    auto draws = (*tpl)->renderControl(
        (*mgr)->activeTheme(),
        {TemplateControlKind::button, LayoutRect{0, 0, 120, 36}, "Apply", "check", ThemeControlState::normal, false, 0.0, 1},
        "graphics.icons.default", ThemeDensity::comfortable, EffectQuality::high);
    if (!draws || draws->empty()) return 5;
    std::cout << "EX02_CONTROL_GALLERY_PASS draws=" << draws->size() << "\n";
    return 0;
}

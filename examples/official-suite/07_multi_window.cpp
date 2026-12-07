// 07. Multi Window (창별 테마 오버라이드 + 멀티 모니터 DPI)
#include <graphics-ui/core/docking.hpp>
#include <array>
#include <iostream>

using namespace graphics_ui::core;

int main() {
    auto dock = DockLayout::create(std::array<DockPaneId, 3>{1, 2, 3});
    if (!dock) return 1;
    if (!(*dock)->undock(2, {100, 100, 480, 320})) return 2;
    if (!(*dock)->setWindowThemeOverride(0, "fluent2.dark") ||
        !(*dock)->setWindowThemeOverride(2, "macos.glass.light") ||
        !(*dock)->setWindowDpiScale(0, 1.0) ||
        !(*dock)->setWindowDpiScale(2, 1.5)) return 3;
    if ((*dock)->effectiveWindowTheme(2, "graphics.modern.dark").value() != "macos.glass.light") return 4;
    if ((*dock)->windowDpiScale(2).value() != 1.5) return 5;
    std::cout << "EX07_MULTI_WINDOW_PASS floating=1 dpi=1.5\n";
    return 0;
}

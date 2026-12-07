// 05. Theme Designer Demo (복제·편집·Undo/Redo·양방향 GCSS·AOT 내보내기)
#include <graphics-ui/core/official_themes.hpp>
#include <graphics-ui/core/theme_designer.hpp>
#include <iostream>

using namespace graphics_ui::core;

int main() {
    auto mgr = ThemeManager::create();
    if (!mgr || !registerAllOfficialThemes(**mgr)) return 1;
    auto session = ThemeDesignerSession::createFromClone(**mgr, "fluent2.dark", "custom.studio.dark", "Studio Dark");
    if (!session) return 3;
    if (!(*session)->setColorSlot(ThemeColorSlot::accent, RenderColor{64, 180, 255, 255})) return 4;
    if (!(*session)->undo() || !(*session)->redo()) return 5;
    const auto gcss = (*session)->exportTokensGcss();
    if (!(*session)->applyTokensGcss(gcss, **mgr)) return 6;
    auto aot = (*session)->buildBinaryAot();
    if (!aot || aot->empty()) return 7;
    std::cout << "EX05_THEME_DESIGNER_DEMO_PASS aot_bytes=" << aot->size() << "\n";
    return 0;
}

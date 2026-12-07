// 11. GXML App (선언적 GXML/GCSS + g:if/g:for/theme:* + 바이너리 AOT)
#include <graphics-ui/core/gxml_advanced.hpp>
#include <graphics-ui/core/official_themes.hpp>
#include <iostream>

using namespace graphics_ui::core;

int main() {
    auto mgr = ThemeManager::create();
    if (!mgr || !registerAllOfficialThemes(**mgr)) return 1;
    const char* gxml = R"(<Panel id="app" theme="theme:surface" /><Button id="item" g:for="nav" text="{item}" />)";
    const char* gcss = R"(Button:hover { background: #3366aa; material: material(acrylic); })";
    auto aot = compileGxmlGcssToAot(gxml, gcss);
    if (!aot) return 2;
    auto pkg = loadGxmlGcssFromAot(*aot);
    if (!pkg) return 3;
    auto nodes = evaluateGxmlTemplates(*pkg, {}, {{"nav", {"Home", "Settings"}}}, (*mgr)->activeTheme());
    if (!nodes || nodes->size() != 3) return 4;
    std::cout << "EX11_GXML_APP_PASS nodes=" << nodes->size() << " aot_bytes=" << aot->size() << "\n";
    return 0;
}

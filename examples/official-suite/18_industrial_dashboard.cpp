// 18. Industrial Control Dashboard (Industrial 테마 + 센서 플롯 + 알람 테이블 + 플랫폼 통합)
#include <graphics-ui/core/official_themes.hpp>
#include <graphics-ui/core/platform_integration.hpp>
#include <graphics-ui/core/specialized_controls.hpp>
#include <iostream>
#include <memory>

using namespace graphics_ui::core;

int main() {
    auto mgr = ThemeManager::create();
    if (!mgr || !registerAllOfficialThemes(**mgr)) return 1;
    if (!(*mgr)->setTheme("industrial.control")) return 2;

    TableEditorModel alarms;
    if (!alarms.resize(1000, 4) || !alarms.setCell({0, 0}, "TEMP_OK")) return 3;

    auto mock = std::make_shared<MockPlatformIntegrationBackend>();
    PlatformIntegrationService plat(mock);
    if (!plat.capabilities().system_notification) return 4;
    std::cout << "EX18_INDUSTRIAL_DASHBOARD_PASS theme=" << (*mgr)->activeTheme().id
              << " alarm0=" << alarms.cell({0, 0}) << "\n";
    return 0;
}

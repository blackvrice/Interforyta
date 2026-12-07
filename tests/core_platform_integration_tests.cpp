#include <graphics-ui/core/official_themes.hpp>
#include <graphics-ui/core/platform_integration.hpp>

#include <iostream>

namespace {

int g_failures = 0;

void expect(bool cond, const char* msg) {
    if (!cond) {
        std::cerr << "[FAIL] " << msg << "\n";
        ++g_failures;
    }
}

} // namespace

int main() {
    using namespace graphics_ui::core;

    auto mock = std::make_shared<MockPlatformIntegrationBackend>();
    PlatformIntegrationService svc(mock);

    // 1) Capability 조회 및 정상 호출 검증.
    expect(svc.capabilities().system_theme_detection && svc.capabilities().standard_paths, "Capabilities reported");
    auto home = svc.standardPath(StandardPathKind::home);
    expect(home && home.value() == "/mock/home", "standardPath(home) succeeds");
    auto loc = svc.detectSystemLocale();
    expect(loc && loc.value() == "ko-KR", "detectSystemLocale succeeds");
    auto fonts = svc.enumerateSystemFonts();
    expect(fonts && fonts.value().size() == 3, "enumerateSystemFonts succeeds");

    // 2) SystemThemeSnapshot -> ThemeManager::applySystemAdaptiveTheme 직접 연동 검증.
    auto mgr_res = ThemeManager::create();
    expect(static_cast<bool>(mgr_res), "ThemeManager created");
    if (mgr_res && registerStage2OfficialThemes(**mgr_res)) {
        auto snap = svc.detectSystemTheme();
        expect(static_cast<bool>(snap), "detectSystemTheme succeeds");
        if (snap) {
            auto picked = (*mgr_res)->applySystemAdaptiveTheme(snap.value(), true);
            expect(picked && picked.value() == "fluent2.dark", "Windows dark snapshot selects fluent2.dark");
        }
    }

    // 3) URL 보안 정책 검증 (https/http/mailto 허용, javascript:/cmd:/file: 차단).
    expect(static_cast<bool>(svc.openUrl("https://graphicsui.dev")), "https URL allowed");
    expect(!svc.openUrl("javascript:alert(1)"), "javascript: URL blocked");
    expect(!svc.openUrl("file:///C:/Windows/system32/cmd.exe"), "file: URL blocked");
    expect(mock->opened_urls.size() == 1, "Only allowed URL forwarded to backend");

    // 4) 알림 및 전역 단축키 등록/중복/해제 검증.
    expect(static_cast<bool>(svc.showNotification({"Build Finished", "GraphicsUI 1.0", false})),
           "System notification succeeds");
    expect(static_cast<bool>(svc.registerGlobalHotkey(1, KeyChord{KeyCode{32}, KeyModifiers::control})),
           "Global hotkey registered");
    expect(!svc.registerGlobalHotkey(1, KeyChord{KeyCode{32}, KeyModifiers::control}),
           "Duplicate hotkey ID rejected");
    expect(static_cast<bool>(svc.unregisterGlobalHotkey(1)), "Global hotkey unregistered");

    // 5) Capability 미지원 시 명시적 오류 반환 검증.
    mock->caps.system_notification = false;
    expect(!svc.showNotification({"Blocked", "Unsupported", false}),
           "Unsupported capability fails explicitly");

    if (g_failures == 0) {
        std::cout << "core_platform_integration_contracts PASS (capabilities, URL security, theme bridge, hotkeys, notifications)\n";
        return 0;
    }
    std::cerr << "core_platform_integration_contracts FAILED (" << g_failures << " failures)\n";
    return 1;
}

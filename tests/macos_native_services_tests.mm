// P33-03: macOS Native 플랫폼 통합(AppKit / CoreText / NSOpenPanel / NSPasteboard / NSAccessibility) 테스트다.

#include <graphics-ui/platform/macos_native_services.hpp>

#include <iostream>
#include <stdexcept>

namespace {

namespace core = graphics_ui::core;
namespace plat = graphics_ui::platform;

void require(bool cond, const char* msg) {
    if (!cond) throw std::runtime_error(msg);
}

} // namespace

int main() {
    try {
        // 1. PlatformIntegrationService 표준 경로·테마·로케일·CoreText 폰트 열거 검증
        auto backend = plat::createMacOsPlatformIntegrationBackend();
        require(backend != nullptr, "createMacOsPlatformIntegrationBackend failed");
        core::PlatformIntegrationService svc(backend);
        const auto caps = svc.capabilities();
        require(caps.standard_paths && caps.system_theme_detection &&
                caps.system_locale_detection && caps.system_font_detection,
                "macOS capabilities missing");

        const auto home = svc.standardPath(core::StandardPathKind::home);
        const auto tmp = svc.standardPath(core::StandardPathKind::temp);
        require(home.has_value() && !home->empty() && tmp.has_value() && !tmp->empty(),
                "macOS standardPath failed");

        const auto theme = svc.detectSystemTheme();
        require(theme.has_value() && theme->host_os == core::HostOsKind::macos && theme->dpi_scale >= 1.0,
                "macOS detectSystemTheme failed");
        const auto locale = svc.detectSystemLocale();
        require(locale.has_value() && !locale->empty(), "macOS detectSystemLocale failed");
        const auto fonts = svc.enumerateSystemFonts();
        require(fonts.has_value() && !fonts->empty(), "macOS enumerateSystemFonts failed");

        // 부정 URL 스킴 거부 확인
        require(!svc.openUrl("javascript:alert(1)").has_value(), "unsafe URL scheme must be rejected");

        // 2. NSOpenPanel / NSSavePanel 비대화형 프로브
        core::NativeFileDialogSpec spec{};
        spec.kind = core::FileDialogKind::open_file;
        spec.title = "Open GraphicsUI Document";
        spec.filters.push_back({"GraphicsUI Markup", {"*.gxml", "*.gcss"}});
        const auto dlg_probe = plat::probeMacOsFileDialogConfiguration(spec);
        require(dlg_probe.has_value() && dlg_probe->spec_valid && dlg_probe->panel_created && dlg_probe->title_applied,
                "probeMacOsFileDialogConfiguration failed");

        // 3. CoreText 컬러 이모지 분석
        const auto emoji = plat::analyzeMacOsCoreTextEmojiRun("\xF0\x9F\x9A\x80", 24.0, "Apple Color Emoji");
        require(emoji.has_value() && emoji->glyph_count > 0 && emoji->typographic_width > 0.0,
                "analyzeMacOsCoreTextEmojiRun failed");

        // 4. 숨김 NSWindow / Retina / NSMenu / NSTextInputContext / NSAccessibility 프로브
        const auto ui_probe = plat::probeMacOsNativeUiServices();
        require(ui_probe.has_value() && ui_probe->hidden_window_created &&
                ui_probe->native_menu_created && ui_probe->native_menu_item_count == 3 &&
                ui_probe->text_input_context_supported && ui_probe->accessibility_role_mapped,
                "probeMacOsNativeUiServices failed");

        std::cout << "macos_native_services_tests PASS"
                  << " (locale=" << *locale
                  << ", fonts=" << fonts->size()
                  << ", scale=" << ui_probe->backing_scale_factor
                  << ", color_emoji=" << (emoji->color_bitmap_supported ? "true" : "false") << ")\n";
        return 0;
    } catch (const std::exception& ex) {
        std::cerr << "macos_native_services_tests FAIL: " << ex.what() << "\n";
        return 1;
    }
}

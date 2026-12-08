// P33-02: Linux Native 플랫폼 통합(X11/Wayland/XDG Portal/IBus·Fcitx/AT-SPI/Fontconfig) 검증 테스트다.

#include <graphics-ui/platform/linux_native_services.hpp>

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
        // 1. 데스크톱 환경 및 디스플레이 서버 감지
        const auto env = plat::detectLinuxDesktopEnvironment();
        std::cout << "[LinuxEnv] display_server=" << static_cast<int>(env.display_server)
                  << " desktop_env=" << static_cast<int>(env.desktop_env)
                  << " im=" << env.im_framework
                  << " portal=" << (env.xdg_portal_available ? "true" : "false")
                  << " at_spi=" << (env.at_spi_bus_available ? "true" : "false") << "\n";

        // 2. PlatformIntegrationService 표준 경로·테마·로케일·폰트 검증
        auto backend = plat::createLinuxPlatformIntegrationBackend();
        require(backend != nullptr, "createLinuxPlatformIntegrationBackend failed");
        core::PlatformIntegrationService svc(backend);
        const auto caps = svc.capabilities();
        require(caps.standard_paths && caps.system_theme_detection && caps.system_locale_detection,
                "Core Linux platform capabilities missing");

        const auto tmp_dir = svc.standardPath(core::StandardPathKind::temp);
        require(tmp_dir.has_value() && !tmp_dir->empty(), "standardPath(temp) failed");
        const auto home_dir = svc.standardPath(core::StandardPathKind::home);
        require(home_dir.has_value() && !home_dir->empty(), "standardPath(home) failed");

        const auto theme = svc.detectSystemTheme();
        require(theme.has_value() &&
                (theme->os == core::HostOsKind::linux_gnome ||
                 theme->os == core::HostOsKind::linux_kde ||
                 theme->os == core::HostOsKind::linux_other),
                "detectSystemTheme failed");
        const auto locale = svc.detectSystemLocale();
        require(locale.has_value() && !locale->empty(), "detectSystemLocale failed");

        if (caps.system_font_detection) {
            const auto fonts = svc.enumerateSystemFonts();
            require(fonts.has_value() && !fonts->empty(), "enumerateSystemFonts failed");
            std::cout << "[LinuxFonts] count=" << fonts->size() << " first=" << (*fonts)[0] << "\n";
        }

        // 부정 URL 스킴 차단 확인
        require(!svc.openUrl("javascript:alert(1)").has_value(), "unsafe URL scheme must be rejected");

        // 3. XDG Portal / Zenity / KDialog 비대화형 파일 다이얼로그 프로브
        core::NativeFileDialogSpec spec{};
        spec.kind = core::FileDialogKind::open_file;
        spec.title = "Open GraphicsUI Document";
        spec.filters.push_back({"GraphicsUI Markup", {"*.gxml", "*.gcss"}});
        const auto dlg_probe = plat::probeLinuxPortalFileDialogConfiguration(spec);
        require(dlg_probe.has_value() && dlg_probe->spec_valid && dlg_probe->normalized_filter_count == 1,
                "probeLinuxPortalFileDialogConfiguration failed");

        // 부정 필터 거부 확인
        core::NativeFileDialogSpec bad_spec{};
        bad_spec.filters.push_back({"", {}});
        require(!plat::probeLinuxPortalFileDialogConfiguration(bad_spec).has_value(),
                "invalid file dialog spec must be rejected");

        // 4. Wayland/X11/IME/AT-SPI 프로브
        const auto ui_probe = plat::probeLinuxNativeUiServices();
        require(ui_probe.has_value(), "probeLinuxNativeUiServices failed");

        std::cout << "linux_native_services_tests PASS (backend=" << dlg_probe->selected_backend
                  << ", locale=" << *locale
                  << ", dark=" << (theme->prefer_dark ? "true" : "false") << ")\n";
        return 0;
    } catch (const std::exception& ex) {
        std::cerr << "linux_native_services_tests FAIL: " << ex.what() << "\n";
        return 1;
    }
}

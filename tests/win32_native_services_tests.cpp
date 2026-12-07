#include <graphics-ui/platform/win32_native_services.hpp>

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
    using namespace graphics_ui::platform;

    // 1) 실제 Windows COM IFileOpenDialog 비대화형(Show 미호출) 구성 프로브.
    {
        NativeFileDialogSpec open_spec{};
        open_spec.kind = FileDialogKind::open_multiple_files;
        open_spec.title = "Open GraphicsUI Files";
        open_spec.filters = {
            FileDialogFilter{"GraphicsUI Markup", {"*.gxml", "*.gcss"}},
            FileDialogFilter{"All Files", {"*.*"}},
        };
        open_spec.default_filter_index = 0;
        auto probe = probeWin32FileDialogConfiguration(open_spec);
        expect(static_cast<bool>(probe), "Win32 IFileOpenDialog COM probe succeeds");
        if (probe) {
            expect(probe.value().com_initialized && probe.value().dialog_created &&
                       probe.value().options_applied && probe.value().filters_applied &&
                       probe.value().applied_filter_count == 2,
                   "IFileOpenDialog options and 2 filters applied via COM");
        }
    }

    // 2) 실제 Windows COM IFileSaveDialog 비대화형 구성 프로브.
    {
        NativeFileDialogSpec save_spec{};
        save_spec.kind = FileDialogKind::save_file;
        save_spec.title = "Export PDF";
        save_spec.default_file_name = "report";
        save_spec.default_extension = "pdf";
        save_spec.filters = {FileDialogFilter{"PDF Document", {"*.pdf"}}};
        auto probe = probeWin32FileDialogConfiguration(save_spec);
        expect(static_cast<bool>(probe) && probe.value().dialog_created && probe.value().applied_filter_count == 1,
               "Win32 IFileSaveDialog COM probe succeeds");
    }

    // 3) 실제 Windows COM 폴더 선택기(FOS_PICKFOLDERS) 프로브.
    {
        NativeFileDialogSpec folder_spec{};
        folder_spec.kind = FileDialogKind::select_folder;
        folder_spec.title = "Select Workspace Folder";
        auto probe = probeWin32FileDialogConfiguration(folder_spec);
        expect(static_cast<bool>(probe) && probe.value().dialog_created && probe.value().options_applied,
               "Win32 Folder picker COM probe succeeds");
    }

    // 4) 실제 Windows DirectWrite IDWriteFactory2 컬러 이모지(COLR/CPAL) 레이어 분석 검증.
    {
        auto analysis = analyzeWin32ColorEmojiRun("😀", 24.0f, "Segoe UI Emoji");
        expect(static_cast<bool>(analysis), "DirectWrite Segoe UI Emoji analysis succeeds");
        if (analysis) {
            expect(analysis.value().color_layers_supported, "Segoe UI Emoji supports COLR/CPAL color glyph layers");
            expect(analysis.value().layer_count >= 2, "Grinning face emoji has >= 2 color layers");
            std::cout << "  [DirectWrite ColorEmoji] font=\"" << analysis.value().font_family
                      << "\" layers=" << analysis.value().layer_count << "\n";
        }
    }

    // 5) P20-03: 실제 Windows OS 통합 백엔드(레지스트리 테마/Accent, KnownFolders, Locale, DirectWrite Fonts) 실기 검증.
    {
        auto backend = createWin32PlatformIntegrationBackend();
        PlatformIntegrationService svc(backend);
        const auto caps = svc.capabilities();
        expect(caps.standard_paths && caps.system_theme_detection &&
                   caps.system_locale_detection && caps.system_font_detection,
               "Win32 platform integration capabilities reported");

        auto home = svc.standardPath(StandardPathKind::home);
        auto temp = svc.standardPath(StandardPathKind::temp);
        expect(home && !home.value().empty() && temp && !temp.value().empty(),
               "Win32 KnownFolders home & temp resolved");

        auto theme = svc.detectSystemTheme();
        expect(theme && theme.value().os == HostOsKind::windows,
               "Win32 registry/SPI system theme detected");

        auto locale = svc.detectSystemLocale();
        expect(locale && locale.value().size() >= 2, "Win32 user locale detected");

        auto fonts = svc.enumerateSystemFonts();
        expect(fonts && fonts.value().size() >= 10, "Win32 DirectWrite system fonts enumerated");

        // 보안 검증: openUrl은 위험 스킴(javascript:)을 ShellExecuteW 호출 전 Core 계층에서 차단한다.
        expect(!svc.openUrl("javascript:alert(1)"), "Win32 openUrl blocks dangerous scheme before ShellExecuteW");

        if (theme && locale && fonts) {
            std::cout << "  [Win32 PlatformIntegration] dark=" << (theme.value().prefer_dark ? "true" : "false")
                      << " high_contrast=" << (theme.value().high_contrast ? "true" : "false")
                      << " locale=\"" << locale.value() << "\" fonts=" << fonts.value().size() << "\n";
        }
    }

    if (g_failures == 0) {
        std::cout << "win32_native_services_contracts PASS (COM IFileDialog + DirectWrite COLR/CPAL + Win32 PlatformIntegration)\n";
        return 0;
    }
    std::cerr << "win32_native_services_contracts FAILED (" << g_failures << " failures)\n";
    return 1;
}

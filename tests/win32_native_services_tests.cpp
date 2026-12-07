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

        // 6) P33-01: Win32 Capability 정직 보고 + Global Hotkey + System Notification 실기 검증.
        const bool tray_avail = isWin32ShellTrayAvailable();
        expect(caps.clipboard && caps.os_file_drag_drop && caps.native_menu &&
                   caps.global_hotkey && caps.file_association && caps.uri_scheme &&
                   caps.system_tray == tray_avail && caps.system_notification == tray_avail,
               "Win32 platform integration capabilities accurately match session environment");

        // Global Hotkey: Ctrl+Alt+Shift+F12 (충돌 가능성 최소 키 조합, VK_F12 = 0x7B) 등록 -> 중복 거부 -> 해제.
        const KeyChord safe_chord{0x7Bu, KeyModifiers::control | KeyModifiers::alt | KeyModifiers::shift};
        auto hk_reg = svc.registerGlobalHotkey(0x4755u, safe_chord);
        expect(static_cast<bool>(hk_reg), "Win32 RegisterHotKey succeeds on hidden HWND");
        expect(!svc.registerGlobalHotkey(0x4755u, safe_chord), "Duplicate Global Hotkey ID rejected");
        if (hk_reg) {
            expect(static_cast<bool>(svc.unregisterGlobalHotkey(0x4755u)), "Win32 UnregisterHotKey succeeds");
        }
        expect(!svc.unregisterGlobalHotkey(0x4755u), "Unregistering unknown hotkey ID rejected");

        // System Notification (Shell_TrayWnd 존재 시 실기 성공, 격리 세션 시 정직한 capability/오류 거부).
        SystemNotificationSpec notif{"GraphicsUI Test", "P33-01 silent notification probe", true};
        if (tray_avail) {
            expect(static_cast<bool>(svc.showNotification(notif)), "Win32 Shell_NotifyIconW silent notification succeeds");
        } else {
            expect(!svc.showNotification(notif), "Isolated session without Shell_TrayWnd rejects notification honestly");
        }
        expect(!svc.showNotification(SystemNotificationSpec{"", "", true}), "Empty notification rejected");
    }

    // 7) P33-01: Win32SystemTrayIcon RAII 수명 (Shell_TrayWnd 존재 시 실기, 격리 세션 시 정직한 실패 검증).
    {
        const bool tray_avail = isWin32ShellTrayAvailable();
        auto tray = Win32SystemTrayIcon::create(0x47554920u, "GraphicsUI Tray Probe");
        if (tray_avail) {
            expect(static_cast<bool>(tray) && (*tray)->isActive(), "Win32SystemTrayIcon created via Shell_NotifyIconW");
            if (tray) {
                expect(static_cast<bool>((*tray)->updateTooltip("GraphicsUI Tray Updated")), "Tray tooltip updated");
                expect(static_cast<bool>((*tray)->showBalloon(SystemNotificationSpec{"Tray", "Silent probe", true})),
                       "Tray silent balloon succeeds");
            }
        } else {
            expect(!tray, "Isolated session without Shell_TrayWnd does not fake Shell_NotifyIconW success");
            std::cout << "  [Win32 SystemTray] shell_tray_available=false (isolated non-interactive session)\n";
        }
        expect(!Win32SystemTrayIcon::create(0u, "Invalid"), "Zero tray UID rejected");
    }

    // 8) P33-01: File Association (.txt) & URI Scheme (https) AssocQueryStringW 읽기 전용 실기 조회.
    {
        auto txt_assoc = queryWin32FileAssociation(".txt");
        expect(static_cast<bool>(txt_assoc) && !txt_assoc->executable_path.empty(),
               "Win32 AssocQueryStringW resolves .txt executable");
        auto https_assoc = queryWin32UriSchemeHandler("https");
        expect(static_cast<bool>(https_assoc) &&
                   (!https_assoc->executable_path.empty() || !https_assoc->friendly_app_name.empty()),
               "Win32 AssocQueryStringW resolves https URI handler");
        expect(!queryWin32FileAssociation("txt"), "Extension without leading dot rejected");
        expect(!queryWin32FileAssociation("..\\evil"), "Path traversal extension rejected");
        expect(!queryWin32UriSchemeHandler("javascript:alert(1)"), "Invalid URI scheme chars rejected");
        if (txt_assoc && https_assoc) {
            std::cout << "  [Win32 Assoc] .txt=\"" << txt_assoc->friendly_app_name
                      << "\" https=\"" << https_assoc->friendly_app_name << "\"\n";
        }
    }

    // 9) P33-01: 숨김 HWND OLE IDropTarget RegisterDragDrop / RevokeDragDrop 실기 검증.
    {
        auto dnd = probeWin32OleDragDrop();
        expect(static_cast<bool>(dnd) && dnd->ole_initialized && dnd->hidden_hwnd_created &&
                   dnd->drop_target_registered && dnd->drop_target_revoked,
               "Win32 OLE IDropTarget RegisterDragDrop/RevokeDragDrop succeeds");
    }

    // 10) P33-01: 숨김 HWND DPI / IMM32 / Native HMENU / Color·Font Dialog 비대화형 프로브.
    {
        auto ui_probe = probeWin32NativeUiServices();
        expect(static_cast<bool>(ui_probe) && ui_probe->hidden_hwnd_created &&
                   ui_probe->window_dpi >= 96 && ui_probe->imm32_context_queried &&
                   ui_probe->native_menu_created && ui_probe->native_menu_item_count == 3 &&
                   ui_probe->color_dialog_struct_valid && ui_probe->font_dialog_struct_valid,
               "Win32 hidden HWND DPI/IMM32/NativeMenu/ColorFont probe succeeds");
        if (ui_probe) {
            std::cout << "  [Win32 NativeUI] dpi=" << ui_probe->window_dpi
                      << " menu_items=" << ui_probe->native_menu_item_count << "\n";
        }
    }

    // 11) P33-01: Win32 Clipboard 읽기 실기 검증 (사용자 기존 클립보드 보존).
    {
        auto clip = readWin32ClipboardUtf8();
        expect(static_cast<bool>(clip) || clip.error() == ErrorCode::busy,
               "Win32 CF_UNICODETEXT clipboard read succeeds (or busy)");
    }

    if (g_failures == 0) {
        std::cout << "win32_native_services_contracts PASS (COM IFileDialog + DirectWrite COLR/CPAL + Win32 PlatformIntegration 15/15 + Tray/Notify/Hotkey/Assoc/OLE-DnD/DPI/IMM32/Menu)\n";
        return 0;
    }
    std::cerr << "win32_native_services_contracts FAILED (" << g_failures << " failures)\n";
    return 1;
}

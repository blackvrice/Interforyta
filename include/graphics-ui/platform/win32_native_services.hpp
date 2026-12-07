#pragma once

#include <graphics-ui/core/complex_text.hpp>
#include <graphics-ui/core/native_file_dialog.hpp>
#include <graphics-ui/core/platform_integration.hpp>

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace graphics_ui::platform {

// Windows COM IFileOpenDialog/IFileSaveDialog 백엔드를 생성한다.
[[nodiscard]] std::shared_ptr<core::NativeFileDialogHost> createWin32FileDialogHost();

// 전경 창을 띄우지 않고(Show 미호출) 실제 COM IFileOpenDialog/IFileSaveDialog 인스턴스에
// 옵션·제목·필터·초기 경로가 정상 바인딩되는지 검증하는 비대화형(non-interactive) 프로브다.
struct Win32FileDialogProbeReport {
    bool com_initialized{};
    bool dialog_created{};
    bool options_applied{};
    bool filters_applied{};
    std::uint32_t applied_filter_count{};
};

[[nodiscard]] core::Result<Win32FileDialogProbeReport> probeWin32FileDialogConfiguration(
    const core::NativeFileDialogSpec& spec);

// Windows DirectWrite IDWriteFactory2::TranslateColorGlyphRun을 통해
// 시스템 폰트(예: Segoe UI Emoji)에서 실제 컬러 글리프 레이어(COLR/CPAL)를 조회한다.
struct Win32ColorGlyphLayer {
    std::uint16_t glyph_index{};
    std::uint8_t red{};
    std::uint8_t green{};
    std::uint8_t blue{};
    std::uint8_t alpha{};
};

struct Win32ColorEmojiAnalysis {
    std::string font_family;
    bool color_layers_supported{};
    std::uint32_t layer_count{};
    std::vector<Win32ColorGlyphLayer> layers;
};

[[nodiscard]] core::Result<Win32ColorEmojiAnalysis> analyzeWin32ColorEmojiRun(
    std::string_view emoji_utf8,
    float em_size = 24.0f,
    std::string_view font_family = "Segoe UI Emoji");

// Windows 실제 OS 통합 백엔드(레지스트리 테마/Accent, KnownFolders, Locale, DirectWrite Fonts,
// ShellExecute, System Tray/Notification, Global Hotkey)를 생성한다.
[[nodiscard]] std::shared_ptr<core::PlatformIntegrationBackend> createWin32PlatformIntegrationBackend();

// 현재 세션에 Explorer Shell_TrayWnd가 존재해 System Tray/Balloon 알림을 표시할 수 있는지 조회한다.
[[nodiscard]] bool isWin32ShellTrayAvailable() noexcept;

// 숨김 HWND 기반 RAII Win32 System Tray 아이콘(Shell_NotifyIconW)이다.
class Win32SystemTrayIcon {
public:
    [[nodiscard]] static core::Result<std::unique_ptr<Win32SystemTrayIcon>> create(
        std::uint32_t icon_uid,
        std::string_view tooltip_utf8);

    Win32SystemTrayIcon(const Win32SystemTrayIcon&) = delete;
    Win32SystemTrayIcon& operator=(const Win32SystemTrayIcon&) = delete;
    ~Win32SystemTrayIcon() noexcept;

    [[nodiscard]] core::Result<void> updateTooltip(std::string_view tooltip_utf8);
    [[nodiscard]] core::Result<void> showBalloon(const core::SystemNotificationSpec& spec);
    [[nodiscard]] bool isActive() const noexcept;

private:
    struct Impl;
    explicit Win32SystemTrayIcon(std::unique_ptr<Impl> impl) noexcept;
    std::unique_ptr<Impl> impl_;
};

// Win32 File Association / URI Scheme 읽기 전용 조회 결과다.
struct Win32AssociationInfo {
    std::string query;
    std::string executable_path;
    std::string friendly_app_name;
};

[[nodiscard]] core::Result<Win32AssociationInfo> queryWin32FileAssociation(std::string_view extension_with_dot);
[[nodiscard]] core::Result<Win32AssociationInfo> queryWin32UriSchemeHandler(std::string_view scheme_name);

// 숨김 HWND 기반 OLE IDropTarget RegisterDragDrop / RevokeDragDrop 실기 프로브 결과다.
struct Win32DragDropProbeReport {
    bool ole_initialized{};
    bool hidden_hwnd_created{};
    bool drop_target_registered{};
    bool drop_target_revoked{};
};

[[nodiscard]] core::Result<Win32DragDropProbeReport> probeWin32OleDragDrop();

// 숨김 HWND 기반 DPI / IMM32 / Native Menu / Color·Font Dialog 구조체 바인딩 비대화형 실기 프로브 결과다.
struct Win32NativeUiServicesProbeReport {
    bool hidden_hwnd_created{};
    std::uint32_t window_dpi{};
    bool imm32_context_queried{};
    bool native_menu_created{};
    std::uint32_t native_menu_item_count{};
    bool color_dialog_struct_valid{};
    bool font_dialog_struct_valid{};
};

[[nodiscard]] core::Result<Win32NativeUiServicesProbeReport> probeWin32NativeUiServices();

// Win32 CF_UNICODETEXT 클립보드 UTF-8 읽기/쓰기 유틸리티다.
[[nodiscard]] core::Result<std::string> readWin32ClipboardUtf8();
[[nodiscard]] core::Result<void> writeWin32ClipboardUtf8(std::string_view utf8_text);

} // namespace graphics_ui::platform

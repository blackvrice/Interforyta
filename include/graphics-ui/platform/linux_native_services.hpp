#pragma once

#include <graphics-ui/core/native_file_dialog.hpp>
#include <graphics-ui/core/platform_integration.hpp>

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace graphics_ui::platform {

// Linux 데스크톱 환경 분류다.
enum class LinuxDesktopEnvironment : std::uint8_t {
    unknown = 0,
    gnome,
    kde,
    xfce,
    sway,
    hyprland,
    wlroots,
    other,
};

// Linux 디스플레이 서버 세션 분류다.
enum class LinuxDisplayServer : std::uint8_t {
    unknown = 0,
    x11,
    wayland,
    headless,
};

// Linux 런타임 데스크톱/포털/IME/접근성 환경 감지 스냅샷이다.
struct LinuxEnvironmentSnapshot {
    LinuxDesktopEnvironment desktop_env{LinuxDesktopEnvironment::unknown};
    LinuxDisplayServer display_server{LinuxDisplayServer::unknown};
    std::string raw_desktop_env;
    std::string raw_session_type;
    std::string im_framework; // 예: "ibus", "fcitx", "fcitx5", "xim", ""
    bool dbus_session_available{};
    bool xdg_portal_available{};
    bool at_spi_bus_available{};
    bool xdg_open_available{};
    bool notify_send_available{};
    bool fontconfig_available{};
    bool clipboard_tool_available{};
    bool operator==(const LinuxEnvironmentSnapshot&) const = default;
};

// 현재 Linux 세션의 데스크톱 환경·디스플레이 서버·Portal·IME·AT-SPI 상태를 감지한다.
[[nodiscard]] LinuxEnvironmentSnapshot detectLinuxDesktopEnvironment();

// Linux XDG/Portal/D-Bus/Fontconfig 기반 OS 통합 백엔드를 생성한다.
[[nodiscard]] std::shared_ptr<core::PlatformIntegrationBackend> createLinuxPlatformIntegrationBackend();

// Linux XDG Desktop Portal / Zenity / KDialog 기반 네이티브 파일 다이얼로그 호스트를 생성한다.
[[nodiscard]] std::shared_ptr<core::NativeFileDialogHost> createLinuxPortalFileDialogHost();

// 화면에 다이얼로그를 띄우지 않고 Linux 파일 다이얼로그 요청 스펙과 가용 백엔드를 검증하는 비대화형 프로브다.
struct LinuxFileDialogProbeReport {
    bool spec_valid{};
    bool portal_backend_available{};
    bool zenity_available{};
    bool kdialog_available{};
    std::string selected_backend; // "xdg-desktop-portal", "zenity", "kdialog", "none"
    std::uint32_t normalized_filter_count{};
};

[[nodiscard]] core::Result<LinuxFileDialogProbeReport> probeLinuxPortalFileDialogConfiguration(
    const core::NativeFileDialogSpec& spec);

// Linux X11/Wayland/IME(IBus·Fcitx)/AT-SPI2/Clipboard 런타임 연동 가용성을 점검하는 비대화형 프로브다.
struct LinuxNativeUiServicesProbeReport {
    LinuxEnvironmentSnapshot env;
    bool wayland_socket_reachable{};
    bool x11_display_reachable{};
    bool ime_env_configured{};
    bool at_spi_accessible{};
    bool clipboard_supported{};
};

[[nodiscard]] core::Result<LinuxNativeUiServicesProbeReport> probeLinuxNativeUiServices();

// Linux 클립보드 UTF-8 읽기/쓰기 유틸리티다 (Wayland wl-paste/wl-copy 또는 X11 xclip/xsel).
[[nodiscard]] core::Result<std::string> readLinuxClipboardUtf8();
[[nodiscard]] core::Result<void> writeLinuxClipboardUtf8(std::string_view utf8_text);

} // namespace graphics_ui::platform

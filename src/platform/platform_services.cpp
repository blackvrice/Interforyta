// P1(§9): OS 독립 단일 플랫폼 서비스 팩토리 구현체다.
// 빌드 대상 OS의 네이티브 구현체(Win32 / Linux / macOS)로 자동 위임한다.

#include <graphics-ui/platform/platform_services.hpp>

#if defined(_WIN32)
#include <graphics-ui/platform/win32_native_services.hpp>
#elif defined(__linux__)
#include <graphics-ui/platform/linux_native_services.hpp>
#elif defined(__APPLE__)
#include <graphics-ui/platform/macos_native_services.hpp>
#endif

namespace graphics_ui::platform {

std::shared_ptr<core::PlatformIntegrationBackend> createNativePlatformIntegrationBackend() {
#if defined(_WIN32)
    return createWin32PlatformIntegrationBackend();
#elif defined(__linux__)
    return createLinuxPlatformIntegrationBackend();
#elif defined(__APPLE__)
    return createMacOsPlatformIntegrationBackend();
#else
    return nullptr;
#endif
}

std::shared_ptr<core::NativeFileDialogHost> createNativeFileDialogHost() {
#if defined(_WIN32)
    return createWin32FileDialogHost();
#elif defined(__linux__)
    return createLinuxPortalFileDialogHost();
#elif defined(__APPLE__)
    return createMacOsFileDialogHost();
#else
    return nullptr;
#endif
}

core::Result<std::string> readNativeClipboardUtf8() {
#if defined(_WIN32)
    return readWin32ClipboardUtf8();
#elif defined(__linux__)
    return readLinuxClipboardUtf8();
#elif defined(__APPLE__)
    return readMacOsClipboardUtf8();
#else
    return std::unexpected(core::ErrorCode::evaluation_failed);
#endif
}

core::Result<void> writeNativeClipboardUtf8(std::string_view utf8_text) {
#if defined(_WIN32)
    return writeWin32ClipboardUtf8(utf8_text);
#elif defined(__linux__)
    return writeLinuxClipboardUtf8(utf8_text);
#elif defined(__APPLE__)
    return writeMacOsClipboardUtf8(utf8_text);
#else
    return std::unexpected(core::ErrorCode::evaluation_failed);
#endif
}

} // namespace graphics_ui::platform

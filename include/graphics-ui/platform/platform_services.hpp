#pragma once

#include <graphics-ui/core/native_file_dialog.hpp>
#include <graphics-ui/core/platform_integration.hpp>

#include <memory>
#include <string>
#include <string_view>

namespace graphics_ui::platform {

// P1(§9): 외부 소비자(Genesyra 등)가 OS별 #ifdef 분기 없이 단일 API로
// 현재 운영체제(Windows / Linux / macOS)의 네이티브 백엔드를 획득하는 공통 팩토리다.
[[nodiscard]] std::shared_ptr<core::PlatformIntegrationBackend> createNativePlatformIntegrationBackend();
[[nodiscard]] std::shared_ptr<core::NativeFileDialogHost> createNativeFileDialogHost();
[[nodiscard]] core::Result<std::string> readNativeClipboardUtf8();
[[nodiscard]] core::Result<void> writeNativeClipboardUtf8(std::string_view utf8_text);

} // namespace graphics_ui::platform

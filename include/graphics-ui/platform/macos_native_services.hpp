#pragma once

#include <graphics-ui/core/native_file_dialog.hpp>
#include <graphics-ui/core/platform_integration.hpp>

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace graphics_ui::platform {

// macOS NSOpenPanel / NSSavePanel 기반 네이티브 파일 다이얼로그 호스트를 생성한다.
[[nodiscard]] std::shared_ptr<core::NativeFileDialogHost> createMacOsFileDialogHost();

// 화면에 패널을 띄우지 않고 NSOpenPanel / NSSavePanel 옵션·제목·필터 바인딩을 검증하는 비대화형 프로브다.
struct MacOsFileDialogProbeReport {
    bool spec_valid{};
    bool panel_created{};
    bool title_applied{};
    bool filters_applied{};
    std::uint32_t applied_filter_count{};
};

[[nodiscard]] core::Result<MacOsFileDialogProbeReport> probeMacOsFileDialogConfiguration(
    const core::NativeFileDialogSpec& spec);

// macOS AppKit / CoreText / NSWorkspace / NSUserDefaults 기반 OS 통합 백엔드를 생성한다.
[[nodiscard]] std::shared_ptr<core::PlatformIntegrationBackend> createMacOsPlatformIntegrationBackend();

// CoreText CTLine / CTRun 기반 컬러 이모지 및 복합 텍스트 분석 결과다.
struct MacOsCoreTextEmojiAnalysis {
    std::string font_family;
    bool color_bitmap_supported{};
    std::uint32_t glyph_count{};
    double typographic_width{};
};

[[nodiscard]] core::Result<MacOsCoreTextEmojiAnalysis> analyzeMacOsCoreTextEmojiRun(
    std::string_view emoji_utf8,
    double point_size = 24.0,
    std::string_view font_family = "Apple Color Emoji");

// 숨김 NSWindow 기반 Retina DPI / NSMenu / NSTextInputClient / NSAccessibility / Color·Font Panel 프로브다.
struct MacOsNativeUiServicesProbeReport {
    bool hidden_window_created{};
    double backing_scale_factor{};
    bool native_menu_created{};
    std::uint32_t native_menu_item_count{};
    bool text_input_context_supported{};
    bool accessibility_role_mapped{};
    bool dark_appearance_detected{};
};

[[nodiscard]] core::Result<MacOsNativeUiServicesProbeReport> probeMacOsNativeUiServices();

// macOS NSPasteboard UTF-8 클립보드 읽기/쓰기 유틸리티다.
[[nodiscard]] core::Result<std::string> readMacOsClipboardUtf8();
[[nodiscard]] core::Result<void> writeMacOsClipboardUtf8(std::string_view utf8_text);

} // namespace graphics_ui::platform

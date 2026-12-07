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

// Windows 실제 OS 통합 백엔드(레지스트리 테마/Accent, KnownFolders, Locale, DirectWrite Fonts, ShellExecute)를 생성한다.
[[nodiscard]] std::shared_ptr<core::PlatformIntegrationBackend> createWin32PlatformIntegrationBackend();

} // namespace graphics_ui::platform

#pragma once

#include <graphics-ui/core/core.hpp>
#include <graphics-ui/core/gxml_advanced.hpp>
#include <graphics-ui/core/theme_engine.hpp>
#include <graphics-ui/core/theme_package.hpp>

#include <string>
#include <string_view>

namespace graphics_ui::core {

// GCSS/GXML 단일 원본 테마 리소스 입력 문서다.
struct ThemeResourceDocument {
    ThemePackageManifest manifest;
    std::string display_name;
    std::string design_language;
    ThemeVariant variant{ThemeVariant::dark};
    std::string tokens_gcss;
    std::string controls_gcss;
    std::string templates_gxml;
    std::string license_text{"MIT"};
};

// GCSS/GXML에서 로드된 테마 프로파일 및 컴파일된 컨트롤 규칙/템플릿 결과다.
struct LoadedThemeResource {
    ThemeProfile profile;
    CompiledGxmlPackage compiled_rules;
    bool loaded_from_gcss_gxml{true};
    bool used_safe_fallback{false};
};

// 리소스 누락·손상 시에도 안전하게 부팅되는 C++ 최소 안전 테마(WCAG 대비 보장)를 생성한다.
[[nodiscard]] ThemeProfile makeMinimalSafeFallbackTheme(bool dark = true);

// 기존 ThemeProfile을 GCSS :root 토큰 텍스트로 내보낸다.
[[nodiscard]] std::string exportThemeProfileToTokensGcss(const ThemeProfile& profile);

// 컨트롤별·상태별(:hover/:pressed/:focus-visible/:disabled/:checked) 기본 공통 GCSS 규칙을 반환한다.
[[nodiscard]] std::string defaultCommonControlsGcss();

// GCSS/GXML 단일 원본 테마 로더 및 ThemeManager 연동 브리지다.
class ThemeResourceLoader {
public:
    // 메모리 내 ThemeResourceDocument(tokens.gcss + controls.gcss + templates.gxml)에서 테마를 로드한다.
    [[nodiscard]] static Result<LoadedThemeResource> loadFromDocument(
        const ThemeResourceDocument& doc,
        const ThemeManager& base_manager);

    // 실제 파일시스템 디렉터리(manifest.json, tokens.gcss, controls.gcss, templates.gxml, LICENSE)에서 테마를 로드한다.
    [[nodiscard]] static Result<LoadedThemeResource> loadFromDirectory(
        std::string_view theme_directory,
        const ThemeManager& base_manager);

    // 로드 실패 시 최소 안전 테마로 폴백하여 항상 렌더링 가능한 결과를 반환한다.
    [[nodiscard]] static LoadedThemeResource loadOrFallback(
        const ThemeResourceDocument& doc,
        const ThemeManager& base_manager,
        bool prefer_dark_fallback = true);

    // 로드된 GCSS/GXML 테마를 기존 ThemeManager에 등록한다.
    [[nodiscard]] static Result<void> registerIntoManager(
        ThemeManager& manager,
        const LoadedThemeResource& loaded);
};

} // namespace graphics_ui::core

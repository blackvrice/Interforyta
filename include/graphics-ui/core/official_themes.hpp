#pragma once

#include <graphics-ui/core/core.hpp>
#include <graphics-ui/core/theme_engine.hpp>

#include <vector>

namespace graphics_ui::core {

// 2단계 핵심 디자인 시스템 테마(독립 영감 구현, 외부 OS 컨트롤 비의존) 팩토리다.
[[nodiscard]] ThemeProfile makeMaterial3LightTheme();
[[nodiscard]] ThemeProfile makeMaterial3DarkTheme();
[[nodiscard]] ThemeProfile makeMaterial3DynamicTheme(RenderColor seed_accent, bool dark);

[[nodiscard]] ThemeProfile makeFluent2LightTheme();
[[nodiscard]] ThemeProfile makeFluent2DarkTheme();

[[nodiscard]] ThemeProfile makeMacOsModernLightTheme();
[[nodiscard]] ThemeProfile makeMacOsModernDarkTheme();

[[nodiscard]] ThemeProfile makeAdwaitaLightTheme();
[[nodiscard]] ThemeProfile makeAdwaitaDarkTheme();

[[nodiscard]] ThemeProfile makeBreezeLightTheme();
[[nodiscard]] ThemeProfile makeBreezeDarkTheme();

// 2단계 공식 테마 10종을 벡터로 반환한다.
[[nodiscard]] std::vector<ThemeProfile> stage2OfficialThemes();

// 선택적 배포 원칙에 따라 호출 시점에만 ThemeManager에 2단계 공식 테마 10종을 등록한다.
[[nodiscard]] Result<void> registerStage2OfficialThemes(ThemeManager& manager);

} // namespace graphics_ui::core

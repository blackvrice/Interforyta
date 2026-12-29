#pragma once
// Interforyta (GraphicsUI) v1.4.0: WCAG 2.1 색상 상대 휘도 및 접근성 명암비 검증 유틸리티.

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace graphics_ui {

/// 8-bit sRGB 색상 값.
struct AccessibleRgb {
    std::uint8_t r = 0;
    std::uint8_t g = 0;
    std::uint8_t b = 0;

    friend constexpr bool operator==(const AccessibleRgb&, const AccessibleRgb&) noexcept = default;
};

namespace detail {
[[nodiscard]] inline double srgbChannelToLinear(std::uint8_t c) noexcept {
    const double s = static_cast<double>(c) / 255.0;
    return s <= 0.04045 ? (s / 12.92) : std::pow((s + 0.055) / 1.055, 2.4);
}
} // namespace detail

/// WCAG 2.1 상대 휘도(Relative Luminance, 0.0 ~ 1.0)를 계산한다.
[[nodiscard]] inline double relativeLuminance(AccessibleRgb color) noexcept {
    return 0.2126 * detail::srgbChannelToLinear(color.r)
         + 0.7152 * detail::srgbChannelToLinear(color.g)
         + 0.0722 * detail::srgbChannelToLinear(color.b);
}

/// 두 색상 간 WCAG 2.1 명암비(Contrast Ratio, 1.0 ~ 21.0)를 계산한다.
[[nodiscard]] inline double contrastRatio(AccessibleRgb a, AccessibleRgb b) noexcept {
    const double la = relativeLuminance(a);
    const double lb = relativeLuminance(b);
    const double lighter = std::max(la, lb);
    const double darker = std::min(la, lb);
    return (lighter + 0.05) / (darker + 0.05);
}

/// WCAG 2.1 AA 기준(일반 텍스트 4.5:1, 큰 텍스트 3.0:1) 충족 여부를 검사한다.
[[nodiscard]] inline bool meetsWcagAA(AccessibleRgb fg, AccessibleRgb bg, bool largeText = false) noexcept {
    return contrastRatio(fg, bg) >= (largeText ? 3.0 : 4.5);
}

/// WCAG 2.1 AAA 기준(일반 텍스트 7.0:1, 큰 텍스트 4.5:1) 충족 여부를 검사한다.
[[nodiscard]] inline bool meetsWcagAAA(AccessibleRgb fg, AccessibleRgb bg, bool largeText = false) noexcept {
    return contrastRatio(fg, bg) >= (largeText ? 4.5 : 7.0);
}

/// 주어진 배경색(bg)에 대해 더 높은 명암비를 제공하는 전경색 후보를 선택한다.
[[nodiscard]] inline AccessibleRgb pickAccessibleForeground(
    AccessibleRgb bg,
    AccessibleRgb darkCandidate = {18, 18, 18},
    AccessibleRgb lightCandidate = {245, 245, 245}) noexcept {
    return contrastRatio(darkCandidate, bg) >= contrastRatio(lightCandidate, bg)
               ? darkCandidate
               : lightCandidate;
}

} // namespace graphics_ui

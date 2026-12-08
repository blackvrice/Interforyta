#pragma once

#include <graphics-ui/core/core.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace graphics_ui::core {

// OpenType 표준 100~900 글꼴 굵기 상수다. 임의의 100~900 정수도 직접 지정할 수 있다.
namespace font_weight {
inline constexpr std::uint16_t thin = 100;
inline constexpr std::uint16_t extra_light = 200;
inline constexpr std::uint16_t light = 300;
inline constexpr std::uint16_t regular = 400;
inline constexpr std::uint16_t medium = 500;
inline constexpr std::uint16_t semi_bold = 600;
inline constexpr std::uint16_t bold = 700;
inline constexpr std::uint16_t extra_bold = 800;
inline constexpr std::uint16_t black = 900;
} // namespace font_weight

enum class FontStyle : std::uint8_t {
    normal = 0,
    italic,
    oblique,
};

enum class FontStretch : std::uint8_t {
    ultra_condensed = 1,
    extra_condensed = 2,
    condensed = 3,
    semi_condensed = 4,
    normal = 5,
    semi_expanded = 6,
    expanded = 7,
    extra_expanded = 8,
    ultra_expanded = 9,
};

enum class TextAlignment : std::uint8_t {
    left = 0,
    center,
    right,
    justify,
};

enum class VerticalAlignment : std::uint8_t {
    top = 0,
    center,
    bottom,
};

enum class TextWrapping : std::uint8_t {
    no_wrap = 0,
    wrap,
    word_wrap,
};

enum class TextTrimming : std::uint8_t {
    none = 0,
    clip,
    character_ellipsis,
    word_ellipsis,
};

enum class TextDecoration : std::uint8_t {
    none = 0,
    underline = 1,
    strikethrough = 2,
    underline_strikethrough = 3,
};

enum class FontSmoothing : std::uint8_t {
    default_grayscale = 0, // 투명/임의 GPU 타깃에 적합한 고품질 8비트 Grayscale 안티앨리어싱.
    subpixel_cleartype,    // 불투명 배경 전용 서브픽셀 힌팅 모드.
    aliased,               // 1비트 계단형(레거시 픽셀 오라클 호환용).
};

enum class TextDirectionMode : std::uint8_t {
    auto_detect = 0,
    ltr,
    rtl,
};

// OpenType 기능 태그 (예: "tnum", "liga", "kern", "ss01").
struct FontFeatureSetting {
    std::array<char, 4> tag{'t', 'n', 'u', 'm'};
    std::uint32_t value{1};
    bool operator==(const FontFeatureSetting&) const = default;
};

// 가변 글꼴(Variable Font) 축 설정 (예: "wght", "wdth", "opsz", "slnt").
struct FontVariationAxis {
    std::array<char, 4> tag{'w', 'g', 'h', 't'};
    float value{400.0f};
    bool operator==(const FontVariationAxis&) const = default;
};

// 공통 텍스트 스타일 속성이다. 기본값은 기존 DrawText와 100% 하위 호환된다.
struct TextStyle {
    std::string font_family;                     // 비어 있으면 DrawText::font(FontId) 등록 글꼴 사용.
    std::vector<std::string> fallback_families;  // 글꼴 대체 체인.
    std::uint16_t weight{font_weight::regular};  // 100~900.
    FontStyle style{FontStyle::normal};
    FontStretch stretch{FontStretch::normal};
    double letter_spacing{0.0};                  // 논리적 픽셀 단위 추가 문자 간격.
    double word_spacing{0.0};                    // 논리적 픽셀 단위 추가 단어 간격.
    double line_height{0.0};                     // 0이면 기본 글꼴 메트릭, >0이면 배수(<=4.0) 또는 논리 px(>4.0).
    TextAlignment alignment{TextAlignment::left};
    VerticalAlignment vertical_alignment{VerticalAlignment::top};
    TextWrapping wrapping{TextWrapping::no_wrap};
    TextTrimming trimming{TextTrimming::none};
    TextDecoration decoration{TextDecoration::none};
    FontSmoothing smoothing{FontSmoothing::default_grayscale};
    TextDirectionMode direction{TextDirectionMode::auto_detect};
    bool tabular_numbers{false};                 // OpenType 'tnum' 고정 폭 숫자 활성화.
    std::vector<FontFeatureSetting> features;
    std::vector<FontVariationAxis> variations;
    bool operator==(const TextStyle&) const = default;
};

// 19종 공통 Typography Design Token 역할이다.
enum class TypographyTokenRole : std::uint8_t {
    display_large = 0,
    display_medium,
    display_small,
    headline_large,
    headline_medium,
    headline_small,
    title_large,
    title_medium,
    title_small,
    body_large,
    body_medium,
    body_small,
    label_large,
    label_medium,
    label_small,
    caption,
    code,
    metric_large,
    metric_medium,
};

inline constexpr std::size_t typography_token_count = 19;

// 단일 Typography Token 명세다.
struct TypographyTokenSpec {
    TypographyTokenRole role{TypographyTokenRole::body_medium};
    std::string font_family{"Segoe UI Variable"};
    double font_size{14.0};
    std::uint16_t font_weight{font_weight::regular};
    FontStyle font_style{FontStyle::normal};
    FontStretch font_stretch{FontStretch::normal};
    double line_height{1.4};
    double letter_spacing{0.0};
    bool tabular_numbers{false};
    bool operator==(const TypographyTokenSpec&) const = default;
};

// 19종 Typography Design Token 세트다. 각 테마가 독립적으로 재정의할 수 있다.
struct TypographyScale {
    std::array<TypographyTokenSpec, typography_token_count> tokens;
    bool operator==(const TypographyScale&) const = default;

    [[nodiscard]] const TypographyTokenSpec& token(TypographyTokenRole role) const noexcept {
        return tokens[static_cast<std::size_t>(role)];
    }
    [[nodiscard]] TypographyTokenSpec& token(TypographyTokenRole role) noexcept {
        return tokens[static_cast<std::size_t>(role)];
    }
};

// GraphicsUI Default 19종 Typography Scale을 생성한다.
[[nodiscard]] TypographyScale defaultTypographyScale(
    std::string_view ui_family = "Segoe UI Variable",
    std::string_view mono_family = "Cascadia Code");

// 토큰 이름("MetricLarge", "BodyMedium", "body_medium" 등)을 TypographyTokenRole로 파싱한다.
[[nodiscard]] std::optional<TypographyTokenRole> parseTypographyTokenRole(std::string_view name) noexcept;
[[nodiscard]] std::string_view typographyTokenRoleName(TypographyTokenRole role) noexcept;

// TypographyTokenSpec에서 DrawText::style용 TextStyle을 생성한다.
[[nodiscard]] TextStyle textStyleFromToken(
    const TypographyTokenSpec& spec,
    const std::vector<std::string>& fallback_families = {});

// ---------- 공통 FontManager (OS 독립 글꼴 등록·대체 체인·메모리 TTF/OTF/TTC·진단) ----------

enum class FontResourceFormat : std::uint8_t {
    unknown = 0,
    truetype_ttf,
    opentype_otf,
    truetype_collection_ttc,
};

struct FontFaceDescriptor {
    std::string family;
    std::uint16_t weight{font_weight::regular};
    FontStyle style{FontStyle::normal};
    FontStretch stretch{FontStretch::normal};
    bool is_variable{false};
    std::vector<FontVariationAxis> default_axes;
    bool operator==(const FontFaceDescriptor&) const = default;
};

struct FontUnicodeRangeRule {
    std::uint32_t first_codepoint{};
    std::uint32_t last_codepoint{};
    std::string preferred_family;
    bool operator==(const FontUnicodeRangeRule&) const = default;
};

struct FontManagerStatistics {
    std::size_t registered_families{};
    std::size_t memory_font_faces{};
    std::size_t memory_font_bytes{};
    std::size_t fallback_chain_length{};
    std::uint64_t lookup_hits{};
    std::uint64_t lookup_misses{};
    bool operator==(const FontManagerStatistics&) const = default;
};

// TTF/OTF/TTC 바이너리 헤더 매직을 검증해 포맷을 판별한다.
[[nodiscard]] FontResourceFormat detectFontBinaryFormat(std::span<const std::byte> bytes) noexcept;

// OS 독립 공통 FontManager다. 스레드 안전한 글꼴 등록·메모리 폰트·Fallback Chain·Unicode 범위 선택·진단을 제공한다.
class FontManager {
public:
    [[nodiscard]] static Result<std::unique_ptr<FontManager>> create();

    FontManager(const FontManager&) = delete;
    FontManager& operator=(const FontManager&) = delete;
    ~FontManager() noexcept;

    // 시스템/애플리케이션 글꼴 패밀리 및 페이스 등록 (중복 등록 시 기존 항목 유지).
    [[nodiscard]] Result<void> registerFontFace(FontFaceDescriptor descriptor);

    // 메모리 기반 TTF/OTF/TTC 글꼴 등록 (바이너리 매직 검증 후 복사 보관).
    [[nodiscard]] Result<FontResourceFormat> registerMemoryFont(
        std::string_view family,
        std::span<const std::byte> font_bytes,
        std::uint16_t weight = font_weight::regular,
        FontStyle style = FontStyle::normal);

    // 전역 Fallback Chain 설정 및 조회 (예: {"Inter", "Segoe UI Variable", "Malgun Gothic", "Noto Sans CJK KR"}).
    [[nodiscard]] Result<void> setFallbackChain(std::vector<std::string> families);
    [[nodiscard]] std::vector<std::string> fallbackChain() const;

    // Unicode 코드포인트 범위별 우선 글꼴 규칙 등록 (예: 한글 U+AC00..U+D7AF -> "Pretendard").
    [[nodiscard]] Result<void> addUnicodeRangeRule(FontUnicodeRangeRule rule);

    // 요청된 글꼴 패밀리 목록과 대표 코드포인트를 기준으로 실제 사용 가능한 글꼴 패밀리를 선택한다.
    // 미등록 글꼴은 missingDiagnostics()에 기록하고 Fallback Chain으로 복구한다.
    [[nodiscard]] std::string resolveFontFamily(
        std::span<const std::string> requested_families,
        std::uint32_t sample_codepoint = 0) const;

    [[nodiscard]] std::vector<std::string> registeredFamilies() const;
    [[nodiscard]] bool hasFamily(std::string_view family) const;
    [[nodiscard]] std::vector<std::string> missingFontDiagnostics() const;
    [[nodiscard]] FontManagerStatistics statistics() const;
    void clearCacheAndDiagnostics();

private:
    struct Impl;
    explicit FontManager(std::unique_ptr<Impl> impl) noexcept;
    std::unique_ptr<Impl> impl_;
};

} // namespace graphics_ui::core

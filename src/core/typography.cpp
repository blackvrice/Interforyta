// GraphicsUI Core 공통 Typography Scale(19종 토큰) 및 FontManager 구현체다.

#include <graphics-ui/core/typography.hpp>

#include <algorithm>
#include <cctype>
#include <cstring>
#include <mutex>
#include <unordered_map>
#include <unordered_set>

namespace graphics_ui::core {
namespace {

std::string normalizeTokenKey(std::string_view sv) {
    std::string out;
    out.reserve(sv.size());
    for (char c : sv) {
        if (c == '_' || c == '-' || c == ' ') continue;
        out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
    }
    return out;
}

} // namespace

TypographyScale defaultTypographyScale(std::string_view ui_family, std::string_view mono_family) {
    TypographyScale scale{};
    const std::string ui(ui_family.empty() ? "Segoe UI Variable" : ui_family);
    const std::string mono(mono_family.empty() ? "Cascadia Code" : mono_family);

    auto set = [&](TypographyTokenRole role, const std::string& fam, double size, std::uint16_t weight,
                   double lh, double ls, bool tnum = false) {
        TypographyTokenSpec spec{};
        spec.role = role;
        spec.font_family = fam;
        spec.font_size = size;
        spec.font_weight = weight;
        spec.line_height = lh;
        spec.letter_spacing = ls;
        spec.tabular_numbers = tnum;
        scale.token(role) = std::move(spec);
    };

    set(TypographyTokenRole::display_large,   ui,   48.0, font_weight::semi_bold, 1.15, -0.5);
    set(TypographyTokenRole::display_medium,  ui,   36.0, font_weight::semi_bold, 1.18, -0.3);
    set(TypographyTokenRole::display_small,   ui,   32.0, font_weight::semi_bold, 1.20, -0.2);
    set(TypographyTokenRole::headline_large,  ui,   28.0, font_weight::semi_bold, 1.22, -0.1);
    set(TypographyTokenRole::headline_medium, ui,   24.0, font_weight::semi_bold, 1.25,  0.0);
    set(TypographyTokenRole::headline_small,  ui,   20.0, font_weight::semi_bold, 1.28,  0.0);
    set(TypographyTokenRole::title_large,     ui,   18.0, font_weight::semi_bold, 1.30,  0.0);
    set(TypographyTokenRole::title_medium,    ui,   16.0, font_weight::semi_bold, 1.35,  0.0);
    set(TypographyTokenRole::title_small,     ui,   14.0, font_weight::semi_bold, 1.35,  0.0);
    set(TypographyTokenRole::body_large,      ui,   16.0, font_weight::regular,   1.45,  0.0);
    set(TypographyTokenRole::body_medium,     ui,   14.0, font_weight::regular,   1.45,  0.0);
    set(TypographyTokenRole::body_small,      ui,   12.0, font_weight::regular,   1.40,  0.0);
    set(TypographyTokenRole::label_large,     ui,   14.0, font_weight::medium,    1.30,  0.1);
    set(TypographyTokenRole::label_medium,    ui,   12.0, font_weight::medium,    1.30,  0.1);
    set(TypographyTokenRole::label_small,     ui,   11.0, font_weight::medium,    1.25,  0.15);
    set(TypographyTokenRole::caption,         ui,   12.0, font_weight::regular,   1.35,  0.1);
    set(TypographyTokenRole::code,            mono, 14.0, font_weight::regular,   1.50,  0.0, true);
    set(TypographyTokenRole::metric_large,    ui,   32.0, font_weight::semi_bold, 1.15, -0.2, true);
    set(TypographyTokenRole::metric_medium,   ui,   24.0, font_weight::semi_bold, 1.20, -0.1, true);
    return scale;
}

std::optional<TypographyTokenRole> parseTypographyTokenRole(std::string_view name) noexcept {
    const std::string key = normalizeTokenKey(name);
    if (key == "displaylarge") return TypographyTokenRole::display_large;
    if (key == "displaymedium") return TypographyTokenRole::display_medium;
    if (key == "displaysmall") return TypographyTokenRole::display_small;
    if (key == "headlinelarge") return TypographyTokenRole::headline_large;
    if (key == "headlinemedium") return TypographyTokenRole::headline_medium;
    if (key == "headlinesmall") return TypographyTokenRole::headline_small;
    if (key == "titlelarge") return TypographyTokenRole::title_large;
    if (key == "titlemedium") return TypographyTokenRole::title_medium;
    if (key == "titlesmall") return TypographyTokenRole::title_small;
    if (key == "bodylarge") return TypographyTokenRole::body_large;
    if (key == "bodymedium") return TypographyTokenRole::body_medium;
    if (key == "bodysmall") return TypographyTokenRole::body_small;
    if (key == "labellarge") return TypographyTokenRole::label_large;
    if (key == "labelmedium") return TypographyTokenRole::label_medium;
    if (key == "labelsmall") return TypographyTokenRole::label_small;
    if (key == "caption") return TypographyTokenRole::caption;
    if (key == "code") return TypographyTokenRole::code;
    if (key == "metriclarge") return TypographyTokenRole::metric_large;
    if (key == "metricmedium") return TypographyTokenRole::metric_medium;
    return std::nullopt;
}

std::string_view typographyTokenRoleName(TypographyTokenRole role) noexcept {
    switch (role) {
    case TypographyTokenRole::display_large: return "DisplayLarge";
    case TypographyTokenRole::display_medium: return "DisplayMedium";
    case TypographyTokenRole::display_small: return "DisplaySmall";
    case TypographyTokenRole::headline_large: return "HeadlineLarge";
    case TypographyTokenRole::headline_medium: return "HeadlineMedium";
    case TypographyTokenRole::headline_small: return "HeadlineSmall";
    case TypographyTokenRole::title_large: return "TitleLarge";
    case TypographyTokenRole::title_medium: return "TitleMedium";
    case TypographyTokenRole::title_small: return "TitleSmall";
    case TypographyTokenRole::body_large: return "BodyLarge";
    case TypographyTokenRole::body_medium: return "BodyMedium";
    case TypographyTokenRole::body_small: return "BodySmall";
    case TypographyTokenRole::label_large: return "LabelLarge";
    case TypographyTokenRole::label_medium: return "LabelMedium";
    case TypographyTokenRole::label_small: return "LabelSmall";
    case TypographyTokenRole::caption: return "Caption";
    case TypographyTokenRole::code: return "Code";
    case TypographyTokenRole::metric_large: return "MetricLarge";
    case TypographyTokenRole::metric_medium: return "MetricMedium";
    }
    return "BodyMedium";
}

TextStyle textStyleFromToken(
    const TypographyTokenSpec& spec,
    const std::vector<std::string>& fallback_families) {
    TextStyle st{};
    st.font_family = spec.font_family;
    st.fallback_families = fallback_families;
    st.weight = spec.font_weight;
    st.style = spec.font_style;
    st.stretch = spec.font_stretch;
    st.line_height = spec.line_height;
    st.letter_spacing = spec.letter_spacing;
    st.tabular_numbers = spec.tabular_numbers;
    return st;
}

FontResourceFormat detectFontBinaryFormat(std::span<const std::byte> bytes) noexcept {
    if (bytes.size() < 4) return FontResourceFormat::unknown;
    const auto b0 = static_cast<std::uint8_t>(bytes[0]);
    const auto b1 = static_cast<std::uint8_t>(bytes[1]);
    const auto b2 = static_cast<std::uint8_t>(bytes[2]);
    const auto b3 = static_cast<std::uint8_t>(bytes[3]);
    if (b0 == 0x00 && b1 == 0x01 && b2 == 0x00 && b3 == 0x00) {
        return FontResourceFormat::truetype_ttf;
    }
    if (b0 == 't' && b1 == 'r' && b2 == 'u' && b3 == 'e') {
        return FontResourceFormat::truetype_ttf;
    }
    if (b0 == 'O' && b1 == 'T' && b2 == 'T' && b3 == 'O') {
        return FontResourceFormat::opentype_otf;
    }
    if (b0 == 't' && b1 == 't' && b2 == 'c' && b3 == 'f') {
        return FontResourceFormat::truetype_collection_ttc;
    }
    return FontResourceFormat::unknown;
}

struct FontManager::Impl {
    mutable std::mutex mutex;
    std::unordered_map<std::string, std::vector<FontFaceDescriptor>> families;
    std::vector<std::vector<std::byte>> memory_blobs;
    std::size_t memory_bytes{};
    std::vector<std::string> fallback_chain{
        "Segoe UI Variable", "Inter", "Segoe UI", "Pretendard", "Malgun Gothic", "Noto Sans CJK KR"
    };
    std::vector<FontUnicodeRangeRule> unicode_rules;
    mutable std::unordered_set<std::string> missing_diagnostics;
    mutable std::uint64_t lookup_hits{};
    mutable std::uint64_t lookup_misses{};
};

FontManager::FontManager(std::unique_ptr<Impl> impl) noexcept : impl_(std::move(impl)) {}
FontManager::~FontManager() noexcept = default;

Result<std::unique_ptr<FontManager>> FontManager::create() {
    return std::unique_ptr<FontManager>(new FontManager(std::make_unique<Impl>()));
}

Result<void> FontManager::registerFontFace(FontFaceDescriptor descriptor) {
    if (descriptor.family.empty() || descriptor.weight < 100 || descriptor.weight > 900) {
        return std::unexpected(ErrorCode::invalid_argument);
    }
    std::scoped_lock lock(impl_->mutex);
    auto& faces = impl_->families[descriptor.family];
    for (const auto& existing : faces) {
        if (existing.weight == descriptor.weight &&
            existing.style == descriptor.style &&
            existing.stretch == descriptor.stretch) {
            return {}; // 중복 등록 방지
        }
    }
    faces.push_back(std::move(descriptor));
    return {};
}

Result<FontResourceFormat> FontManager::registerMemoryFont(
    std::string_view family,
    std::span<const std::byte> font_bytes,
    std::uint16_t weight,
    FontStyle style) {
    if (family.empty() || font_bytes.empty() || weight < 100 || weight > 900) {
        return std::unexpected(ErrorCode::invalid_argument);
    }
    const auto fmt = detectFontBinaryFormat(font_bytes);
    if (fmt == FontResourceFormat::unknown) {
        return std::unexpected(ErrorCode::invalid_argument);
    }

    std::scoped_lock lock(impl_->mutex);
    impl_->memory_blobs.emplace_back(font_bytes.begin(), font_bytes.end());
    impl_->memory_bytes += font_bytes.size();

    FontFaceDescriptor desc{};
    desc.family = std::string(family);
    desc.weight = weight;
    desc.style = style;
    auto& faces = impl_->families[desc.family];
    const bool exists = std::any_of(faces.begin(), faces.end(), [&](const FontFaceDescriptor& f) {
        return f.weight == weight && f.style == style && f.stretch == desc.stretch;
    });
    if (!exists) faces.push_back(std::move(desc));
    return fmt;
}

Result<void> FontManager::setFallbackChain(std::vector<std::string> families) {
    for (const auto& f : families) {
        if (f.empty()) return std::unexpected(ErrorCode::invalid_argument);
    }
    std::scoped_lock lock(impl_->mutex);
    impl_->fallback_chain = std::move(families);
    return {};
}

std::vector<std::string> FontManager::fallbackChain() const {
    std::scoped_lock lock(impl_->mutex);
    return impl_->fallback_chain;
}

Result<void> FontManager::addUnicodeRangeRule(FontUnicodeRangeRule rule) {
    if (rule.first_codepoint > rule.last_codepoint || rule.preferred_family.empty()) {
        return std::unexpected(ErrorCode::invalid_argument);
    }
    std::scoped_lock lock(impl_->mutex);
    impl_->unicode_rules.push_back(std::move(rule));
    return {};
}

std::string FontManager::resolveFontFamily(
    std::span<const std::string> requested_families,
    std::uint32_t sample_codepoint) const {
    std::scoped_lock lock(impl_->mutex);

    // 1. 요청된 글꼴 중 미등록 항목 진단 기록 및 직접 일치 탐색
    bool requested_found = false;
    std::string direct_match;
    for (const auto& req : requested_families) {
        if (req.empty()) continue;
        if (impl_->families.contains(req)) {
            if (!requested_found) {
                requested_found = true;
                direct_match = req;
            }
        } else {
            ++impl_->lookup_misses;
            impl_->missing_diagnostics.insert(req);
        }
    }

    // 2. Unicode 범위 우선 규칙 확인 (예: 한글/CJK 코드포인트 전용 글꼴 우선)
    if (sample_codepoint != 0) {
        for (const auto& rule : impl_->unicode_rules) {
            if (sample_codepoint >= rule.first_codepoint && sample_codepoint <= rule.last_codepoint) {
                if (impl_->families.contains(rule.preferred_family)) {
                    ++impl_->lookup_hits;
                    return rule.preferred_family;
                }
            }
        }
    }

    // 3. 요청된 글꼴 직접 일치 반환
    if (requested_found) {
        ++impl_->lookup_hits;
        return direct_match;
    }

    // 4. Fallback Chain 탐색
    for (const auto& fb : impl_->fallback_chain) {
        if (impl_->families.contains(fb)) {
            ++impl_->lookup_hits;
            return fb;
        }
    }

    // 4. 최후 수단: 등록된 첫 패밀리 또는 요청된 첫 패밀리
    if (!impl_->families.empty()) return impl_->families.begin()->first;
    if (!requested_families.empty()) return requested_families.front();
    return "Segoe UI";
}

std::vector<std::string> FontManager::registeredFamilies() const {
    std::scoped_lock lock(impl_->mutex);
    std::vector<std::string> out;
    out.reserve(impl_->families.size());
    for (const auto& [k, _] : impl_->families) out.push_back(k);
    std::sort(out.begin(), out.end());
    return out;
}

bool FontManager::hasFamily(std::string_view family) const {
    std::scoped_lock lock(impl_->mutex);
    return impl_->families.contains(std::string(family));
}

std::vector<std::string> FontManager::missingFontDiagnostics() const {
    std::scoped_lock lock(impl_->mutex);
    std::vector<std::string> out(impl_->missing_diagnostics.begin(), impl_->missing_diagnostics.end());
    std::sort(out.begin(), out.end());
    return out;
}

FontManagerStatistics FontManager::statistics() const {
    std::scoped_lock lock(impl_->mutex);
    FontManagerStatistics st{};
    st.registered_families = impl_->families.size();
    st.memory_font_faces = impl_->memory_blobs.size();
    st.memory_font_bytes = impl_->memory_bytes;
    st.fallback_chain_length = impl_->fallback_chain.size();
    st.lookup_hits = impl_->lookup_hits;
    st.lookup_misses = impl_->lookup_misses;
    return st;
}

void FontManager::clearCacheAndDiagnostics() {
    std::scoped_lock lock(impl_->mutex);
    impl_->missing_diagnostics.clear();
    impl_->lookup_hits = 0;
    impl_->lookup_misses = 0;
}

} // namespace graphics_ui::core

#include <graphics-ui/core/theme_package.hpp>

#include <graphics-ui/core/extended_controls.hpp>

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cstring>
#include <string_view>

namespace graphics_ui::core {
namespace {

constexpr std::uint32_t kThemeAotMagic = 0x54495547u; // "GUIT" little-endian.
constexpr std::uint32_t kThemeAotVersion = 1u;

std::string_view trimWs(std::string_view s) noexcept {
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) s.remove_prefix(1);
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.remove_suffix(1);
    return s;
}

bool parseDouble(std::string_view s, double& out) noexcept {
    s = trimWs(s);
    if (s.ends_with("px") || s.ends_with("pt") || s.ends_with("ms")) {
        s.remove_suffix(2);
    }
    if (s.empty()) return false;
    double v = 0.0;
    const auto [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), v);
    if (ec != std::errc{} || ptr != s.data() + s.size()) return false;
    out = v;
    return true;
}

std::string unquoteToken(std::string_view s) {
    s = trimWs(s);
    if (s.size() >= 2 && ((s.front() == '"' && s.back() == '"') || (s.front() == '\'' && s.back() == '\''))) {
        s = s.substr(1, s.size() - 2);
    }
    return std::string(s);
}

std::uint64_t fnv1a64(std::span<const std::uint8_t> bytes) noexcept {
    std::uint64_t h = 14695981039346656037ull;
    for (const std::uint8_t b : bytes) {
        h ^= b;
        h *= 1099511628211ull;
    }
    return h;
}

template<class T>
void appendPod(std::vector<std::uint8_t>& buf, const T& value) {
    const auto* raw = reinterpret_cast<const std::uint8_t*>(&value);
    buf.insert(buf.end(), raw, raw + sizeof(T));
}

void appendString(std::vector<std::uint8_t>& buf, std::string_view str) {
    const auto len = static_cast<std::uint32_t>(str.size());
    appendPod(buf, len);
    buf.insert(buf.end(), reinterpret_cast<const std::uint8_t*>(str.data()),
               reinterpret_cast<const std::uint8_t*>(str.data()) + str.size());
}

template<class T>
bool readPod(std::span<const std::uint8_t> bytes, std::size_t& offset, T& out) noexcept {
    if (offset + sizeof(T) > bytes.size()) return false;
    std::memcpy(&out, bytes.data() + offset, sizeof(T));
    offset += sizeof(T);
    return true;
}

bool readString(std::span<const std::uint8_t> bytes, std::size_t& offset, std::string& out) {
    std::uint32_t len = 0;
    if (!readPod(bytes, offset, len) || len > 4096u || offset + len > bytes.size()) {
        return false;
    }
    out.assign(reinterpret_cast<const char*>(bytes.data() + offset), len);
    offset += len;
    return true;
}

} // namespace

Result<ThemeProfile> loadThemeFromPackageBundle(
    const ThemePackageBundle& bundle,
    const ThemeManager& base_manager,
    std::uint64_t max_package_bytes) {
    auto valid = validateThemePackageManifest(bundle.manifest, max_package_bytes);
    if (!valid) {
        return std::unexpected(valid.error());
    }
    if (bundle.license_text.empty() || bundle.display_name.empty()) {
        return std::unexpected(ErrorCode::invalid_argument);
    }

    ThemeProfile profile{};
    const std::string base_id = bundle.manifest.parent_theme_id.empty()
        ? (bundle.variant == ThemeVariant::light ? "graphics.modern.light" : "graphics.modern.dark")
        : bundle.manifest.parent_theme_id;
    auto base_res = base_manager.getTheme(base_id);
    if (!base_res) {
        return std::unexpected(base_res.error());
    }
    profile = base_res.value();
    profile.id = bundle.manifest.id;
    profile.display_name = bundle.display_name;
    profile.design_language = bundle.design_language.empty() ? profile.design_language : bundle.design_language;
    profile.parent_theme_id = bundle.manifest.parent_theme_id.empty()
        ? (base_id == profile.id ? std::string{} : base_id)
        : bundle.manifest.parent_theme_id;
    profile.variant = bundle.variant;
    profile.built_in = false;

    // tokens.gcss 내 "--token-name: value;" 선언을 파싱한다.
    std::size_t pos = 0;
    const std::string_view src = bundle.tokens_gcss;
    while (pos < src.size()) {
        const std::size_t tok_start = src.find("--", pos);
        if (tok_start == std::string_view::npos) break;
        const std::size_t colon = src.find(':', tok_start);
        if (colon == std::string_view::npos) break;
        const std::size_t semi = src.find(';', colon);
        if (semi == std::string_view::npos) break;

        const std::string_view key = trimWs(src.substr(tok_start, colon - tok_start));
        const std::string_view val = trimWs(src.substr(colon + 1, semi - colon - 1));
        pos = semi + 1;

        auto applyColor = [&](RenderColor& target) -> Result<void> {
            auto parsed = parseHexColor(val);
            if (!parsed) return std::unexpected(ErrorCode::invalid_argument);
            target = parsed.value();
            return {};
        };

        auto applyDouble = [&](double& target, double min_v, double max_v = 1e9) -> Result<void> {
            double v = 0.0;
            if (!parseDouble(val, v) || v < min_v || v > max_v) return std::unexpected(ErrorCode::invalid_argument);
            target = v;
            return {};
        };

        // 1) 색상 16종.
        if (key == "--color-background") {
            if (auto r = applyColor(profile.colors.background); !r) return std::unexpected(r.error());
        } else if (key == "--color-surface") {
            if (auto r = applyColor(profile.colors.surface); !r) return std::unexpected(r.error());
            profile.surface_material.fallback_color = profile.colors.surface;
        } else if (key == "--color-surface-elevated") {
            if (auto r = applyColor(profile.colors.surface_elevated); !r) return std::unexpected(r.error());
        } else if (key == "--color-surface-variant") {
            if (auto r = applyColor(profile.colors.surface_variant); !r) return std::unexpected(r.error());
        } else if (key == "--color-primary") {
            if (auto r = applyColor(profile.colors.primary); !r) return std::unexpected(r.error());
        } else if (key == "--color-on-primary") {
            if (auto r = applyColor(profile.colors.on_primary); !r) return std::unexpected(r.error());
        } else if (key == "--color-accent") {
            if (auto r = applyColor(profile.colors.accent); !r) return std::unexpected(r.error());
            profile.colors.focus_ring = profile.colors.accent;
        } else if (key == "--color-border") {
            if (auto r = applyColor(profile.colors.border); !r) return std::unexpected(r.error());
        } else if (key == "--color-divider") {
            if (auto r = applyColor(profile.colors.divider); !r) return std::unexpected(r.error());
        } else if (key == "--color-text-primary") {
            if (auto r = applyColor(profile.colors.text_primary); !r) return std::unexpected(r.error());
        } else if (key == "--color-text-secondary") {
            if (auto r = applyColor(profile.colors.text_secondary); !r) return std::unexpected(r.error());
        } else if (key == "--color-text-disabled") {
            if (auto r = applyColor(profile.colors.text_disabled); !r) return std::unexpected(r.error());
        } else if (key == "--color-focus-ring") {
            if (auto r = applyColor(profile.colors.focus_ring); !r) return std::unexpected(r.error());
        } else if (key == "--color-error") {
            if (auto r = applyColor(profile.colors.error); !r) return std::unexpected(r.error());
        } else if (key == "--color-warning") {
            if (auto r = applyColor(profile.colors.warning); !r) return std::unexpected(r.error());
        } else if (key == "--color-success") {
            if (auto r = applyColor(profile.colors.success); !r) return std::unexpected(r.error());
        // 2) 타이포그래피 8종.
        } else if (key == "--font-ui-family") {
            profile.typography.ui_family = unquoteToken(val);
            if (profile.typography.ui_family.empty()) return std::unexpected(ErrorCode::invalid_argument);
        } else if (key == "--font-mono-family") {
            profile.typography.mono_family = unquoteToken(val);
            if (profile.typography.mono_family.empty()) return std::unexpected(ErrorCode::invalid_argument);
        } else if (key == "--font-display-size") {
            if (auto r = applyDouble(profile.typography.display_size, 1.0); !r) return std::unexpected(r.error());
        } else if (key == "--font-heading-size") {
            if (auto r = applyDouble(profile.typography.heading_size, 1.0); !r) return std::unexpected(r.error());
        } else if (key == "--font-body-size") {
            if (auto r = applyDouble(profile.typography.body_size, 1.0); !r) return std::unexpected(r.error());
        } else if (key == "--font-caption-size") {
            if (auto r = applyDouble(profile.typography.caption_size, 1.0); !r) return std::unexpected(r.error());
        } else if (key == "--font-regular-weight") {
            double v = 0.0;
            if (!parseDouble(val, v) || v < 100.0 || v > 900.0) return std::unexpected(ErrorCode::invalid_argument);
            profile.typography.regular_weight = static_cast<std::uint16_t>(v);
        } else if (key == "--font-bold-weight") {
            double v = 0.0;
            if (!parseDouble(val, v) || v < 100.0 || v > 900.0) return std::unexpected(ErrorCode::invalid_argument);
            profile.typography.bold_weight = static_cast<std::uint16_t>(v);
        // 3) 간격 5종.
        } else if (key == "--spacing-unit") {
            if (auto r = applyDouble(profile.spacing.unit, 0.0); !r) return std::unexpected(r.error());
        } else if (key == "--spacing-control-padding-x") {
            if (auto r = applyDouble(profile.spacing.control_padding_x, 0.0); !r) return std::unexpected(r.error());
        } else if (key == "--spacing-control-padding-y") {
            if (auto r = applyDouble(profile.spacing.control_padding_y, 0.0); !r) return std::unexpected(r.error());
        } else if (key == "--spacing-item-gap") {
            if (auto r = applyDouble(profile.spacing.item_gap, 0.0); !r) return std::unexpected(r.error());
        } else if (key == "--spacing-section-gap") {
            if (auto r = applyDouble(profile.spacing.section_gap, 0.0); !r) return std::unexpected(r.error());
        // 4) 형태·반경·테두리·그림자 7종.
        } else if (key == "--shape-style") {
            if (val == "flat") profile.shape.control_style = ControlShapeStyle::flat;
            else if (val == "elevated") profile.shape.control_style = ControlShapeStyle::elevated;
            else if (val == "glossy") profile.shape.control_style = ControlShapeStyle::glossy;
            else if (val == "rounded") profile.shape.control_style = ControlShapeStyle::rounded;
            else if (val == "translucent") profile.shape.control_style = ControlShapeStyle::translucent;
            else if (val == "classic_bevel") profile.shape.control_style = ControlShapeStyle::classic_bevel;
            else return std::unexpected(ErrorCode::invalid_argument);
        } else if (key == "--radius-small") {
            if (auto r = applyDouble(profile.shape.radius_small, 0.0); !r) return std::unexpected(r.error());
        } else if (key == "--radius-medium") {
            if (auto r = applyDouble(profile.shape.radius_medium, 0.0); !r) return std::unexpected(r.error());
        } else if (key == "--radius-large") {
            if (auto r = applyDouble(profile.shape.radius_large, 0.0); !r) return std::unexpected(r.error());
        } else if (key == "--border-width") {
            if (auto r = applyDouble(profile.shape.border_width, 0.0); !r) return std::unexpected(r.error());
        } else if (key == "--focus-ring-width") {
            if (auto r = applyDouble(profile.shape.focus_ring_width, 0.0); !r) return std::unexpected(r.error());
        } else if (key == "--elevation-shadow-radius") {
            if (auto r = applyDouble(profile.shape.elevation_shadow_radius, 0.0); !r) return std::unexpected(r.error());
        // 5) GPU 소재 6종(11종 MaterialKind 전체 지원).
        } else if (key == "--material-kind") {
            if (val == "solid") profile.surface_material.kind = MaterialKind::solid;
            else if (val == "gradient") profile.surface_material.kind = MaterialKind::gradient;
            else if (val == "acrylic" || val == "acrylic_inspired") profile.surface_material.kind = MaterialKind::acrylic_inspired;
            else if (val == "mica" || val == "mica_inspired") profile.surface_material.kind = MaterialKind::mica_inspired;
            else if (val == "frosted_glass") profile.surface_material.kind = MaterialKind::frosted_glass;
            else if (val == "aero_glass") profile.surface_material.kind = MaterialKind::aero_glass;
            else if (val == "liquid_glass" || val == "liquid_glass_inspired") profile.surface_material.kind = MaterialKind::liquid_glass_inspired;
            else if (val == "glossy") profile.surface_material.kind = MaterialKind::glossy;
            else if (val == "metallic") profile.surface_material.kind = MaterialKind::metallic;
            else if (val == "matte") profile.surface_material.kind = MaterialKind::matte;
            else if (val == "transparent") profile.surface_material.kind = MaterialKind::transparent;
            else return std::unexpected(ErrorCode::invalid_argument);
        } else if (key == "--material-blur") {
            if (auto r = applyDouble(profile.surface_material.blur_radius, 0.0); !r) return std::unexpected(r.error());
        } else if (key == "--material-tint-opacity") {
            if (auto r = applyDouble(profile.surface_material.tint_opacity, 0.0, 1.0); !r) return std::unexpected(r.error());
        } else if (key == "--material-noise-opacity") {
            if (auto r = applyDouble(profile.surface_material.noise_opacity, 0.0, 1.0); !r) return std::unexpected(r.error());
        } else if (key == "--material-specular-highlight") {
            if (auto r = applyDouble(profile.surface_material.specular_highlight, 0.0, 1.0); !r) return std::unexpected(r.error());
        } else if (key == "--material-fallback-color") {
            if (auto r = applyColor(profile.surface_material.fallback_color); !r) return std::unexpected(r.error());
        // 6) 모션 4종.
        } else if (key == "--motion-short-ms") {
            double v = 0.0;
            if (!parseDouble(val, v) || v < 0.0) return std::unexpected(ErrorCode::invalid_argument);
            profile.motion.short_ms = static_cast<std::uint32_t>(v);
        } else if (key == "--motion-medium-ms") {
            double v = 0.0;
            if (!parseDouble(val, v) || v < 0.0) return std::unexpected(ErrorCode::invalid_argument);
            profile.motion.medium_ms = static_cast<std::uint32_t>(v);
        } else if (key == "--motion-long-ms") {
            double v = 0.0;
            if (!parseDouble(val, v) || v < 0.0) return std::unexpected(ErrorCode::invalid_argument);
            profile.motion.long_ms = static_cast<std::uint32_t>(v);
        } else if (key == "--motion-reduced") {
            if (val == "true" || val == "1") profile.motion.reduced_motion = true;
            else if (val == "false" || val == "0") profile.motion.reduced_motion = false;
            else return std::unexpected(ErrorCode::invalid_argument);
        }
    }

    return profile;
}

Result<std::vector<std::uint8_t>> compileThemeToBinaryAot(const ThemeProfile& profile) {
    if (profile.id.empty() || profile.display_name.empty()) {
        return std::unexpected(ErrorCode::invalid_argument);
    }

    std::vector<std::uint8_t> payload;
    payload.reserve(512);
    appendString(payload, profile.id);
    appendString(payload, profile.display_name);
    appendString(payload, profile.design_language);
    appendString(payload, profile.parent_theme_id);
    appendPod(payload, profile.variant);
    appendPod(payload, profile.colors);
    appendString(payload, profile.typography.ui_family);
    appendString(payload, profile.typography.mono_family);
    appendPod(payload, profile.typography.display_size);
    appendPod(payload, profile.typography.heading_size);
    appendPod(payload, profile.typography.body_size);
    appendPod(payload, profile.typography.caption_size);
    appendPod(payload, profile.typography.regular_weight);
    appendPod(payload, profile.typography.bold_weight);
    appendPod(payload, profile.spacing);
    appendPod(payload, profile.shape);
    appendPod(payload, profile.surface_material);
    appendPod(payload, profile.motion);
    appendPod(payload, profile.built_in);

    const std::uint64_t checksum = fnv1a64(payload);
    std::vector<std::uint8_t> out;
    out.reserve(16 + payload.size());
    appendPod(out, kThemeAotMagic);
    appendPod(out, kThemeAotVersion);
    appendPod(out, checksum);
    out.insert(out.end(), payload.begin(), payload.end());
    return out;
}

Result<ThemeProfile> loadThemeFromBinaryAot(std::span<const std::uint8_t> aot_bytes) {
    if (aot_bytes.size() < 16) {
        return std::unexpected(ErrorCode::invalid_argument);
    }
    std::size_t off = 0;
    std::uint32_t magic = 0;
    std::uint32_t version = 0;
    std::uint64_t expected_checksum = 0;
    if (!readPod(aot_bytes, off, magic) || !readPod(aot_bytes, off, version) ||
        !readPod(aot_bytes, off, expected_checksum)) {
        return std::unexpected(ErrorCode::invalid_argument);
    }
    if (magic != kThemeAotMagic || version != kThemeAotVersion) {
        return std::unexpected(ErrorCode::invalid_argument);
    }
    const auto payload = aot_bytes.subspan(off);
    if (fnv1a64(payload) != expected_checksum) {
        return std::unexpected(ErrorCode::invalid_argument);
    }

    ThemeProfile p{};
    std::size_t poff = 0;
    if (!readString(payload, poff, p.id) ||
        !readString(payload, poff, p.display_name) ||
        !readString(payload, poff, p.design_language) ||
        !readString(payload, poff, p.parent_theme_id) ||
        !readPod(payload, poff, p.variant) ||
        !readPod(payload, poff, p.colors) ||
        !readString(payload, poff, p.typography.ui_family) ||
        !readString(payload, poff, p.typography.mono_family) ||
        !readPod(payload, poff, p.typography.display_size) ||
        !readPod(payload, poff, p.typography.heading_size) ||
        !readPod(payload, poff, p.typography.body_size) ||
        !readPod(payload, poff, p.typography.caption_size) ||
        !readPod(payload, poff, p.typography.regular_weight) ||
        !readPod(payload, poff, p.typography.bold_weight) ||
        !readPod(payload, poff, p.spacing) ||
        !readPod(payload, poff, p.shape) ||
        !readPod(payload, poff, p.surface_material) ||
        !readPod(payload, poff, p.motion) ||
        !readPod(payload, poff, p.built_in) ||
        poff != payload.size()) {
        return std::unexpected(ErrorCode::invalid_argument);
    }
    return p;
}

} // namespace graphics_ui::core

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
    if (s.ends_with("px") || s.ends_with("pt")) {
        s.remove_suffix(2);
    }
    if (s.empty()) return false;
    double v = 0.0;
    const auto [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), v);
    if (ec != std::errc{} || ptr != s.data() + s.size()) return false;
    out = v;
    return true;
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
    profile.parent_theme_id = base_id;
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

        if (key == "--color-background") {
            if (auto r = applyColor(profile.colors.background); !r) return std::unexpected(r.error());
        } else if (key == "--color-surface") {
            if (auto r = applyColor(profile.colors.surface); !r) return std::unexpected(r.error());
            profile.surface_material.fallback_color = profile.colors.surface;
        } else if (key == "--color-primary") {
            if (auto r = applyColor(profile.colors.primary); !r) return std::unexpected(r.error());
        } else if (key == "--color-on-primary") {
            if (auto r = applyColor(profile.colors.on_primary); !r) return std::unexpected(r.error());
        } else if (key == "--color-accent") {
            if (auto r = applyColor(profile.colors.accent); !r) return std::unexpected(r.error());
            profile.colors.focus_ring = profile.colors.accent;
        } else if (key == "--color-text-primary") {
            if (auto r = applyColor(profile.colors.text_primary); !r) return std::unexpected(r.error());
        } else if (key == "--color-border") {
            if (auto r = applyColor(profile.colors.border); !r) return std::unexpected(r.error());
        } else if (key == "--radius-medium") {
            double v = 0.0;
            if (!parseDouble(val, v) || v < 0.0) return std::unexpected(ErrorCode::invalid_argument);
            profile.shape.radius_medium = v;
        } else if (key == "--font-body-size") {
            double v = 0.0;
            if (!parseDouble(val, v) || v <= 0.0) return std::unexpected(ErrorCode::invalid_argument);
            profile.typography.body_size = v;
        } else if (key == "--material-blur") {
            double v = 0.0;
            if (!parseDouble(val, v) || v < 0.0) return std::unexpected(ErrorCode::invalid_argument);
            profile.surface_material.blur_radius = v;
        } else if (key == "--material-tint-opacity") {
            double v = 0.0;
            if (!parseDouble(val, v) || v < 0.0 || v > 1.0) return std::unexpected(ErrorCode::invalid_argument);
            profile.surface_material.tint_opacity = v;
        } else if (key == "--material-kind") {
            if (val == "solid") profile.surface_material.kind = MaterialKind::solid;
            else if (val == "acrylic") profile.surface_material.kind = MaterialKind::acrylic_inspired;
            else if (val == "mica") profile.surface_material.kind = MaterialKind::mica_inspired;
            else if (val == "frosted_glass") profile.surface_material.kind = MaterialKind::frosted_glass;
            else if (val == "glossy") profile.surface_material.kind = MaterialKind::glossy;
            else return std::unexpected(ErrorCode::invalid_argument);
        } else if (key == "--shape-style") {
            if (val == "flat") profile.shape.control_style = ControlShapeStyle::flat;
            else if (val == "elevated") profile.shape.control_style = ControlShapeStyle::elevated;
            else if (val == "glossy") profile.shape.control_style = ControlShapeStyle::glossy;
            else if (val == "rounded") profile.shape.control_style = ControlShapeStyle::rounded;
            else if (val == "translucent") profile.shape.control_style = ControlShapeStyle::translucent;
            else if (val == "classic_bevel") profile.shape.control_style = ControlShapeStyle::classic_bevel;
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

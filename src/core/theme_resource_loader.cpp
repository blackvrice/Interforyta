#include <graphics-ui/core/theme_resource_loader.hpp>

#include <filesystem>
#include <fstream>
#include <sstream>
#include <system_error>

namespace graphics_ui::core {
namespace {

std::string colorToHex(RenderColor c) {
    static constexpr char kHex[] = "0123456789abcdef";
    std::string out = "#000000";
    out[1] = kHex[(c.red >> 4) & 0xFu];
    out[2] = kHex[c.red & 0xFu];
    out[3] = kHex[(c.green >> 4) & 0xFu];
    out[4] = kHex[c.green & 0xFu];
    out[5] = kHex[(c.blue >> 4) & 0xFu];
    out[6] = kHex[c.blue & 0xFu];
    return out;
}

std::optional<std::string> readFileText(const std::filesystem::path& path) {
    std::ifstream ifs(path, std::ios::binary);
    if (!ifs.is_open()) return std::nullopt;
    std::ostringstream oss;
    oss << ifs.rdbuf();
    return oss.str();
}

// 경량 manifest.json 문자열 필드 추출기(외부 JSON 의존성 없음).
std::string extractJsonString(std::string_view json, std::string_view key) {
    const std::string needle = "\"" + std::string(key) + "\"";
    const auto pos = json.find(needle);
    if (pos == std::string_view::npos) return {};
    const auto colon = json.find(':', pos + needle.size());
    if (colon == std::string_view::npos) return {};
    const auto q1 = json.find('"', colon + 1);
    if (q1 == std::string_view::npos) return {};
    const auto q2 = json.find('"', q1 + 1);
    if (q2 == std::string_view::npos) return {};
    return std::string(json.substr(q1 + 1, q2 - q1 - 1));
}

} // namespace

ThemeProfile makeMinimalSafeFallbackTheme(bool dark) {
    ThemeProfile p{};
    p.id = dark ? "graphics.safe.dark" : "graphics.safe.light";
    p.display_name = dark ? "Graphics Safe Fallback Dark" : "Graphics Safe Fallback Light";
    p.design_language = "GraphicsSafe";
    p.variant = dark ? ThemeVariant::dark : ThemeVariant::light;
    p.built_in = true;
    if (dark) {
        p.colors.background = {16, 18, 22, 255};
        p.colors.surface = {24, 28, 34, 255};
        p.colors.surface_elevated = {34, 40, 50, 255};
        p.colors.surface_variant = {44, 52, 64, 255};
        p.colors.primary = {88, 166, 255, 255};
        p.colors.on_primary = {12, 16, 22, 255};
        p.colors.accent = {88, 166, 255, 255};
        p.colors.border = {74, 84, 102, 255};
        p.colors.divider = {54, 62, 76, 255};
        p.colors.text_primary = {244, 246, 250, 255};
        p.colors.text_secondary = {178, 186, 202, 255};
        p.colors.text_disabled = {112, 120, 134, 255};
        p.colors.focus_ring = {120, 188, 255, 255};
    } else {
        p.colors.background = {248, 249, 251, 255};
        p.colors.surface = {255, 255, 255, 255};
        p.colors.surface_elevated = {242, 244, 248, 255};
        p.colors.surface_variant = {232, 236, 242, 255};
        p.colors.primary = {16, 98, 212, 255};
        p.colors.on_primary = {255, 255, 255, 255};
        p.colors.accent = {16, 98, 212, 255};
        p.colors.border = {188, 196, 208, 255};
        p.colors.divider = {214, 220, 228, 255};
        p.colors.text_primary = {18, 22, 28, 255};
        p.colors.text_secondary = {74, 82, 96, 255};
        p.colors.text_disabled = {138, 146, 160, 255};
        p.colors.focus_ring = {16, 98, 212, 255};
    }
    p.typography = {"Segoe UI", "Cascadia Code", 26.0, 18.0, 14.0, 12.0, 400, 600};
    p.spacing = {4.0, 12.0, 6.0, 8.0, 16.0};
    p.shape = {ControlShapeStyle::flat, 4.0, 6.0, 8.0, 1.0, 2.0, 4.0};
    p.surface_material = {MaterialKind::solid, 0.0, 1.0, 0.0, 0.0, p.colors.surface};
    p.motion = {0, 0, 0, true};
    return p;
}

std::string_view shapeStyleName(ControlShapeStyle s) noexcept {
    switch (s) {
    case ControlShapeStyle::flat: return "flat";
    case ControlShapeStyle::elevated: return "elevated";
    case ControlShapeStyle::glossy: return "glossy";
    case ControlShapeStyle::rounded: return "rounded";
    case ControlShapeStyle::translucent: return "translucent";
    case ControlShapeStyle::classic_bevel: return "classic_bevel";
    }
    return "rounded";
}

std::string_view materialKindName(MaterialKind k) noexcept {
    switch (k) {
    case MaterialKind::solid: return "solid";
    case MaterialKind::gradient: return "gradient";
    case MaterialKind::acrylic_inspired: return "acrylic_inspired";
    case MaterialKind::mica_inspired: return "mica_inspired";
    case MaterialKind::frosted_glass: return "frosted_glass";
    case MaterialKind::aero_glass: return "aero_glass";
    case MaterialKind::liquid_glass_inspired: return "liquid_glass_inspired";
    case MaterialKind::glossy: return "glossy";
    case MaterialKind::metallic: return "metallic";
    case MaterialKind::matte: return "matte";
    case MaterialKind::transparent: return "transparent";
    }
    return "solid";
}

std::string exportThemeProfileToTokensGcss(const ThemeProfile& p) {
    std::ostringstream oss;
    oss << ":root {\n"
        // 1) 색상 16종.
        << "  --color-background: " << colorToHex(p.colors.background) << ";\n"
        << "  --color-surface: " << colorToHex(p.colors.surface) << ";\n"
        << "  --color-surface-elevated: " << colorToHex(p.colors.surface_elevated) << ";\n"
        << "  --color-surface-variant: " << colorToHex(p.colors.surface_variant) << ";\n"
        << "  --color-primary: " << colorToHex(p.colors.primary) << ";\n"
        << "  --color-on-primary: " << colorToHex(p.colors.on_primary) << ";\n"
        << "  --color-accent: " << colorToHex(p.colors.accent) << ";\n"
        << "  --color-border: " << colorToHex(p.colors.border) << ";\n"
        << "  --color-divider: " << colorToHex(p.colors.divider) << ";\n"
        << "  --color-text-primary: " << colorToHex(p.colors.text_primary) << ";\n"
        << "  --color-text-secondary: " << colorToHex(p.colors.text_secondary) << ";\n"
        << "  --color-text-disabled: " << colorToHex(p.colors.text_disabled) << ";\n"
        << "  --color-focus-ring: " << colorToHex(p.colors.focus_ring) << ";\n"
        << "  --color-error: " << colorToHex(p.colors.error) << ";\n"
        << "  --color-warning: " << colorToHex(p.colors.warning) << ";\n"
        << "  --color-success: " << colorToHex(p.colors.success) << ";\n"
        // 2) 타이포그래피 8종.
        << "  --font-ui-family: \"" << p.typography.ui_family << "\";\n"
        << "  --font-mono-family: \"" << p.typography.mono_family << "\";\n"
        << "  --font-display-size: " << p.typography.display_size << "px;\n"
        << "  --font-heading-size: " << p.typography.heading_size << "px;\n"
        << "  --font-body-size: " << p.typography.body_size << "px;\n"
        << "  --font-caption-size: " << p.typography.caption_size << "px;\n"
        << "  --font-regular-weight: " << p.typography.regular_weight << ";\n"
        << "  --font-bold-weight: " << p.typography.bold_weight << ";\n"
        // 3) 간격 5종.
        << "  --spacing-unit: " << p.spacing.unit << "px;\n"
        << "  --spacing-control-padding-x: " << p.spacing.control_padding_x << "px;\n"
        << "  --spacing-control-padding-y: " << p.spacing.control_padding_y << "px;\n"
        << "  --spacing-item-gap: " << p.spacing.item_gap << "px;\n"
        << "  --spacing-section-gap: " << p.spacing.section_gap << "px;\n"
        // 4) 형태·모서리·테두리·그림자 7종.
        << "  --shape-style: " << shapeStyleName(p.shape.control_style) << ";\n"
        << "  --radius-small: " << p.shape.radius_small << "px;\n"
        << "  --radius-medium: " << p.shape.radius_medium << "px;\n"
        << "  --radius-large: " << p.shape.radius_large << "px;\n"
        << "  --border-width: " << p.shape.border_width << "px;\n"
        << "  --focus-ring-width: " << p.shape.focus_ring_width << "px;\n"
        << "  --elevation-shadow-radius: " << p.shape.elevation_shadow_radius << "px;\n"
        // 5) GPU 소재 6종.
        << "  --material-kind: " << materialKindName(p.surface_material.kind) << ";\n"
        << "  --material-blur: " << p.surface_material.blur_radius << "px;\n"
        << "  --material-tint-opacity: " << p.surface_material.tint_opacity << ";\n"
        << "  --material-noise-opacity: " << p.surface_material.noise_opacity << ";\n"
        << "  --material-specular-highlight: " << p.surface_material.specular_highlight << ";\n"
        << "  --material-fallback-color: " << colorToHex(p.surface_material.fallback_color) << ";\n"
        // 6) 모션 4종.
        << "  --motion-short-ms: " << p.motion.short_ms << "ms;\n"
        << "  --motion-medium-ms: " << p.motion.medium_ms << "ms;\n"
        << "  --motion-long-ms: " << p.motion.long_ms << "ms;\n"
        << "  --motion-reduced: " << (p.motion.reduced_motion ? "true" : "false") << ";\n"
        << "}\n";
    return oss.str();
}

std::string defaultCommonControlsGcss() {
    return R"gcss(:root {
    --ctrl-hover-bg: theme(surface_elevated);
    --ctrl-pressed-bg: theme(accent);
}
Window { background: theme(background); color: theme(text_primary); }
Panel { background: theme(surface); color: theme(text_primary); border-width: 1px; }
Button { background: theme(surface_elevated); color: theme(text_primary); border-width: 1px; border-radius: 6px; padding: 8px; }
Button:hover { background: theme(primary); color: theme(text_primary); }
Button:pressed { background: theme(accent); color: theme(background); opacity: 0.9; }
Button:focus-visible { border-width: 2px; }
Button:disabled { background: theme(background); color: theme(text_secondary); opacity: 0.5; }
TextBox { background: theme(surface); color: theme(text_primary); border-width: 1px; border-radius: 4px; }
TextBox:focus-visible { border-width: 2px; }
TextBox:disabled { background: theme(background); opacity: 0.5; }
CheckBox { background: theme(surface); color: theme(text_primary); border-width: 1px; }
CheckBox:checked { background: theme(accent); color: theme(background); }
Slider { background: theme(surface_elevated); color: theme(accent); }
Slider:hover { background: theme(surface); }
ComboBox { background: theme(surface_elevated); color: theme(text_primary); border-width: 1px; }
DataGrid { background: theme(surface); color: theme(text_primary); border-width: 1px; }
TreeView { background: theme(surface); color: theme(text_primary); border-width: 1px; }
Dialog { background: theme(surface_elevated); color: theme(text_primary); border-width: 2px; elevation: 6; }
)gcss";
}

Result<LoadedThemeResource> ThemeResourceLoader::loadFromDocument(
    const ThemeResourceDocument& doc,
    const ThemeManager& base_manager) {

    ThemePackageBundle bundle{};
    bundle.manifest = doc.manifest;
    bundle.display_name = doc.display_name;
    bundle.design_language = doc.design_language;
    bundle.variant = doc.variant;
    bundle.tokens_gcss = doc.tokens_gcss;
    bundle.license_text = doc.license_text;

    auto profile_res = loadThemeFromPackageBundle(bundle, base_manager);
    if (!profile_res) {
        return std::unexpected(profile_res.error());
    }

    // controls.gcss 및 templates.gxml 통합 컴파일 검증.
    const std::string_view gxml_src = doc.templates_gxml.empty() ? std::string_view{"<Panel id=\"__theme_root\"/>"} : std::string_view{doc.templates_gxml};
    auto compiled = parseGxmlGcssRuntime(gxml_src, doc.controls_gcss);
    if (!compiled) {
        return std::unexpected(compiled.error());
    }

    LoadedThemeResource out{};
    out.profile = std::move(*profile_res);
    out.compiled_rules = std::move(*compiled);
    out.loaded_from_gcss_gxml = true;
    out.used_safe_fallback = false;
    return out;
}

Result<LoadedThemeResource> ThemeResourceLoader::loadFromDirectory(
    std::string_view theme_directory,
    const ThemeManager& base_manager) {

    namespace fs = std::filesystem;
    if (theme_directory.empty()) {
        return std::unexpected(ErrorCode::invalid_argument);
    }
    std::error_code ec;
    const fs::path dir(theme_directory);
    if (!fs::exists(dir, ec) || !fs::is_directory(dir, ec)) {
        return std::unexpected(ErrorCode::invalid_argument);
    }

    const auto manifest_txt = readFileText(dir / "manifest.json");
    const auto tokens_txt = readFileText(dir / "tokens.gcss");
    if (!manifest_txt || !tokens_txt) {
        return std::unexpected(ErrorCode::invalid_argument);
    }

    ThemeResourceDocument doc{};
    doc.manifest.id = extractJsonString(*manifest_txt, "id");
    doc.manifest.version = extractJsonString(*manifest_txt, "version");
    doc.manifest.min_graphics_ui_version = extractJsonString(*manifest_txt, "min_graphics_ui_version");
    doc.manifest.license = extractJsonString(*manifest_txt, "license");
    doc.manifest.parent_theme_id = extractJsonString(*manifest_txt, "parent_theme_id");
    if (doc.manifest.version.empty()) doc.manifest.version = "1.0.0";
    if (doc.manifest.min_graphics_ui_version.empty()) doc.manifest.min_graphics_ui_version = "1.0.0";
    if (doc.manifest.license.empty()) doc.manifest.license = "MIT";

    doc.display_name = extractJsonString(*manifest_txt, "display_name");
    if (doc.display_name.empty()) doc.display_name = doc.manifest.id;
    doc.design_language = extractJsonString(*manifest_txt, "design_language");
    const std::string variant_str = extractJsonString(*manifest_txt, "variant");
    if (variant_str == "light") doc.variant = ThemeVariant::light;
    else if (variant_str == "high_contrast_dark") doc.variant = ThemeVariant::high_contrast_dark;
    else if (variant_str == "high_contrast_light") doc.variant = ThemeVariant::high_contrast_light;
    else doc.variant = ThemeVariant::dark;

    doc.tokens_gcss = *tokens_txt;
    doc.manifest.resource_files.push_back("tokens.gcss");
    doc.manifest.total_bytes += doc.tokens_gcss.size();

    if (auto controls_txt = readFileText(dir / "controls.gcss")) {
        doc.controls_gcss = std::move(*controls_txt);
        doc.manifest.resource_files.push_back("controls.gcss");
        doc.manifest.total_bytes += doc.controls_gcss.size();
    }
    if (auto templates_txt = readFileText(dir / "templates.gxml")) {
        doc.templates_gxml = std::move(*templates_txt);
        doc.manifest.resource_files.push_back("templates.gxml");
        doc.manifest.total_bytes += doc.templates_gxml.size();
    }
    if (auto lic_txt = readFileText(dir / "LICENSE")) {
        doc.license_text = std::move(*lic_txt);
        doc.manifest.total_bytes += doc.license_text.size();
    }
    return loadFromDocument(doc, base_manager);
}

LoadedThemeResource ThemeResourceLoader::loadOrFallback(
    const ThemeResourceDocument& doc,
    const ThemeManager& base_manager,
    bool prefer_dark_fallback) {
    if (auto loaded = loadFromDocument(doc, base_manager)) {
        return std::move(*loaded);
    }
    LoadedThemeResource fb{};
    fb.profile = makeMinimalSafeFallbackTheme(prefer_dark_fallback);
    fb.loaded_from_gcss_gxml = false;
    fb.used_safe_fallback = true;
    return fb;
}

Result<void> ThemeResourceLoader::registerIntoManager(
    ThemeManager& manager,
    const LoadedThemeResource& loaded) {
    return manager.registerTheme(loaded.profile);
}

} // namespace graphics_ui::core

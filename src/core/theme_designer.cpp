#include <graphics-ui/core/theme_designer.hpp>

#include <graphics-ui/core/extended_controls.hpp>

#include <cmath>
#include <iomanip>
#include <sstream>
#include <utility>

namespace graphics_ui::core {
namespace {

const char* materialKindToken(MaterialKind kind) noexcept {
    switch (kind) {
    case MaterialKind::acrylic_inspired: return "acrylic";
    case MaterialKind::mica_inspired: return "mica";
    case MaterialKind::frosted_glass: return "frosted_glass";
    case MaterialKind::glossy: return "glossy";
    default: return "solid";
    }
}

const char* shapeStyleToken(ControlShapeStyle style) noexcept {
    switch (style) {
    case ControlShapeStyle::flat: return "flat";
    case ControlShapeStyle::elevated: return "elevated";
    case ControlShapeStyle::glossy: return "glossy";
    case ControlShapeStyle::rounded: return "rounded";
    case ControlShapeStyle::translucent: return "translucent";
    case ControlShapeStyle::classic_bevel: return "classic_bevel";
    default: return "rounded";
    }
}

} // namespace

struct ThemeDesignerSession::Impl {
    ThemeProfile current;
    std::vector<ThemeProfile> undo_stack;
    std::vector<ThemeProfile> redo_stack;
    std::uint64_t revision{1};

    void commitChange(ThemeProfile next) {
        undo_stack.push_back(current);
        if (undo_stack.size() > 128) {
            undo_stack.erase(undo_stack.begin());
        }
        redo_stack.clear();
        current = std::move(next);
        ++revision;
    }
};

ThemeDesignerSession::ThemeDesignerSession(std::unique_ptr<Impl> impl) noexcept : impl_(std::move(impl)) {}
ThemeDesignerSession::~ThemeDesignerSession() noexcept = default;

Result<std::unique_ptr<ThemeDesignerSession>> ThemeDesignerSession::createFromClone(
    const ThemeManager& manager,
    std::string_view source_theme_id,
    std::string new_theme_id,
    std::string new_display_name) {
    if (new_theme_id.empty() || new_display_name.empty()) {
        return std::unexpected(ErrorCode::invalid_argument);
    }
    auto src = manager.getTheme(source_theme_id);
    if (!src) {
        return std::unexpected(src.error());
    }
    auto impl = std::make_unique<Impl>();
    impl->current = src.value();
    impl->current.id = std::move(new_theme_id);
    impl->current.display_name = std::move(new_display_name);
    impl->current.parent_theme_id = std::string(source_theme_id);
    impl->current.built_in = false;
    return std::unique_ptr<ThemeDesignerSession>(new ThemeDesignerSession(std::move(impl)));
}

std::uint64_t ThemeDesignerSession::revision() const noexcept { return impl_->revision; }
const ThemeProfile& ThemeDesignerSession::currentProfile() const noexcept { return impl_->current; }

ThemeCompositionAudit ThemeDesignerSession::accessibilityPreview() const {
    return auditThemeComposition(impl_->current);
}

Result<void> ThemeDesignerSession::setColorSlot(ThemeColorSlot slot, RenderColor color) {
    ThemeProfile next = impl_->current;
    switch (slot) {
    case ThemeColorSlot::background: next.colors.background = color; break;
    case ThemeColorSlot::surface:
        next.colors.surface = color;
        next.surface_material.fallback_color = color;
        break;
    case ThemeColorSlot::primary: next.colors.primary = color; break;
    case ThemeColorSlot::on_primary: next.colors.on_primary = color; break;
    case ThemeColorSlot::accent:
        next.colors.accent = color;
        next.colors.focus_ring = color;
        break;
    case ThemeColorSlot::text_primary: next.colors.text_primary = color; break;
    case ThemeColorSlot::border: next.colors.border = color; break;
    }
    impl_->commitChange(std::move(next));
    return {};
}

Result<void> ThemeDesignerSession::setTypography(ThemeTypography typography) {
    if (typography.ui_family.empty() || !std::isfinite(typography.body_size) || typography.body_size <= 0.0) {
        return std::unexpected(ErrorCode::invalid_argument);
    }
    ThemeProfile next = impl_->current;
    next.typography = std::move(typography);
    impl_->commitChange(std::move(next));
    return {};
}

Result<void> ThemeDesignerSession::setShape(ThemeShape shape) {
    if (!std::isfinite(shape.radius_medium) || shape.radius_medium < 0.0 ||
        !std::isfinite(shape.border_width) || shape.border_width < 0.0) {
        return std::unexpected(ErrorCode::invalid_argument);
    }
    ThemeProfile next = impl_->current;
    next.shape = shape;
    impl_->commitChange(std::move(next));
    return {};
}

Result<void> ThemeDesignerSession::setMaterial(ThemeMaterialSpec material) {
    if (!std::isfinite(material.blur_radius) || material.blur_radius < 0.0 ||
        !std::isfinite(material.tint_opacity) || material.tint_opacity < 0.0 || material.tint_opacity > 1.0) {
        return std::unexpected(ErrorCode::invalid_argument);
    }
    ThemeProfile next = impl_->current;
    next.surface_material = material;
    impl_->commitChange(std::move(next));
    return {};
}

Result<void> ThemeDesignerSession::setMotion(ThemeMotionSpec motion) {
    ThemeProfile next = impl_->current;
    next.motion = motion;
    impl_->commitChange(std::move(next));
    return {};
}

bool ThemeDesignerSession::canUndo() const noexcept { return !impl_->undo_stack.empty(); }
bool ThemeDesignerSession::canRedo() const noexcept { return !impl_->redo_stack.empty(); }

Result<void> ThemeDesignerSession::undo() {
    if (impl_->undo_stack.empty()) {
        return std::unexpected(ErrorCode::invalid_argument);
    }
    impl_->redo_stack.push_back(impl_->current);
    impl_->current = std::move(impl_->undo_stack.back());
    impl_->undo_stack.pop_back();
    ++impl_->revision;
    return {};
}

Result<void> ThemeDesignerSession::redo() {
    if (impl_->redo_stack.empty()) {
        return std::unexpected(ErrorCode::invalid_argument);
    }
    impl_->undo_stack.push_back(impl_->current);
    impl_->current = std::move(impl_->redo_stack.back());
    impl_->redo_stack.pop_back();
    ++impl_->revision;
    return {};
}

std::string ThemeDesignerSession::exportTokensGcss() const {
    const auto& p = impl_->current;
    std::ostringstream oss;
    oss << std::fixed << std::setprecision(2)
        << ":root {\n"
        << "  --color-background: " << formatHexColor(p.colors.background) << ";\n"
        << "  --color-surface: " << formatHexColor(p.colors.surface) << ";\n"
        << "  --color-primary: " << formatHexColor(p.colors.primary) << ";\n"
        << "  --color-on-primary: " << formatHexColor(p.colors.on_primary) << ";\n"
        << "  --color-accent: " << formatHexColor(p.colors.accent) << ";\n"
        << "  --color-text-primary: " << formatHexColor(p.colors.text_primary) << ";\n"
        << "  --color-border: " << formatHexColor(p.colors.border) << ";\n"
        << "  --radius-medium: " << p.shape.radius_medium << "px;\n"
        << "  --font-body-size: " << p.typography.body_size << "pt;\n"
        << "  --material-kind: " << materialKindToken(p.surface_material.kind) << ";\n"
        << "  --material-blur: " << p.surface_material.blur_radius << ";\n"
        << "  --material-tint-opacity: " << p.surface_material.tint_opacity << ";\n"
        << "  --shape-style: " << shapeStyleToken(p.shape.control_style) << ";\n"
        << "}\n";
    return oss.str();
}

Result<void> ThemeDesignerSession::applyTokensGcss(std::string_view gcss_source, const ThemeManager& base_manager) {
    ThemePackageBundle probe{};
    probe.manifest = ThemePackageManifest{
        impl_->current.id, "1.0.0", "1.0.0", "MIT", impl_->current.parent_theme_id,
        {"tokens.gcss"}, static_cast<std::uint64_t>(gcss_source.size()), false};
    probe.display_name = impl_->current.display_name;
    probe.design_language = impl_->current.design_language;
    probe.variant = impl_->current.variant;
    probe.tokens_gcss = std::string(gcss_source);
    probe.license_text = "Designer Live Session";

    // 사전 파싱 검증이 실패하면 직전 정상 상태와 리비전을 전혀 건드리지 않고 오류를 반환한다.
    auto parsed = loadThemeFromPackageBundle(probe, base_manager);
    if (!parsed) {
        return std::unexpected(parsed.error());
    }
    impl_->commitChange(std::move(parsed.value()));
    return {};
}

Result<ThemePackageBundle> ThemeDesignerSession::buildPackageBundle(
    std::string version,
    std::string license_spdx,
    std::string license_text) const {
    if (version.empty() || license_spdx.empty() || license_text.empty()) {
        return std::unexpected(ErrorCode::invalid_argument);
    }
    ThemePackageBundle bundle{};
    bundle.tokens_gcss = exportTokensGcss();
    bundle.display_name = impl_->current.display_name;
    bundle.design_language = impl_->current.design_language;
    bundle.variant = impl_->current.variant;
    bundle.license_text = std::move(license_text);
    bundle.manifest = ThemePackageManifest{
        impl_->current.id,
        std::move(version),
        "1.0.0",
        std::move(license_spdx),
        impl_->current.parent_theme_id,
        {"tokens.gcss", "LICENSE"},
        static_cast<std::uint64_t>(bundle.tokens_gcss.size() + bundle.license_text.size()),
        false,
    };
    return bundle;
}

Result<std::vector<std::uint8_t>> ThemeDesignerSession::buildBinaryAot() const {
    return compileThemeToBinaryAot(impl_->current);
}

} // namespace graphics_ui::core

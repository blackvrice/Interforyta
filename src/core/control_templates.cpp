#include <graphics-ui/core/control_templates.hpp>

#include <algorithm>
#include <cmath>
#include <utility>

namespace graphics_ui::core {
namespace {

RenderColor adjustBrightness(RenderColor c, int delta) noexcept {
    auto clampByte = [delta](std::uint8_t v) noexcept -> std::uint8_t {
        return static_cast<std::uint8_t>(std::clamp(static_cast<int>(v) + delta, 0, 255));
    };
    return RenderColor{clampByte(c.red), clampByte(c.green), clampByte(c.blue), c.alpha};
}

// 스캔라인 기반 둥근 사각형 채움(DisplayList FillRect 호환).
void pushRoundedFillRect(std::vector<DrawCommand>& draws, LayoutRect r, double radius, RenderColor color) {
    if (r.width <= 0.0 || r.height <= 0.0) return;
    const double rad = std::clamp(radius, 0.0, std::min(r.width, r.height) * 0.5);
    if (rad < 1.0) {
        draws.push_back(FillRect{r, color});
        return;
    }
    const int ir = static_cast<int>(std::ceil(rad));
    const double mid_h = r.height - static_cast<double>(ir) * 2.0;
    if (mid_h > 0.0) {
        draws.push_back(FillRect{LayoutRect{r.x, r.y + static_cast<double>(ir), r.width, mid_h}, color});
    }
    for (int i = 0; i < ir; ++i) {
        const double dy = rad - (static_cast<double>(i) + 0.5);
        const double dx = std::sqrt(std::max(0.0, rad * rad - dy * dy));
        const double inset = std::max(0.0, rad - dx);
        const double span = r.width - inset * 2.0;
        if (span <= 0.0) continue;
        // 상단 스트립
        draws.push_back(FillRect{LayoutRect{r.x + inset, r.y + static_cast<double>(i), span, 1.0}, color});
        // 하단 스트립
        draws.push_back(FillRect{
            LayoutRect{r.x + inset, r.y + r.height - static_cast<double>(i) - 1.0, span, 1.0}, color});
    }
}

// 스캔라인 기반 둥근 사각형 테두리(DisplayList FillRect 호환).
void pushRoundedBorder(std::vector<DrawCommand>& draws, LayoutRect r, double radius, double bw, RenderColor color) {
    if (r.width <= 0.0 || r.height <= 0.0 || bw <= 0.0) return;
    const double rad = std::clamp(radius, 0.0, std::min(r.width, r.height) * 0.5);
    if (rad < 1.0) {
        draws.push_back(FillRect{LayoutRect{r.x, r.y, r.width, bw}, color});
        draws.push_back(FillRect{LayoutRect{r.x, r.y + r.height - bw, r.width, bw}, color});
        draws.push_back(FillRect{LayoutRect{r.x, r.y, bw, r.height}, color});
        draws.push_back(FillRect{LayoutRect{r.x + r.width - bw, r.y, bw, r.height}, color});
        return;
    }
    const int ir = static_cast<int>(std::ceil(rad));
    // 상/하 직선 변
    const double straight_w = std::max(0.0, r.width - rad * 2.0);
    if (straight_w > 0.0) {
        draws.push_back(FillRect{LayoutRect{r.x + rad, r.y, straight_w, bw}, color});
        draws.push_back(FillRect{LayoutRect{r.x + rad, r.y + r.height - bw, straight_w, bw}, color});
    }
    // 좌/우 직선 변
    const double straight_h = std::max(0.0, r.height - static_cast<double>(ir) * 2.0);
    if (straight_h > 0.0) {
        draws.push_back(FillRect{LayoutRect{r.x, r.y + static_cast<double>(ir), bw, straight_h}, color});
        draws.push_back(FillRect{LayoutRect{r.x + r.width - bw, r.y + static_cast<double>(ir), bw, straight_h}, color});
    }
    // 4개 모서리 호 스트립
    for (int i = 0; i < ir; ++i) {
        const double dy = rad - (static_cast<double>(i) + 0.5);
        const double dx = std::sqrt(std::max(0.0, rad * rad - dy * dy));
        const double inset = std::max(0.0, rad - dx);
        const double seg_w = std::max(bw, 1.5);
        const double top_y = r.y + static_cast<double>(i);
        const double bot_y = r.y + r.height - static_cast<double>(i) - 1.0;
        draws.push_back(FillRect{LayoutRect{r.x + inset, top_y, seg_w, 1.0}, color});
        draws.push_back(FillRect{LayoutRect{r.x + r.width - inset - seg_w, top_y, seg_w, 1.0}, color});
        draws.push_back(FillRect{LayoutRect{r.x + inset, bot_y, seg_w, 1.0}, color});
        draws.push_back(FillRect{LayoutRect{r.x + r.width - inset - seg_w, bot_y, seg_w, 1.0}, color});
    }
}

ThemeIconPack makeDefaultIconPack() {
    ThemeIconPack pack{};
    pack.id = "graphics.icons.default";
    pack.display_name = "GraphicsUI Default Icons";
    pack.stroke_width = 1.5;
    pack.glyphs = {
        {"check", "v"},
        {"close", "x"},
        {"chevron_down", "v"},
        {"search", "?"},
        {"folder", "[]"},
        {"file", "="},
        {"warning", "!"},
        {"error", "X"},
    };
    return pack;
}

std::string lookupIcon(const ThemeIconPack& icons, const std::string& key) {
    if (key.empty()) return {};
    auto it = icons.glyphs.find(key);
    return (it != icons.glyphs.end()) ? it->second : key;
}

std::vector<DrawCommand> renderDefaultControl(
    const ThemeProfile& profile,
    const ThemeIconPack& icons,
    const ControlTemplateRenderContext& ctx,
    ThemeDensity density,
    EffectQuality quality) {
    std::vector<DrawCommand> draws;
    const auto vis = resolveControlVisual(profile, ctx.state, density);
    const auto mat = resolveEffectiveMaterial(profile.surface_material, quality);
    const bool allow_effects = (quality != EffectQuality::disabled);
    const LayoutRect& r = ctx.bounds;

    const double effective_radius = (profile.shape.control_style == ControlShapeStyle::flat ||
                                     profile.shape.control_style == ControlShapeStyle::classic_bevel)
                                        ? 0.0
                                        : vis.corner_radius;

    // 1) Elevated / Glossy / ClassicBevel / Translucent / Rounded / Flat 스타일별 배경·입체 효과 분기.
    if (profile.shape.control_style == ControlShapeStyle::elevated && allow_effects &&
        profile.shape.elevation_shadow_radius > 0.0) {
        draws.push_back(DropShadow{
            LayoutRect{r.x + 1.0, r.y + 3.0, r.width, r.height},
            RenderColor{0, 0, 0, 96},
            profile.shape.elevation_shadow_radius,
        });
    }

    if (profile.shape.control_style == ControlShapeStyle::glossy && allow_effects) {
        pushRoundedFillRect(draws, r, effective_radius, vis.background);
        const double inset_x = std::min(r.width * 0.25, std::max(2.0, effective_radius * 0.6));
        const double gloss_h = std::max(1.0, r.height * 0.44);
        // 상단 유리 광택 하이라이트 스트립.
        draws.push_back(FillRect{
            LayoutRect{r.x + inset_x, r.y + 1.0, std::max(0.0, r.width - inset_x * 2.0), gloss_h},
            RenderColor{255, 255, 255, 72},
        });
        // 하단 미세 반사 스트립.
        draws.push_back(FillRect{
            LayoutRect{r.x + inset_x, r.y + r.height - 3.0, std::max(0.0, r.width - inset_x * 2.0), 2.0},
            adjustBrightness(vis.background, -24),
        });
    } else if (profile.shape.control_style == ControlShapeStyle::translucent && allow_effects &&
               mat.kind != MaterialKind::solid) {
        RenderColor trans = vis.background;
        trans.alpha = static_cast<std::uint8_t>(std::lround(std::clamp(mat.tint_opacity, 0.35, 0.92) * 255.0));
        pushRoundedFillRect(draws, r, effective_radius, trans);
        // 상단 유리 림 하이라이트.
        const double inset_x = std::min(r.width * 0.25, std::max(2.0, effective_radius * 0.7));
        draws.push_back(FillRect{
            LayoutRect{r.x + inset_x, r.y + 1.0, std::max(0.0, r.width - inset_x * 2.0), 1.0},
            RenderColor{255, 255, 255, 58},
        });
    } else {
        pushRoundedFillRect(draws, r, effective_radius, vis.background);
    }

    // 2) 테두리 표현: Classic Bevel은 이중 3D 입체 테두리(눌림 시 반전), 나머지는 둥근/직각 테두리.
    if (profile.shape.control_style == ControlShapeStyle::classic_bevel) {
        const bool sunken = (ctx.state == ThemeControlState::pressed || ctx.state == ThemeControlState::checked);
        const RenderColor outer_tl = adjustBrightness(vis.background, sunken ? -70 : +65);
        const RenderColor outer_br = adjustBrightness(vis.background, sunken ? +65 : -70);
        const RenderColor inner_tl = adjustBrightness(vis.background, sunken ? -35 : +30);
        const RenderColor inner_br = adjustBrightness(vis.background, sunken ? +30 : -35);
        draws.push_back(FillRect{LayoutRect{r.x, r.y, r.width, 1.0}, outer_tl});
        draws.push_back(FillRect{LayoutRect{r.x, r.y, 1.0, r.height}, outer_tl});
        draws.push_back(FillRect{LayoutRect{r.x, r.y + r.height - 1.0, r.width, 1.0}, outer_br});
        draws.push_back(FillRect{LayoutRect{r.x + r.width - 1.0, r.y, 1.0, r.height}, outer_br});
        if (r.width > 4.0 && r.height > 4.0) {
            draws.push_back(FillRect{LayoutRect{r.x + 1.0, r.y + 1.0, r.width - 2.0, 1.0}, inner_tl});
            draws.push_back(FillRect{LayoutRect{r.x + 1.0, r.y + 1.0, 1.0, r.height - 2.0}, inner_tl});
            draws.push_back(FillRect{LayoutRect{r.x + 1.0, r.y + r.height - 2.0, r.width - 2.0, 1.0}, inner_br});
            draws.push_back(FillRect{LayoutRect{r.x + r.width - 2.0, r.y + 1.0, 1.0, r.height - 2.0}, inner_br});
        }
    } else if (vis.border_width > 0.0) {
        pushRoundedBorder(draws, r, effective_radius, vis.border_width, vis.border);
    }

    // 3) 컨트롤 역할별 내부 요소 렌더링.
    auto resolveTemplateTypography = [&](TypographyTokenRole default_role,
                                         double& out_font_size,
                                         TextStyle& out_style) {
        const auto token = profile.typography.resolveToken(default_role);
        out_font_size = ctx.font_size.value_or(token.font_size);
        out_style = ctx.text_style.value_or(textStyleFromToken(
            token, profile.typography.fallback_families));
        if (out_style.font_family.empty()) {
            out_style.font_family = profile.typography.ui_family;
        }
        if (out_style.fallback_families.empty()) {
            out_style.fallback_families = profile.typography.fallback_families;
        }
    };

    if (ctx.kind == TemplateControlKind::progress_bar) {
        const double clamped = std::clamp(ctx.progress_ratio, 0.0, 1.0);
        draws.push_back(FillRect{
            LayoutRect{r.x + 2.0, r.y + 2.0, std::max(0.0, (r.width - 4.0) * clamped), std::max(0.0, r.height - 4.0)},
            profile.colors.primary,
        });
    } else if (ctx.kind == TemplateControlKind::check_box) {
        const double box_s = std::min(18.0, std::max(10.0, r.height - 6.0));
        const LayoutRect box_rect{r.x + 4.0, r.y + (r.height - box_s) * 0.5, box_s, box_s};
        draws.push_back(FillRect{box_rect, ctx.checked ? profile.colors.primary : profile.colors.surface_variant});
        if (ctx.checked) {
            const auto cap_tok = profile.typography.resolveToken(TypographyTokenRole::caption);
            TextStyle check_style = textStyleFromToken(
                cap_tok, profile.typography.fallback_families);
            check_style.alignment = TextAlignment::center;
            check_style.vertical_alignment = VerticalAlignment::center;
            draws.push_back(DrawText{
                box_rect, ctx.font, profile.typography.caption_size, lookupIcon(icons, "check"),
                profile.colors.on_primary, std::move(check_style)});
        }
        if (!ctx.label.empty()) {
            double label_size = profile.typography.body_size;
            TextStyle label_style{};
            resolveTemplateTypography(TypographyTokenRole::body_medium, label_size, label_style);
            label_style.vertical_alignment = VerticalAlignment::center;
            draws.push_back(DrawText{
                LayoutRect{box_rect.x + box_s + 8.0, r.y + 2.0, std::max(1.0, r.width - box_s - 16.0), r.height - 4.0},
                ctx.font, label_size, ctx.label, vis.foreground, std::move(label_style)});
        }
    } else {
        std::string composed_text;
        const std::string icon_str = lookupIcon(icons, ctx.icon_key);
        if (!icon_str.empty()) {
            composed_text.append(icon_str);
            if (!ctx.label.empty()) composed_text.push_back(' ');
        }
        composed_text.append(ctx.label);
        if (!composed_text.empty()) {
            TypographyTokenRole default_role = TypographyTokenRole::body_medium;
            if (ctx.kind == TemplateControlKind::button ||
                ctx.kind == TemplateControlKind::menu_item ||
                ctx.kind == TemplateControlKind::tab_item) {
                default_role = TypographyTokenRole::label_large;
            } else if (ctx.kind == TemplateControlKind::card_panel ||
                       ctx.kind == TemplateControlKind::dialog_surface) {
                default_role = TypographyTokenRole::title_medium;
            }
            double text_size = profile.typography.body_size;
            TextStyle text_style{};
            resolveTemplateTypography(default_role, text_size, text_style);
            draws.push_back(DrawText{
                LayoutRect{r.x + 8.0, r.y + 4.0, std::max(1.0, r.width - 16.0), std::max(1.0, r.height - 8.0)},
                ctx.font,
                text_size,
                std::move(composed_text),
                vis.foreground,
                std::move(text_style),
            });
        }
    }

    return draws;
}

} // namespace

ThemeCompositionAudit auditThemeComposition(const ThemeProfile& profile) {
    ThemeCompositionAudit audit{};
    audit.text_on_background_contrast = computeContrastRatio(profile.colors.text_primary, profile.colors.background);
    audit.text_on_surface_contrast = computeContrastRatio(profile.colors.text_primary, profile.colors.surface);
    audit.primary_button_contrast = computeContrastRatio(profile.colors.on_primary, profile.colors.primary);

    audit.meets_wcag_aa = (audit.text_on_background_contrast >= 4.5 &&
                           audit.text_on_surface_contrast >= 4.5 &&
                           audit.primary_button_contrast >= 3.0);
    audit.meets_wcag_aaa = (audit.text_on_background_contrast >= 7.0 &&
                            audit.text_on_surface_contrast >= 7.0 &&
                            audit.primary_button_contrast >= 4.5);

    if (audit.text_on_background_contrast < 4.5) {
        audit.warnings.push_back("text_primary on background contrast below WCAG AA (4.5:1)");
    }
    if (audit.text_on_surface_contrast < 4.5) {
        audit.warnings.push_back("text_primary on surface contrast below WCAG AA (4.5:1)");
    }
    if (audit.primary_button_contrast < 3.0) {
        audit.warnings.push_back("on_primary on primary contrast below minimum UI threshold (3.0:1)");
    }
    audit.compatible = audit.meets_wcag_aa;
    return audit;
}

Result<ThemeProfile> composeThemeProfile(
    const ThemeManager& manager,
    const ThemeCompositionSpec& spec) {
    if (spec.composed_id.empty()) {
        return std::unexpected(ErrorCode::invalid_argument);
    }
    auto shape_res = manager.getTheme(spec.shape_and_template_theme_id);
    if (!shape_res) return std::unexpected(shape_res.error());
    auto color_res = manager.getTheme(spec.color_scheme_theme_id);
    if (!color_res) return std::unexpected(color_res.error());

    ThemeProfile composed = shape_res.value();
    composed.id = spec.composed_id;
    composed.display_name = spec.composed_id;
    composed.built_in = false;
    composed.parent_theme_id = spec.shape_and_template_theme_id;
    composed.colors = color_res.value().colors;
    composed.variant = color_res.value().variant;
    if (spec.typography_override.has_value()) {
        composed.typography = *spec.typography_override;
    }
    if (spec.material_override.has_value()) {
        composed.surface_material = *spec.material_override;
    }
    if (spec.motion_override.has_value()) {
        composed.motion = *spec.motion_override;
    }
    composed.surface_material = resolveEffectiveMaterial(composed.surface_material, spec.effect_quality);
    return composed;
}

struct ControlTemplateRegistry::Impl {
    std::unordered_map<std::string, ThemeIconPack> icon_packs;
    std::unordered_map<std::string, ControlTemplateRenderer> overrides;

    static std::string overrideKey(std::string_view design_language, TemplateControlKind kind) {
        return std::string(design_language) + "#" + std::to_string(static_cast<unsigned>(kind));
    }
};

ControlTemplateRegistry::ControlTemplateRegistry(std::unique_ptr<Impl> impl) noexcept : impl_(std::move(impl)) {}
ControlTemplateRegistry::~ControlTemplateRegistry() noexcept = default;

Result<std::unique_ptr<ControlTemplateRegistry>> ControlTemplateRegistry::create() {
    auto impl = std::make_unique<Impl>();
    auto def = makeDefaultIconPack();
    impl->icon_packs.emplace(def.id, std::move(def));
    return std::unique_ptr<ControlTemplateRegistry>(new ControlTemplateRegistry(std::move(impl)));
}

Result<void> ControlTemplateRegistry::registerIconPack(ThemeIconPack pack) {
    if (pack.id.empty()) {
        return std::unexpected(ErrorCode::invalid_argument);
    }
    std::string id = pack.id;
    impl_->icon_packs[std::move(id)] = std::move(pack);
    return {};
}

Result<ThemeIconPack> ControlTemplateRegistry::getIconPack(std::string_view pack_id) const {
    auto it = impl_->icon_packs.find(std::string(pack_id));
    if (it == impl_->icon_packs.end()) {
        return std::unexpected(ErrorCode::invalid_argument);
    }
    return it->second;
}

Result<void> ControlTemplateRegistry::registerTemplateOverride(
    std::string design_language,
    TemplateControlKind kind,
    ControlTemplateRenderer renderer) {
    if (design_language.empty() || !renderer) {
        return std::unexpected(ErrorCode::invalid_argument);
    }
    impl_->overrides[Impl::overrideKey(design_language, kind)] = std::move(renderer);
    return {};
}

Result<std::vector<DrawCommand>> ControlTemplateRegistry::renderControl(
    const ThemeProfile& profile,
    const ControlTemplateRenderContext& ctx,
    std::string_view icon_pack_id,
    ThemeDensity density,
    EffectQuality quality) const {
    if (!std::isfinite(ctx.bounds.width) || !std::isfinite(ctx.bounds.height) ||
        ctx.bounds.width < 0.0 || ctx.bounds.height < 0.0) {
        return std::unexpected(ErrorCode::invalid_argument);
    }
    auto icon_it = impl_->icon_packs.find(std::string(icon_pack_id));
    if (icon_it == impl_->icon_packs.end()) {
        return std::unexpected(ErrorCode::invalid_argument);
    }
    const auto ov_it = impl_->overrides.find(Impl::overrideKey(profile.design_language, ctx.kind));
    if (ov_it != impl_->overrides.end()) {
        return ov_it->second(profile, icon_it->second, ctx, density, quality);
    }
    return renderDefaultControl(profile, icon_it->second, ctx, density, quality);
}

} // namespace graphics_ui::core

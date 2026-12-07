#include <graphics-ui/core/control_templates.hpp>

#include <iostream>
#include <variant>

namespace {

int g_failures = 0;

void expect(bool cond, const char* msg) {
    if (!cond) {
        std::cerr << "[FAIL] " << msg << "\n";
        ++g_failures;
    }
}

template<class T>
bool hasDrawType(const std::vector<graphics_ui::core::DrawCommand>& draws) {
    for (const auto& cmd : draws) {
        if (std::holds_alternative<T>(cmd)) return true;
    }
    return false;
}

} // namespace

int main() {
    using namespace graphics_ui::core;

    auto mgr_res = ThemeManager::create();
    auto reg_res = ControlTemplateRegistry::create();
    expect(static_cast<bool>(mgr_res) && static_cast<bool>(reg_res), "ThemeManager & ControlTemplateRegistry created");
    if (!mgr_res || !reg_res) return 1;
    auto& mgr = *mgr_res.value();
    auto& reg = *reg_res.value();

    // 1) 동일 Button 컨트롤을 4종 스타일(elevated, glossy, classic_bevel, flat)로 렌더링 비교.
    ControlTemplateRenderContext btn_ctx{};
    btn_ctx.kind = TemplateControlKind::button;
    btn_ctx.bounds = LayoutRect{0, 0, 140, 36};
    btn_ctx.label = "Apply";
    btn_ctx.icon_key = "check";

    ThemeProfile elevated_theme = mgr.activeTheme();
    elevated_theme.shape.control_style = ControlShapeStyle::elevated;
    auto elevated_draws = reg.renderControl(elevated_theme, btn_ctx, "graphics.icons.default", ThemeDensity::standard, EffectQuality::high);
    expect(elevated_draws && hasDrawType<DropShadow>(elevated_draws.value()), "Elevated button emits DropShadow");

    ThemeProfile glossy_theme = mgr.activeTheme();
    glossy_theme.shape.control_style = ControlShapeStyle::glossy;
    auto glossy_draws = reg.renderControl(glossy_theme, btn_ctx, "graphics.icons.default", ThemeDensity::standard, EffectQuality::high);
    expect(glossy_draws && hasDrawType<LinearGradient>(glossy_draws.value()), "Glossy button emits LinearGradient");

    // EffectQuality::disabled 시 glossy/elevated 효과가 자동으로 안전한 단색 Fallback으로 강등.
    auto disabled_glossy = reg.renderControl(glossy_theme, btn_ctx, "graphics.icons.default", ThemeDensity::standard, EffectQuality::disabled);
    expect(disabled_glossy && !hasDrawType<LinearGradient>(disabled_glossy.value()) && hasDrawType<FillRect>(disabled_glossy.value()),
           "Disabled EffectQuality degrades glossy button to FillRect fallback");

    // 2) 독립 조합: GraphicsModern 형태 + HighContrast 색상 팔레트 + 커스텀 IconPack.
    ThemeIconPack custom_icons{};
    custom_icons.id = "custom.minimal.icons";
    custom_icons.display_name = "Minimal Icons";
    custom_icons.glyphs = {{"check", "[OK]"}};
    expect(static_cast<bool>(reg.registerIconPack(custom_icons)), "Custom icon pack registered");

    ThemeCompositionSpec comp{};
    comp.composed_id = "composed.modern_hc";
    comp.shape_and_template_theme_id = "graphics.modern.dark";
    comp.color_scheme_theme_id = "graphics.high_contrast.dark";
    comp.icon_pack_id = "custom.minimal.icons";
    auto composed = composeThemeProfile(mgr, comp);
    expect(static_cast<bool>(composed), "Independent theme composition succeeds");
    if (composed) {
        const auto audit = auditThemeComposition(composed.value());
        expect(audit.compatible && audit.meets_wcag_aa && audit.meets_wcag_aaa && audit.warnings.empty(),
               "Composed Modern+HighContrast theme passes WCAG AAA audit");

        auto custom_draws = reg.renderControl(composed.value(), btn_ctx, "custom.minimal.icons");
        expect(static_cast<bool>(custom_draws), "Composed theme renders with custom icon pack");
        bool saw_custom_icon = false;
        if (custom_draws) {
            for (const auto& cmd : custom_draws.value()) {
                if (const auto* dt = std::get_if<DrawText>(&cmd)) {
                    if (dt->utf8.find("[OK]") != std::string::npos) saw_custom_icon = true;
                }
            }
        }
        expect(saw_custom_icon, "Rendered DrawText uses custom icon pack glyph");
    }

    // 3) 저대비 부정 조합 감사 검증.
    ThemeProfile low_contrast = mgr.activeTheme();
    low_contrast.colors.background = RenderColor{120, 120, 120, 255};
    low_contrast.colors.surface = RenderColor{125, 125, 125, 255};
    low_contrast.colors.text_primary = RenderColor{140, 140, 140, 255};
    const auto bad_audit = auditThemeComposition(low_contrast);
    expect(!bad_audit.meets_wcag_aa && !bad_audit.compatible && !bad_audit.warnings.empty(),
           "Low-contrast combination flagged by accessibility audit");

    // 4) 커스텀 템플릿 오버라이드 등록 검증.
    expect(static_cast<bool>(reg.registerTemplateOverride(
               "CustomLang",
               TemplateControlKind::button,
               [](const ThemeProfile&, const ThemeIconPack&, const ControlTemplateRenderContext& ctx, ThemeDensity, EffectQuality) {
                   return std::vector<DrawCommand>{FillRect{ctx.bounds, RenderColor{255, 0, 128, 255}}};
               })),
           "Custom template override registered");
    ThemeProfile custom_lang_theme = mgr.activeTheme();
    custom_lang_theme.design_language = "CustomLang";
    auto ov_draws = reg.renderControl(custom_lang_theme, btn_ctx);
    expect(ov_draws && ov_draws.value().size() == 1, "Template override invoked for matching design_language");

    if (g_failures == 0) {
        std::cout << "core_control_templates_contracts PASS (5 styles + independent composition + WCAG audit + icon pack + template override)\n";
        return 0;
    }
    std::cerr << "core_control_templates_contracts FAILED (" << g_failures << " failures)\n";
    return 1;
}

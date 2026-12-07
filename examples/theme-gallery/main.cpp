// P24-03: GraphicsUI 공식 Theme Gallery 애플리케이션 및 테마 성능·품질 진단 도구.
// 내부 구현 헤더 없이 오직 공개 API(GraphicsUI::Core + GraphicsUI::SdkRenderer)만으로 작성된다.

#include <graphics-ui/core/component_tree.hpp>
#include <graphics-ui/core/control_templates.hpp>
#include <graphics-ui/core/layout.hpp>
#include <graphics-ui/core/official_themes.hpp>
#include <graphics-ui/core/render.hpp>
#include <graphics-ui/core/theme_engine.hpp>
#include <graphics-ui/core/unified_dialog.hpp>
#include <graphics-ui/sdk/renderer.hpp>

#include <chrono>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <span>
#include <string>
#include <unordered_set>
#include <vector>

using namespace graphics_ui;
using namespace graphics_ui::core;
using namespace graphics_ui::sdk;

namespace {

std::uint64_t hashImage(const OffscreenImage& img) noexcept {
    std::uint64_t h = 14695981039346656037ull;
    for (const auto& px : img.pixels) {
        h ^= px.red;   h *= 1099511628211ull;
        h ^= px.green; h *= 1099511628211ull;
        h ^= px.blue;  h *= 1099511628211ull;
        h ^= px.alpha; h *= 1099511628211ull;
    }
    return h;
}

core::Result<DisplayList> buildGalleryControlsDisplayList(
    const ControlTemplateRegistry& registry,
    const ThemeProfile& theme,
    ThemeDensity density,
    EffectQuality quality,
    std::uint32_t width,
    std::uint32_t height) {
    auto tree_res = ComponentTree::create();
    if (!tree_res) return std::unexpected(tree_res.error());
    auto& tree = **tree_res;

    ComponentSpec root_spec{};
    root_spec.type = 1;
    root_spec.key = 1;
    if (auto rev = tree.commit(std::span<const ComponentSpec>(&root_spec, 1)); !rev) {
        return std::unexpected(rev.error());
    }
    auto snap = tree.snapshot();
    if (!snap || snap->components.empty()) {
        return std::unexpected(core::ErrorCode::evaluation_failed);
    }
    const ComponentHandle root = snap->components[0].handle;

    LayoutNode lnode{};
    lnode.component = root;
    lnode.style.preferred_width = static_cast<double>(width);
    lnode.style.preferred_height = static_cast<double>(height);
    auto measured = measureLayout(*snap, std::span<const LayoutNode>(&lnode, 1));
    if (!measured) return std::unexpected(measured.error());
    auto frame = arrangeLayout(*measured);
    if (!frame) return std::unexpected(frame.error());

    std::vector<DrawCommand> all_draws;
    all_draws.push_back(FillRect{
        LayoutRect{0, 0, static_cast<double>(width), static_cast<double>(height)}, theme.colors.background});

    const ControlTemplateRenderContext controls[] = {
        {TemplateControlKind::button, LayoutRect{20, 20, 140, 36}, "Primary", "check", ThemeControlState::normal, false, 0.0, 1},
        {TemplateControlKind::button, LayoutRect{172, 20, 140, 36}, "Focused", "", ThemeControlState::focused, false, 0.0, 1},
        {TemplateControlKind::check_box, LayoutRect{20, 68, 160, 28}, "Enable Effects", "", ThemeControlState::checked, true, 0.0, 1},
        {TemplateControlKind::progress_bar, LayoutRect{20, 108, 292, 18}, "", "", ThemeControlState::normal, false, 0.68, 1},
        {TemplateControlKind::card_panel, LayoutRect{20, 140, 292, 76}, theme.display_name, "", ThemeControlState::normal, false, 0.0, 1},
        {TemplateControlKind::dialog_surface, LayoutRect{332, 20, 288, 196}, "Dialog Preview", "", ThemeControlState::normal, false, 0.0, 1},
    };
    for (const auto& ctx : controls) {
        auto draws = registry.renderControl(theme, ctx, "graphics.icons.default", density, quality);
        if (!draws) return std::unexpected(draws.error());
        all_draws.insert(all_draws.end(), draws->begin(), draws->end());
    }

    RenderNode rnode{root, false, all_draws, {}};
    return buildDisplayList(*frame, std::span<const RenderNode>(&rnode, 1));
}

} // namespace

int main(int argc, char** argv) {
    bool use_warp = false;
    bool use_validation = false;
    bool verify_mode = false;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--warp") use_warp = true;
        else if (arg == "--validation") use_validation = true;
        else if (arg == "--verify") verify_mode = true;
    }
    (void)verify_mode;

    auto mgr_res = ThemeManager::create();
    auto tpl_res = ControlTemplateRegistry::create();
    if (!mgr_res || !tpl_res) {
        std::cerr << "FAIL: Core theme services init failed\n";
        return 1;
    }
    auto& mgr = **mgr_res;
    auto& tpl = **tpl_res;
    if (!registerAllOfficialThemes(mgr)) {
        std::cerr << "FAIL: registerAllOfficialThemes failed\n";
        return 1;
    }

    Options opts;
    opts.backend = Backend::d3d12;
    opts.adapter_class = use_warp ? AdapterClass::software : AdapterClass::hardware;
    opts.validation = use_validation;
    opts.reuse_upload_buffers = true;
    opts.reuse_command_lists = true;

    auto renderer_res = Renderer::create(opts);
    if (!renderer_res) {
        std::cerr << "FAIL: Renderer::create failed: " << renderer_res.error().message << "\n";
        return 2;
    }
    auto& renderer = **renderer_res;
    (void)renderer.registerFont(1, "Segoe UI");

    constexpr std::uint32_t W = 640;
    constexpr std::uint32_t H = 240;

    // 1) GPU 소재 비교용 배경 텍스처 업로드.
    std::vector<RenderColor> bg(static_cast<std::size_t>(W) * H);
    for (std::uint32_t y = 0; y < H; ++y) {
        for (std::uint32_t x = 0; x < W; ++x) {
            const bool grid = (((x / 20u) + (y / 20u)) & 1u) == 0u;
            bg[static_cast<std::size_t>(y) * W + x] = grid
                ? RenderColor{static_cast<std::uint8_t>((x * 200u) / W + 40u), 110u, 190u, 255u}
                : RenderColor{30u, static_cast<std::uint8_t>((y * 180u) / H + 30u), 80u, 255u};
        }
    }
    auto backdrop = renderer.uploadViewport(
        TextureView{W, H, Format::rgba8_unorm, W * 4u, std::as_bytes(std::span{bg})});
    if (!backdrop) return 3;

    // 2) 대표 12종 디자인 시스템 런타임 전환 + GPU 컨트롤/소재 진단 비교.
    const char* gallery_themes[] = {
        "graphics.modern.dark",
        "graphics.high_contrast.dark",
        "material3.light",
        "material3.dark",
        "fluent2.dark",
        "macos.modern.light",
        "adwaita.dark",
        "breeze.light",
        "aero.glass",
        "aqua.classic",
        "macos.glass.dark",
        "game_editor.dark",
    };

    UnifiedDialogService dialog_svc(DialogCapabilities{}, nullptr);
    std::unordered_set<std::uint64_t> ui_hashes;
    std::unordered_set<std::uint64_t> mat_hashes;
    double total_ui_ms = 0.0;
    double total_mat_ms = 0.0;
    std::uint64_t total_draw_calls = 0;

    for (const char* id : gallery_themes) {
        if (!mgr.setTheme(id)) {
            std::cerr << "FAIL: setTheme(" << id << ") failed\n";
            return 4;
        }
        const auto active = mgr.activeTheme();
        dialog_svc.syncThemeContext(active.id, mgr.revision());
        if (dialog_svc.inheritedThemeId() != id) {
            std::cerr << "FAIL: Dialog theme inheritance mismatch\n";
            return 5;
        }

        const auto audit = auditThemeComposition(active);
        if (!audit.meets_wcag_aa) {
            std::cerr << "FAIL: Theme " << id << " WCAG AA failed\n";
            return 6;
        }

        auto dl = buildGalleryControlsDisplayList(tpl, active, mgr.density(), EffectQuality::high, W, H);
        if (!dl) return 7;

        const auto t0 = std::chrono::steady_clock::now();
        auto ui_out = renderer.render(*dl, OffscreenTarget{W, H, Format::rgba8_unorm, active.colors.background});
        const auto t1 = std::chrono::steady_clock::now();
        if (!ui_out) return 8;
        const auto* ui_img = std::get_if<OffscreenImage>(&*ui_out);
        if (!ui_img) return 8;
        const double ui_ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
        total_ui_ms += ui_ms;
        total_draw_calls += ui_img->statistics.draw_calls;
        ui_hashes.insert(hashImage(*ui_img));

        MaterialPanelItem panel{
            LayoutRect{40, 24, 560, 192},
            active.shape.radius_large,
            active.colors.surface,
            active.surface_material,
        };
        const auto t2 = std::chrono::steady_clock::now();
        auto mat_out = renderer.renderMaterialPanels(
            *backdrop, std::span<const MaterialPanelItem>(&panel, 1),
            OffscreenTarget{W, H, Format::rgba8_unorm, RenderColor{0, 0, 0, 255}}, EffectQuality::high);
        const auto t3 = std::chrono::steady_clock::now();
        if (!mat_out) return 9;
        total_mat_ms += std::chrono::duration<double, std::milli>(t3 - t2).count();
        total_draw_calls += mat_out->statistics.draw_calls;
        mat_hashes.insert(hashImage(*mat_out));
    }

    // 3) 런타임 동적 설정 전환(Accent / Density / Quality / DPI 1.0 -> 1.5 -> 2.0) 검증.
    if (!mgr.setAccentColor(RenderColor{220, 64, 140, 255}) ||
        !mgr.setDensity(ThemeDensity::compact) ||
        !mgr.setEffectQuality(EffectQuality::disabled)) {
        std::cerr << "FAIL: Dynamic theme parameter switching failed\n";
        return 10;
    }
    const double dpi_scales[] = {1.0, 1.5, 2.0};
    for (double dpi : dpi_scales) {
        const auto active = mgr.activeTheme();
        auto dl = buildGalleryControlsDisplayList(tpl, active, mgr.density(), mgr.effectQuality(), W, H);
        if (!dl) return 11;
        DisplayListOptions dlo{};
        dlo.dpi_scale = dpi;
        const auto pw = static_cast<std::uint32_t>(W * dpi);
        const auto ph = static_cast<std::uint32_t>(H * dpi);
        auto out = renderer.render(*dl, OffscreenTarget{pw, ph, Format::rgba8_unorm, active.colors.background}, dlo);
        if (!out) return 12;
        const auto* img = std::get_if<OffscreenImage>(&*out);
        if (!img || img->width != pw || img->height != ph) {
            std::cerr << "FAIL: DPI scale " << dpi << " render failed\n";
            return 12;
        }
    }

    if (ui_hashes.size() != 12 || mat_hashes.size() != 12) {
        std::cerr << "FAIL: Expected 12 distinct theme fingerprints (ui=" << ui_hashes.size()
                  << ", mat=" << mat_hashes.size() << ")\n";
        return 13;
    }

    const auto adapter_name = renderer.selection().adapter ? renderer.selection().adapter->name : std::string("unknown");
    std::cout << std::fixed << std::setprecision(3)
              << "gui_sdk_theme_gallery PASS adapter=\"" << adapter_name << "\""
              << " validation=" << (use_validation ? "true" : "false")
              << " registered_themes=" << mgr.registeredThemeIds().size()
              << " showcase_rendered=12/12"
              << " distinct_ui=" << ui_hashes.size()
              << " distinct_mat=" << mat_hashes.size()
              << " dpi_scales=3/3"
              << " total_draws=" << total_draw_calls
              << " avg_ui_ms=" << (total_ui_ms / 12.0)
              << " avg_mat_ms=" << (total_mat_ms / 12.0) << "\n";
    return 0;
}

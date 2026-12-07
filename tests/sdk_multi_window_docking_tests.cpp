// P20-04: 다중 창·Docking 교차 창 분리/재도킹·Auto-Hide·창별 테마·멀티 DPI GPU 검증 테스트.

#include <graphics-ui/core/component_tree.hpp>
#include <graphics-ui/core/control_templates.hpp>
#include <graphics-ui/core/docking.hpp>
#include <graphics-ui/core/layout.hpp>
#include <graphics-ui/core/official_themes.hpp>
#include <graphics-ui/core/render.hpp>
#include <graphics-ui/sdk/renderer.hpp>

#include <array>
#include <chrono>
#include <cstdint>
#include <iostream>
#include <set>
#include <span>
#include <string>
#include <variant>
#include <vector>

#if defined(_WIN32)
#include <windows.h>
#include <psapi.h>
#endif

namespace {

using namespace graphics_ui;
using namespace graphics_ui::core;
using namespace graphics_ui::sdk;

std::uint64_t hashPixels(const OffscreenImage& img) noexcept {
    std::uint64_t h = 14695981039346656037ULL;
    for (const auto& px : img.pixels) {
        h ^= px.red;   h *= 1099511628211ULL;
        h ^= px.green; h *= 1099511628211ULL;
        h ^= px.blue;  h *= 1099511628211ULL;
        h ^= px.alpha; h *= 1099511628211ULL;
    }
    return h;
}

double currentPrivateMiB() noexcept {
#if defined(_WIN32)
    PROCESS_MEMORY_COUNTERS_EX pmc{};
    if (GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&pmc), sizeof(pmc))) {
        return static_cast<double>(pmc.PrivateUsage) / (1024.0 * 1024.0);
    }
#endif
    return 0.0;
}

core::Result<DisplayList> buildWindowDisplayList(const ThemeProfile& theme,
                                                 const ControlTemplateRegistry& tpl,
                                                 std::uint32_t width,
                                                 std::uint32_t height,
                                                 std::string_view title,
                                                 bool show_autohide_overlay) {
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

    std::vector<DrawCommand> draws;
    draws.push_back(core::FillRect{
        LayoutRect{0, 0, static_cast<double>(width), static_cast<double>(height)}, theme.colors.background});
    draws.push_back(core::FillRect{
        LayoutRect{0, 0, static_cast<double>(width), 28.0}, theme.colors.surface_elevated});

    const ControlTemplateRenderContext controls[] = {
        {TemplateControlKind::button, LayoutRect{12, 36, 120, 32}, std::string(title), "check", ThemeControlState::normal, false, 0.0, 1},
        {TemplateControlKind::card_panel, LayoutRect{12, 76, static_cast<double>(width) - 24.0, static_cast<double>(height) - 88.0},
         theme.display_name, "", ThemeControlState::normal, false, 0.0, 1},
    };
    for (const auto& c : controls) {
        auto d = tpl.renderControl(theme, c, "graphics.icons.default", ThemeDensity::comfortable, EffectQuality::high);
        if (!d) return std::unexpected(d.error());
        draws.insert(draws.end(), d->begin(), d->end());
    }
    if (show_autohide_overlay) {
        draws.push_back(core::FillRect{
            LayoutRect{0, static_cast<double>(height) - 48.0, static_cast<double>(width), 48.0},
            theme.colors.accent});
    }

    RenderNode rnode{root, false, draws, {}};
    return buildDisplayList(*frame, std::span<const RenderNode>(&rnode, 1));
}

} // namespace

int main(int argc, char** argv) {
    bool use_warp = false;
    bool use_validation = false;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--warp") use_warp = true;
        else if (arg == "--validation") use_validation = true;
    }

    auto mgr_res = ThemeManager::create();
    auto tpl_res = ControlTemplateRegistry::create();
    auto dock_res = DockLayout::create(std::array<DockPaneId, 4>{101, 102, 103, 104});
    if (!mgr_res || !tpl_res || !dock_res) {
        std::cerr << "FAIL: Core init failed\n";
        return 1;
    }
    auto& mgr = **mgr_res;
    auto& tpl = **tpl_res;
    auto& dock = **dock_res;
    if (!registerAllOfficialThemes(mgr)) {
        std::cerr << "FAIL: registerAllOfficialThemes failed\n";
        return 1;
    }

    const std::string global_theme = "graphics.modern.dark";
    if (!dock.setWindowThemeOverride(0, "fluent2.dark") ||
        !dock.setWindowThemeOverride(102, "macos.glass.light") ||
        !dock.setWindowThemeOverride(103, "material3.dark") ||
        !dock.setWindowThemeOverride(104, "game_editor.dark") ||
        !dock.setWindowDpiScale(0, 1.0) ||
        !dock.setWindowDpiScale(102, 1.5) ||
        !dock.setWindowDpiScale(103, 2.0) ||
        !dock.setWindowDpiScale(104, 1.25)) {
        std::cerr << "FAIL: per-window theme/DPI setup failed\n";
        return 1;
    }

    Options opts;
    opts.backend = Backend::d3d12;
    opts.adapter_class = use_warp ? AdapterClass::software : AdapterClass::hardware;
    opts.validation = use_validation;
    opts.reuse_upload_buffers = true;
    opts.reuse_command_lists = true;

    std::set<std::uint64_t> distinct_window_hashes;
    std::set<std::uint64_t> distinct_material_hashes;
    std::uint32_t total_frames = 0;
    const double mem_start_mib = currentPrivateMiB();
    double mem_after_warmup_mib = mem_start_mib;

    const std::array<std::pair<std::uint32_t, std::uint32_t>, 3> extents = {
        std::pair{320u, 200u}, std::pair{400u, 260u}, std::pair{480u, 300u}};
    const std::array<std::string_view, 4> theme_cycle = {
        "fluent2.dark", "macos.glass.light", "material3.dark", "aero.glass"};

    // 10 라운드: 교차 창 분리 -> Auto-Hide 오버레이 -> 리사이즈/DPI/창별 테마 렌더링 -> 재도킹 -> 렌더러 재생성/파괴.
    constexpr int kRounds = 10;
    for (int round = 0; round < kRounds; ++round) {
        auto renderer_res = Renderer::create(opts);
        if (!renderer_res) {
            std::cerr << "FAIL: Renderer::create round " << round << ": " << renderer_res.error().message << "\n";
            return 2;
        }
        auto& renderer = **renderer_res;
        (void)renderer.registerFont(1, "Segoe UI");

        if (!dock.setAutoHide(103, DockAutoHideEdge::bottom) || !dock.expandAutoHide(103)) {
            std::cerr << "FAIL: Auto-Hide cycle failed\n";
            return 3;
        }
        if (!dock.beginDrag(102) || !dock.completeDragToFloating({60 + round * 10, 80, 320, 200}) ||
            !dock.beginDrag(104) || !dock.completeDragToFloating({420, 80 + round * 10, 320, 200})) {
            std::cerr << "FAIL: Cross-window tear-off failed\n";
            return 3;
        }

        const auto [base_w, base_h] = extents[static_cast<std::size_t>(round) % extents.size()];
        const std::array<DockPaneId, 4> windows = {0, 102, 103, 104};

        if (round > 0) {
            (void)dock.setWindowThemeOverride(0, theme_cycle[static_cast<std::size_t>(round) % theme_cycle.size()]);
        }

        for (const DockPaneId win_id : windows) {
            const auto theme_id = dock.effectiveWindowTheme(win_id, global_theme).value();
            const double dpi = dock.windowDpiScale(win_id).value();
            if (!mgr.setTheme(theme_id)) {
                std::cerr << "FAIL: setTheme(" << theme_id << ") failed\n";
                return 3;
            }
            const ThemeProfile active = mgr.activeTheme();
            const auto w = static_cast<std::uint32_t>(base_w * dpi);
            const auto h = static_cast<std::uint32_t>(base_h * dpi);

            auto dl = buildWindowDisplayList(active, tpl, w, h,
                                             win_id == 0 ? "Main" : ("Pane " + std::to_string(win_id)),
                                             win_id == 0);
            if (!dl) {
                std::cerr << "FAIL: buildDisplayList failed\n";
                return 3;
            }
            auto out = renderer.render(dl.value(), OffscreenTarget{w, h, Format::rgba8_unorm, active.colors.background});
            if (!out) {
                std::cerr << "FAIL: GPU render failed: " << out.error().message << "\n";
                return 4;
            }
            const auto* img = std::get_if<OffscreenImage>(&out.value());
            if (!img || img->pixels.size() != static_cast<std::size_t>(w) * h) {
                std::cerr << "FAIL: Invalid offscreen image\n";
                return 4;
            }

            // UI 출력을 배경으로 업로드하여 창별 테마 소재(Acrylic/Mica/Frosted/Glossy) GPU 패스 실행.
            auto backdrop = renderer.uploadViewport(
                TextureView{w, h, Format::rgba8_unorm, w * 4u, std::as_bytes(std::span{img->pixels})});
            if (!backdrop) {
                std::cerr << "FAIL: uploadViewport failed\n";
                return 4;
            }
            MaterialPanelItem mat_panel{
                LayoutRect{10, 10, static_cast<double>(w) - 20.0, static_cast<double>(h) - 20.0},
                active.shape.radius_large,
                active.colors.surface,
                active.surface_material,
            };
            auto mat_out = renderer.renderMaterialPanels(
                *backdrop, std::span<const MaterialPanelItem>(&mat_panel, 1),
                OffscreenTarget{w, h, Format::rgba8_unorm, RenderColor{0, 0, 0, 255}}, EffectQuality::high);
            if (!mat_out) {
                std::cerr << "FAIL: renderMaterialPanels failed: " << mat_out.error().message << "\n";
                return 4;
            }
            if (round == 0) {
                distinct_window_hashes.insert(hashPixels(*img));
                distinct_material_hashes.insert(hashPixels(*mat_out));
            }
            ++total_frames;
        }

        if (!dock.collapseAutoHide() || !dock.setAutoHide(103, DockAutoHideEdge::none) ||
            !dock.beginDrag(102) || !dock.completeDragToDock(101, DockSide::right) ||
            !dock.beginDrag(104) || !dock.completeDragToDock(101, DockSide::bottom)) {
            std::cerr << "FAIL: Re-dock restore failed\n";
            return 3;
        }

        if (round == 1) {
            mem_after_warmup_mib = currentPrivateMiB();
        }
    }

    const double mem_end_mib = currentPrivateMiB();
    const double steady_delta_mib = mem_end_mib - mem_after_warmup_mib;

    if (distinct_window_hashes.size() != 4 || distinct_material_hashes.size() != 4) {
        std::cerr << "FAIL: Expected 4 distinct per-window theme & material fingerprints, got "
                  << distinct_window_hashes.size() << " / " << distinct_material_hashes.size() << "\n";
        return 5;
    }

    if (steady_delta_mib > 96.0) {
        std::cerr << "FAIL: Excessive memory growth across multi-window docking rounds: +"
                  << steady_delta_mib << " MiB\n";
        return 6;
    }

    std::cout << "sdk_multi_window_docking PASS "
              << "(adapter=" << (use_warp ? "WARP" : "Hardware")
              << ", validation=" << (use_validation ? "true" : "false")
              << ", rounds=" << kRounds
              << ", total_frames=" << total_frames
              << ", distinct_window_themes=" << distinct_window_hashes.size()
              << ", distinct_materials=" << distinct_material_hashes.size()
              << ", mem_warmup_mib=" << mem_after_warmup_mib
              << ", mem_end_mib=" << mem_end_mib
              << ", steady_delta_mib=" << steady_delta_mib << ")\n";
    return 0;
}

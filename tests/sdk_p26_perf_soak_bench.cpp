// P26-03: 1080p/4K 대규모 성능(1k/10k 컨트롤, 100k 데이터/코드, 고비용 GPU Material) 및
// 반복 리사이즈/테마 전환 장시간 안정성(Soak) 실측 벤치마크 스위트.

#include <graphics-ui/core/component_tree.hpp>
#include <graphics-ui/core/control_templates.hpp>
#include <graphics-ui/core/gxml_advanced.hpp>
#include <graphics-ui/core/layout.hpp>
#include <graphics-ui/core/official_themes.hpp>
#include <graphics-ui/core/render.hpp>
#include <graphics-ui/core/specialized_controls.hpp>
#include <graphics-ui/core/unified_dialog.hpp>
#include <graphics-ui/sdk/renderer.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <iostream>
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

struct LatencyStats {
    double p50{0.0};
    double p95{0.0};
    double p99{0.0};
    double avg{0.0};
};

LatencyStats computeStats(std::vector<double> samples) {
    if (samples.empty()) return {};
    std::sort(samples.begin(), samples.end());
    auto at = [&](double q) {
        const auto idx = std::min(samples.size() - 1, static_cast<std::size_t>(std::floor(q * (samples.size() - 1))));
        return samples[idx];
    };
    double sum = 0.0;
    for (double v : samples) sum += v;
    return LatencyStats{at(0.50), at(0.95), at(0.99), sum / static_cast<double>(samples.size())};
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

std::uint64_t hashImage(const OffscreenImage& img) noexcept {
    std::uint64_t h = 14695981039346656037ULL;
    const std::size_t stride = std::max<std::size_t>(1, img.pixels.size() / 4096);
    for (std::size_t i = 0; i < img.pixels.size(); i += stride) {
        const auto& px = img.pixels[i];
        h ^= px.red;   h *= 1099511628211ULL;
        h ^= px.green; h *= 1099511628211ULL;
        h ^= px.blue;  h *= 1099511628211ULL;
        h ^= px.alpha; h *= 1099511628211ULL;
    }
    return h;
}

core::Result<DisplayList> buildScaledControlsDisplayList(
    const ThemeProfile& theme,
    std::uint32_t width,
    std::uint32_t height,
    std::uint32_t control_count) {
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
    if (!snap || snap->components.empty()) return std::unexpected(core::ErrorCode::evaluation_failed);
    const auto root = snap->components[0].handle;

    LayoutNode lnode{};
    lnode.component = root;
    lnode.style.preferred_width = static_cast<double>(width);
    lnode.style.preferred_height = static_cast<double>(height);
    auto measured = measureLayout(*snap, std::span<const LayoutNode>(&lnode, 1));
    if (!measured) return std::unexpected(measured.error());
    auto frame = arrangeLayout(*measured);
    if (!frame) return std::unexpected(frame.error());

    std::vector<DrawCommand> draws;
    draws.reserve(static_cast<std::size_t>(control_count) + 2u);
    draws.push_back(core::FillRect{
        LayoutRect{0, 0, static_cast<double>(width), static_cast<double>(height)}, theme.colors.background});

    const std::uint32_t cols = std::max(1u, width / 40u);
    for (std::uint32_t i = 0; i < control_count; ++i) {
        const double x = static_cast<double>((i % cols) * 40u + 4u);
        const double y = static_cast<double>(((i / cols) % std::max(1u, height / 24u)) * 24u + 4u);
        const RenderColor c = (i % 3 == 0) ? theme.colors.accent
                            : (i % 3 == 1) ? theme.colors.surface_elevated
                                           : theme.colors.surface;
        draws.push_back(core::FillRect{LayoutRect{x, y, 32.0, 18.0}, c});
    }

    RenderNode rnode{root, false, draws, {}};
    return buildDisplayList(*frame, std::span<const RenderNode>(&rnode, 1));
}

} // namespace

int main(int argc, char** argv) {
    bool use_warp = false;
    bool use_validation = false;
    bool skip_4k = false;
    int soak_steps = 40;
    int gpu_iters = 12;
    std::string json_out_path;

    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--warp") use_warp = true;
        else if (arg == "--validation") use_validation = true;
        else if (arg == "--skip-4k") skip_4k = true;
        else if (arg == "--soak-steps" && i + 1 < argc) soak_steps = std::stoi(argv[++i]);
        else if (arg == "--gpu-iters" && i + 1 < argc) gpu_iters = std::stoi(argv[++i]);
        else if (arg == "--json" && i + 1 < argc) json_out_path = argv[++i];
    }

    auto mgr_res = ThemeManager::create();
    if (!mgr_res || !registerAllOfficialThemes(**mgr_res)) {
        std::cerr << "FAIL: ThemeManager init failed\n";
        return 1;
    }
    auto& mgr = **mgr_res;
    (void)mgr.setTheme("macos.glass.dark");
    const ThemeProfile glass_theme = mgr.activeTheme();

    // -----------------------------------------------------------------------
    // 1) CPU 대규모 컨트롤(1,000 / 10,000) & 100k 데이터/미니맵/플롯 벤치마크
    // -----------------------------------------------------------------------
    std::vector<double> cpu_1k_ms, cpu_10k_ms, cpu_100k_data_ms, theme_dialog_ms;
    for (int i = 0; i < 10; ++i) {
        const auto t0 = std::chrono::steady_clock::now();
        auto dl1k = buildScaledControlsDisplayList(glass_theme, 1920, 1080, 1000);
        const auto t1 = std::chrono::steady_clock::now();
        auto dl10k = buildScaledControlsDisplayList(glass_theme, 1920, 1080, 10000);
        const auto t2 = std::chrono::steady_clock::now();
        if (!dl1k || !dl10k) return 2;
        cpu_1k_ms.push_back(std::chrono::duration<double, std::milli>(t1 - t0).count());
        cpu_10k_ms.push_back(std::chrono::duration<double, std::milli>(t2 - t1).count());
    }

    TableEditorModel table;
    (void)table.resize(100000, 16);
    PlotViewModel plot;
    PlotSeries series{"Telemetry", RenderColor{80, 180, 255, 255}, {}};
    series.points.reserve(100000);
    for (int i = 0; i < 100000; ++i) series.points.push_back({i * 0.001, std::sin(i * 0.02)});
    plot.addSeries(std::move(series));
    (void)plot.setXRange(0.0, 100.0);
    CodeEditorMinimapModel minimap;
    std::vector<std::uint8_t> densities(100000, 140);

    for (int i = 0; i < 15; ++i) {
        const auto t0 = std::chrono::steady_clock::now();
        (void)table.visibleRowRange(48000.0, 1080.0, 24.0);
        auto down = plot.downsampleForViewport(0, 1024);
        auto mm = minimap.build(100000, 12000, 60, densities, {}, 900.0, 256);
        const auto t1 = std::chrono::steady_clock::now();
        if (!down || !mm) return 2;
        cpu_100k_data_ms.push_back(std::chrono::duration<double, std::milli>(t1 - t0).count());
    }

    UnifiedDialogService dialog_svc(DialogCapabilities{}, nullptr);
    const std::array<const char*, 5> themes = {
        "fluent2.dark", "macos.glass.dark", "material3.dark", "aero.glass", "industrial.control"};
    for (int i = 0; i < 25; ++i) {
        const auto t0 = std::chrono::steady_clock::now();
        (void)mgr.setTheme(themes[static_cast<std::size_t>(i) % themes.size()]);
        dialog_svc.syncThemeContext(mgr.activeTheme().id, mgr.revision());
        (void)dialog_svc.resolveMode(
            UnifiedDialogKind::open_file, DialogMode::auto_select, DialogFallbackPolicy::fallback_to_custom);
        const auto t1 = std::chrono::steady_clock::now();
        theme_dialog_ms.push_back(std::chrono::duration<double, std::milli>(t1 - t0).count());
    }

    // -----------------------------------------------------------------------
    // 2) GPU 1080p & 4K UI + Material(High vs Disabled) 벤치마크
    // -----------------------------------------------------------------------
    Options opts;
    opts.backend = Backend::d3d12;
    opts.adapter_class = use_warp ? AdapterClass::software : AdapterClass::hardware;
    opts.validation = use_validation;
    opts.reuse_upload_buffers = true;
    opts.reuse_command_lists = true;

    auto renderer_res = Renderer::create(opts);
    if (!renderer_res) {
        std::cerr << "FAIL: Renderer::create failed: " << renderer_res.error().message << "\n";
        return 3;
    }
    auto& renderer = **renderer_res;

    auto runGpuBench = [&](std::uint32_t w, std::uint32_t h, int iters,
                           LatencyStats& ui_stats, LatencyStats& mat_high_stats, LatencyStats& mat_off_stats,
                           std::uint64_t& out_hash) -> bool {
        auto dl = buildScaledControlsDisplayList(glass_theme, w, h, 1000);
        if (!dl) return false;

        std::vector<RenderColor> bg(static_cast<std::size_t>(w) * h, RenderColor{28, 36, 52, 255});
        for (std::uint32_t y = 0; y < h; y += 8) {
            for (std::uint32_t x = 0; x < w; x += 8) {
                bg[static_cast<std::size_t>(y) * w + x] = RenderColor{90, 150, 220, 255};
            }
        }
        auto backdrop = renderer.uploadViewport(
            TextureView{w, h, Format::rgba8_unorm, w * 4u, std::as_bytes(std::span{bg})});
        if (!backdrop) return false;

        MaterialPanelItem panel{
            LayoutRect{48.0, 48.0, static_cast<double>(w) - 96.0, static_cast<double>(h) - 96.0},
            glass_theme.shape.radius_large,
            glass_theme.colors.surface,
            glass_theme.surface_material,
        };

        std::vector<double> ui_s, mh_s, mo_s;
        for (int i = -2; i < iters; ++i) {
            const auto t0 = std::chrono::steady_clock::now();
            auto u = renderer.render(*dl, OffscreenTarget{w, h, Format::rgba8_unorm, glass_theme.colors.background});
            const auto t1 = std::chrono::steady_clock::now();
            auto mh = renderer.renderMaterialPanels(
                *backdrop, std::span<const MaterialPanelItem>(&panel, 1),
                OffscreenTarget{w, h, Format::rgba8_unorm, RenderColor{0, 0, 0, 255}}, EffectQuality::high);
            const auto t2 = std::chrono::steady_clock::now();
            auto mo = renderer.renderMaterialPanels(
                *backdrop, std::span<const MaterialPanelItem>(&panel, 1),
                OffscreenTarget{w, h, Format::rgba8_unorm, RenderColor{0, 0, 0, 255}}, EffectQuality::disabled);
            const auto t3 = std::chrono::steady_clock::now();
            if (!u || !mh || !mo) return false;
            if (i >= 0) {
                ui_s.push_back(std::chrono::duration<double, std::milli>(t1 - t0).count());
                mh_s.push_back(std::chrono::duration<double, std::milli>(t2 - t1).count());
                mo_s.push_back(std::chrono::duration<double, std::milli>(t3 - t2).count());
                out_hash = hashImage(*mh);
            }
        }
        ui_stats = computeStats(std::move(ui_s));
        mat_high_stats = computeStats(std::move(mh_s));
        mat_off_stats = computeStats(std::move(mo_s));
        return true;
    };

    LatencyStats ui_1080{}, mat_high_1080{}, mat_off_1080{};
    LatencyStats ui_4k{}, mat_high_4k{}, mat_off_4k{};
    std::uint64_t hash_1080 = 0, hash_4k = 0;

    if (!runGpuBench(1920, 1080, gpu_iters, ui_1080, mat_high_1080, mat_off_1080, hash_1080)) {
        std::cerr << "FAIL: 1080p GPU benchmark failed\n";
        return 4;
    }
    if (!skip_4k) {
        if (!runGpuBench(3840, 2160, gpu_iters, ui_4k, mat_high_4k, mat_off_4k, hash_4k)) {
            std::cerr << "FAIL: 4K GPU benchmark failed\n";
            return 5;
        }
    }

    // -----------------------------------------------------------------------
    // 3) 반복 리사이즈·테마 전환 Soak 안정성 테스트
    // -----------------------------------------------------------------------
    double mem_warmup_mib = currentPrivateMiB();
    const std::array<std::pair<std::uint32_t, std::uint32_t>, 3> soak_extents = {
        std::pair{1280u, 720u}, std::pair{1920u, 1080u}, std::pair{1600u, 900u}};

    for (int step = 0; step < soak_steps; ++step) {
        (void)mgr.setTheme(themes[static_cast<std::size_t>(step) % themes.size()]);
        const auto active = mgr.activeTheme();
        const auto [sw, sh] = soak_extents[static_cast<std::size_t>(step) % soak_extents.size()];
        auto dl = buildScaledControlsDisplayList(active, sw, sh, 200);
        if (!dl) return 6;
        auto out = renderer.render(*dl, OffscreenTarget{sw, sh, Format::rgba8_unorm, active.colors.background});
        if (!out) return 6;
        if (step == 3) mem_warmup_mib = currentPrivateMiB();
    }
    const double mem_end_mib = currentPrivateMiB();
    const double soak_delta_mib = mem_end_mib - mem_warmup_mib;

    const auto s1k = computeStats(cpu_1k_ms);
    const auto s10k = computeStats(cpu_10k_ms);
    const auto s100k = computeStats(cpu_100k_data_ms);
    const auto stdlg = computeStats(theme_dialog_ms);

    std::ostringstream json;
    json << std::fixed << std::setprecision(4);
    json << "{\n"
         << "  \"task\": \"P26-03\",\n"
         << "  \"adapter\": \"" << (use_warp ? "WARP" : "Hardware_D3D12") << "\",\n"
         << "  \"validation\": " << (use_validation ? "true" : "false") << ",\n"
         << "  \"cpu_1k_controls_ms\": {\"p50\": " << s1k.p50 << ", \"p95\": " << s1k.p95 << ", \"p99\": " << s1k.p99 << "},\n"
         << "  \"cpu_10k_controls_ms\": {\"p50\": " << s10k.p50 << ", \"p95\": " << s10k.p95 << ", \"p99\": " << s10k.p99 << "},\n"
         << "  \"cpu_100k_data_and_minimap_ms\": {\"p50\": " << s100k.p50 << ", \"p95\": " << s100k.p95 << ", \"p99\": " << s100k.p99 << "},\n"
         << "  \"theme_and_dialog_switch_ms\": {\"p50\": " << stdlg.p50 << ", \"p95\": " << stdlg.p95 << ", \"p99\": " << stdlg.p99 << "},\n"
         << "  \"gpu_1080p_ui_ms\": {\"p50\": " << ui_1080.p50 << ", \"p95\": " << ui_1080.p95 << ", \"p99\": " << ui_1080.p99 << "},\n"
         << "  \"gpu_1080p_material_high_ms\": {\"p50\": " << mat_high_1080.p50 << ", \"p95\": " << mat_high_1080.p95 << ", \"p99\": " << mat_high_1080.p99 << "},\n"
         << "  \"gpu_1080p_material_disabled_ms\": {\"p50\": " << mat_off_1080.p50 << ", \"p95\": " << mat_off_1080.p95 << ", \"p99\": " << mat_off_1080.p99 << "},\n"
         << "  \"gpu_1080p_hash\": " << hash_1080 << ",\n";
    if (!skip_4k) {
        json << "  \"gpu_4k_ui_ms\": {\"p50\": " << ui_4k.p50 << ", \"p95\": " << ui_4k.p95 << ", \"p99\": " << ui_4k.p99 << "},\n"
             << "  \"gpu_4k_material_high_ms\": {\"p50\": " << mat_high_4k.p50 << ", \"p95\": " << mat_high_4k.p95 << ", \"p99\": " << mat_high_4k.p99 << "},\n"
             << "  \"gpu_4k_material_disabled_ms\": {\"p50\": " << mat_off_4k.p50 << ", \"p95\": " << mat_off_4k.p95 << ", \"p99\": " << mat_off_4k.p99 << "},\n"
             << "  \"gpu_4k_hash\": " << hash_4k << ",\n";
    } else {
        json << "  \"gpu_4k_ui_ms\": null,\n"
             << "  \"gpu_4k_material_high_ms\": null,\n"
             << "  \"gpu_4k_material_disabled_ms\": null,\n"
             << "  \"gpu_4k_hash\": null,\n";
    }
    json << "  \"soak\": {\"steps\": " << soak_steps
         << ", \"mem_warmup_mib\": " << mem_warmup_mib
         << ", \"mem_end_mib\": " << mem_end_mib
         << ", \"steady_delta_mib\": " << soak_delta_mib << "}\n"
         << "}\n";

    if (!json_out_path.empty()) {
        std::ofstream ofs(json_out_path, std::ios::binary);
        ofs << json.str();
    }
    std::cout << json.str();
    return 0;
}

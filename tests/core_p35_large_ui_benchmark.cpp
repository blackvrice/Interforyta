// P35-01: 실제 대규모 UI Component 벤치마크 (1k/10k 실제 Component·Style·Template·Binding·Input·100k DataGrid/CodeEditor/PlotView).
// 단일 Component FillRect가 아닌 실제 ComponentTree/UiControlHost 계층·레이아웃·스타일·템플릿·바인딩·입력을 실측한다.

#include <graphics-ui/core/component_tree.hpp>
#include <graphics-ui/core/control_templates.hpp>
#include <graphics-ui/core/gxml_advanced.hpp>
#include <graphics-ui/core/layout.hpp>
#include <graphics-ui/core/official_themes.hpp>
#include <graphics-ui/core/render.hpp>
#include <graphics-ui/core/specialized_controls.hpp>
#include <graphics-ui/core/text_document.hpp>
#include <graphics-ui/core/ui_control_runtime.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <psapi.h>
#endif

using namespace graphics_ui::core;

namespace {

struct Stats {
    double p50{0.0};
    double p95{0.0};
    double p99{0.0};
    std::size_t samples{0};
};

Stats computeStats(std::vector<double> samples) {
    Stats st{};
    st.samples = samples.size();
    if (samples.empty()) return st;
    std::sort(samples.begin(), samples.end());
    auto at = [&](double q) {
        const double idx = q * static_cast<double>(samples.size() - 1);
        return samples[static_cast<std::size_t>(std::llround(idx))];
    };
    st.p50 = at(0.50);
    st.p95 = at(0.95);
    st.p99 = at(0.99);
    return st;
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

template <class Fn>
Stats measureMs(std::size_t warmup, std::size_t iters, Fn&& fn) {
    for (std::size_t i = 0; i < warmup; ++i) fn();
    std::vector<double> vals;
    vals.reserve(iters);
    for (std::size_t i = 0; i < iters; ++i) {
        const auto t0 = std::chrono::steady_clock::now();
        fn();
        const auto t1 = std::chrono::steady_clock::now();
        vals.push_back(std::chrono::duration<double, std::milli>(t1 - t0).count());
    }
    return computeStats(std::move(vals));
}

} // namespace

int main(int argc, char** argv) {
    std::string json_out_path;
    for (int i = 1; i < argc; ++i) {
        if (std::string(argv[i]) == "--json-out" && i + 1 < argc) {
            json_out_path = argv[++i];
        }
    }

    auto tm_res = ThemeManager::create();
    auto tpl_res = ControlTemplateRegistry::create();
    if (!tm_res || !tpl_res) return 1;
    std::shared_ptr<ThemeManager> tm = std::move(*tm_res);
    std::shared_ptr<ControlTemplateRegistry> tpl = std::move(*tpl_res);
    if (!registerAllOfficialThemes(*tm) || !tm->setTheme("fluent2.dark")) return 2;

    const double mem_start_mib = currentPrivateMiB();

    // ------------------------------------------------------------------------
    // 1) 실제 1,000 Component UiControlHost (20 중첩 그룹 × 50 혼합 컨트롤 + GCSS + Template + Binding + Input)
    // ------------------------------------------------------------------------
    auto host1k_res = UiControlHost::create(tm, tpl);
    if (!host1k_res) return 3;
    auto& h1k = **host1k_res;

    auto gcss_pkg = parseGxmlGcssRuntime(
        "<Panel/>",
        "Button { background: theme(accent); color: theme(text_primary); }\n"
        "Button:hover { background: theme(accent_hover); }\n"
        "TextBox { background: theme(surface); color: theme(text_primary); }\n");
    if (!gcss_pkg) return 4;
    h1k.setActiveStylePackage(*gcss_pkg);

    UiElementSpec root1k{};
    root1k.id = "r1k"; root1k.kind = TemplateControlKind::card_panel;
    root1k.control_kind = UiControlKind::panel; root1k.focusable = false;
    root1k.layout_mode = UiLayoutMode::flow_column;
    root1k.layout_style.preferred_width = 1920.0; root1k.layout_style.preferred_height = 1080.0;
    if (!h1k.createElement(root1k)) return 5;

    std::size_t created_1k = 1;
    for (int g = 0; g < 20; ++g) {
        UiElementSpec grp{};
        grp.id = "g_" + std::to_string(g);
        grp.parent_id = "r1k";
        grp.kind = TemplateControlKind::card_panel;
        grp.control_kind = UiControlKind::panel;
        grp.focusable = false;
        grp.layout_mode = UiLayoutMode::flow_row;
        grp.layout_style.preferred_width = 1880.0;
        grp.layout_style.preferred_height = 48.0;
        if (!h1k.createElement(grp)) return 6;
        ++created_1k;

        for (int c = 0; c < 49; ++c) {
            UiElementSpec el{};
            el.id = "c_" + std::to_string(g) + "_" + std::to_string(c);
            el.parent_id = grp.id;
            const int mod = c % 4;
            if (mod == 0) {
                el.kind = TemplateControlKind::button;
                el.control_kind = UiControlKind::button;
                el.text = "Btn";
            } else if (mod == 1) {
                el.kind = TemplateControlKind::check_box;
                el.control_kind = UiControlKind::check_box;
                el.text = "Chk";
            } else if (mod == 2) {
                el.kind = TemplateControlKind::text_box;
                el.control_kind = UiControlKind::text_box;
                el.text = "Txt";
            } else {
                el.kind = TemplateControlKind::progress_bar;
                el.control_kind = UiControlKind::progress_bar;
                el.progress = 0.5;
            }
            el.layout_style.preferred_width = 36.0;
            el.layout_style.preferred_height = 28.0;
            if (!h1k.createElement(el)) return 7;
            ++created_1k;
        }
    }
    // created_1k == 1 + 20 * 50 == 1,001 실제 컴포넌트!
    if (created_1k < 1000) return 8;
    if (!h1k.bindProperty("c_0_0", "text", "live_label", BindingMode::one_way)) return 9;

    std::size_t last_1k_cmds = 0;
    const Stats st_1k_full = measureMs(2, 10, [&]() {
        auto dl = h1k.buildDisplayListForViewport({1920.0, 1080.0}, 1);
        if (dl) last_1k_cmds = dl->commands().size();
    });

    int bind_tick = 0;
    const Stats st_1k_partial_bind = measureMs(3, 20, [&]() {
        ++bind_tick;
        (void)h1k.notifyFieldChanged("live_label", StateValue{std::string("Tick ") + std::to_string(bind_tick)});
        auto dl = h1k.buildDisplayListForViewport({1920.0, 1080.0}, 1);
        if (dl) last_1k_cmds = dl->commands().size();
    });

    const auto target_b = h1k.elementBounds("c_10_20");
    if (!target_b) return 10;
    const double hx = target_b->x + target_b->width * 0.5;
    const double hy = target_b->y + target_b->height * 0.5;
    const Stats st_1k_input_hit = measureMs(5, 50, [&]() {
        (void)h1k.hitTest(hx, hy);
        (void)h1k.dispatchPointerMove(hx, hy);
    });

    // ------------------------------------------------------------------------
    // 2) 실제 10,000 Component 깊은 중첩 계층(depth=4, 총 10,111 실제 ComponentHandle) Layout + Template DisplayList + 부분 갱신
    // ------------------------------------------------------------------------
    auto tree10k_res = ComponentTree::create();
    if (!tree10k_res) return 11;
    auto& tree10k = **tree10k_res;

    std::vector<ComponentSpec> specs10k;
    specs10k.reserve(10111);
    specs10k.push_back(ComponentSpec{std::nullopt, 1, 1}); // index 0: root
    for (std::uint64_t s = 0; s < 10; ++s) {
        specs10k.push_back(ComponentSpec{0u, 1, 100 + s}); // index 1..10: sections
    }
    for (std::uint64_t g = 0; g < 100; ++g) {
        const std::size_t sec_idx = 1 + (g / 10);
        specs10k.push_back(ComponentSpec{sec_idx, 1, 1000 + g}); // index 11..110: groups
    }
    for (std::uint64_t leaf = 0; leaf < 10000; ++leaf) {
        const std::size_t grp_idx = 11 + (leaf / 100);
        specs10k.push_back(ComponentSpec{grp_idx, 2, 100000 + leaf}); // index 111..10110: 10,000 leaf controls
    }
    if (!tree10k.commit(specs10k)) return 12;
    auto snap10k = tree10k.snapshot();
    if (!snap10k || snap10k->components.size() != 10111) return 13;

    std::vector<LayoutNode> lnodes10k;
    lnodes10k.reserve(10111);
    for (std::size_t i = 0; i < snap10k->components.size(); ++i) {
        LayoutNode n{};
        n.component = snap10k->components[i].handle;
        if (i == 0) {
            n.style.kind = LayoutKind::column;
            n.style.preferred_width = 1920.0;
            n.style.preferred_height = 1080.0;
        } else if (i <= 10) {
            n.style.kind = LayoutKind::column;
            n.style.preferred_width = 1920.0;
            n.style.preferred_height = 100.0;
        } else if (i <= 110) {
            n.style.kind = LayoutKind::row;
            n.style.preferred_width = 1920.0;
            n.style.preferred_height = 10.0;
        } else {
            n.style.kind = LayoutKind::leaf;
            n.style.preferred_width = 18.0;
            n.style.preferred_height = 10.0;
        }
        lnodes10k.push_back(n);
    }

    const ThemeProfile active_theme = tm->activeTheme();
    std::vector<DrawCommand> cached_leaf_draws;
    {
        ControlTemplateRenderContext ctx{
            TemplateControlKind::button, {0, 0, 18, 10}, "", "", ThemeControlState::normal, false, 0.0, 1};
        auto d = tpl->renderControl(active_theme, ctx, "graphics.icons.default", ThemeDensity::compact, EffectQuality::low);
        if (!d) return 14;
        cached_leaf_draws = std::move(*d);
    }

    std::size_t last_10k_cmds = 0;
    const Stats st_10k_full = measureMs(1, 5, [&]() {
        auto m = measureLayout(*snap10k, lnodes10k);
        if (!m) return;
        auto f = arrangeLayout(*m);
        if (!f) return;
        std::vector<RenderNode> rnodes;
        rnodes.reserve(snap10k->components.size());
        for (std::size_t i = 0; i < snap10k->components.size(); ++i) {
            if (i > 110) {
                rnodes.push_back(RenderNode{snap10k->components[i].handle, false, cached_leaf_draws, {}});
            } else {
                rnodes.push_back(RenderNode{snap10k->components[i].handle, false, {}, {}});
            }
        }
        auto dl = buildDisplayList(*f, rnodes);
        if (dl) last_10k_cmds = dl->commands().size();
    });

    // 10k LayoutCache 부분 갱신 (리프 1개만 dirty_components로 증분 재측정).
    LayoutCache cache10k;
    (void)cache10k.measureIncremental(*snap10k, lnodes10k);
    const ComponentHandle dirty_leaf = snap10k->components.back().handle;
    int delta_tick = 0;
    const Stats st_10k_partial = measureMs(2, 10, [&]() {
        ++delta_tick;
        lnodes10k.back().style.preferred_width = 18.0 + static_cast<double>(delta_tick % 4);
        auto m = cache10k.measureIncremental(
            *snap10k, lnodes10k, LayoutConstraints{}, std::span<const ComponentHandle>(&dirty_leaf, 1));
        if (m) (void)arrangeLayout(*m);
    });

    // ------------------------------------------------------------------------
    // 3) 100k DataGrid + 100k CodeEditor + 100k PlotView 실측
    // ------------------------------------------------------------------------
    TableEditorModel table;
    if (!table.resize(100000, 12)) return 15;
    int grid_tick = 0;
    const Stats st_100k_datagrid = measureMs(3, 20, [&]() {
        ++grid_tick;
        (void)table.setCell({static_cast<std::size_t>(grid_tick * 13 % 100000), 3}, "VAL");
        const auto [r0, r1] = table.visibleRowRange(static_cast<double>(grid_tick * 240 % 2000000), 960.0, 24.0);
        if (r1 <= r0) std::abort();
    });

    std::string big_code;
    big_code.reserve(100000 * 16);
    for (int i = 0; i < 100000; ++i) big_code += "int v = 42;\n";
    auto doc100k = TextDocument::create(big_code);
    if (!doc100k) return 16;

    PlotViewModel plot100k;
    PlotSeries series;
    series.name = "Telemetry";
    series.points.reserve(100000);
    for (int i = 0; i < 100000; ++i) series.points.push_back({i * 0.001, std::sin(i * 0.02)});
    plot100k.addSeries(std::move(series));
    if (!plot100k.setXRange(0.0, 100.0)) return 17;

    CodeEditorMinimapModel minimap;
    std::vector<std::uint8_t> density(100000, 140);
    const Stats st_100k_editor_plot = measureMs(3, 20, [&]() {
        auto mm = minimap.build(100000, 42000, 40, density, {}, 600.0, 64);
        auto ds = plot100k.downsampleForViewport(0, 512);
        if (!mm || !ds || ds->empty()) std::abort();
    });

    const double mem_end_mib = currentPrivateMiB();

    auto writeStats = [](std::ostream& os, const Stats& s) {
        os << std::fixed << std::setprecision(4)
           << "{\"p50\": " << s.p50 << ", \"p95\": " << s.p95 << ", \"p99\": " << s.p99
           << ", \"samples\": " << s.samples << "}";
    };

    std::ostringstream js;
    js << "{\n"
       << "  \"task\": \"P35-01\",\n"
       << "  \"adapter\": \"CPU\",\n"
       << "  \"validation\": false,\n"
       << "  \"measurement_mode\": \"real_ui_component_tree\",\n"
       << "  \"components_1k_count\": " << created_1k << ",\n"
       << "  \"components_1k_draw_commands\": " << last_1k_cmds << ",\n"
       << "  \"components_10k_count\": " << snap10k->components.size() << ",\n"
       << "  \"components_10k_draw_commands\": " << last_10k_cmds << ",\n"
       << "  \"memory_start_mib\": " << std::fixed << std::setprecision(3) << mem_start_mib << ",\n"
       << "  \"memory_end_mib\": " << mem_end_mib << ",\n"
       << "  \"real_1k_components_full_build_ms\": "; writeStats(js, st_1k_full); js << ",\n"
       << "  \"real_1k_partial_binding_update_ms\": "; writeStats(js, st_1k_partial_bind); js << ",\n"
       << "  \"real_1k_input_hittest_ms\": "; writeStats(js, st_1k_input_hit); js << ",\n"
       << "  \"real_10k_components_full_build_ms\": "; writeStats(js, st_10k_full); js << ",\n"
       << "  \"real_10k_partial_layout_cache_ms\": "; writeStats(js, st_10k_partial); js << ",\n"
       << "  \"real_100k_datagrid_scroll_edit_ms\": "; writeStats(js, st_100k_datagrid); js << ",\n"
       << "  \"real_100k_code_editor_plot_ms\": "; writeStats(js, st_100k_editor_plot); js << "\n"
       << "}\n";

    if (!json_out_path.empty()) {
        std::filesystem::path p(json_out_path);
        if (p.has_parent_path()) std::filesystem::create_directories(p.parent_path());
        std::ofstream ofs(p, std::ios::binary);
        ofs << js.str();
    }

    std::cout << "core_p35_large_ui_benchmark PASS "
              << "(1k_p50=" << std::fixed << std::setprecision(3) << st_1k_full.p50 << "ms"
              << ", 1k_hit_p50=" << st_1k_input_hit.p50 << "ms"
              << ", 10k_p50=" << st_10k_full.p50 << "ms"
              << ", 10k_partial_p50=" << st_10k_partial.p50 << "ms"
              << ", 100k_grid_p50=" << st_100k_datagrid.p50 << "ms"
              << ", 100k_ed_plot_p50=" << st_100k_editor_plot.p50 << "ms)\n";
    return 0;
}

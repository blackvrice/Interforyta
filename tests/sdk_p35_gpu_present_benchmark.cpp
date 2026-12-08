// P35-02: 실제 GPU 프레임 성능 측정 (1080p/4K Native Swapchain Present — Readback 제외,
// CPU vs 순수 GPU Timestamp Query 분리, FPS / 1% Low / DrawCalls / Offscreen Readback 대조).

#include <graphics-ui/core/control_templates.hpp>
#include <graphics-ui/core/official_themes.hpp>
#include <graphics-ui/core/ui_control_runtime.hpp>
#include <graphics-ui/sdk/renderer.hpp>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#undef DrawText

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

namespace core = graphics_ui::core;
namespace sdk = graphics_ui::sdk;

struct Stats {
    double p50{0.0};
    double p95{0.0};
    double p99{0.0};
    double avg{0.0};
    std::size_t samples{0};
};

Stats computeStats(std::vector<double> v) {
    Stats s{};
    s.samples = v.size();
    if (v.empty()) return s;
    double sum = 0.0;
    for (double x : v) sum += x;
    s.avg = sum / static_cast<double>(v.size());
    std::sort(v.begin(), v.end());
    auto at = [&](double q) {
        const double idx = q * static_cast<double>(v.size() - 1);
        return v[static_cast<std::size_t>(std::llround(idx))];
    };
    s.p50 = at(0.50);
    s.p95 = at(0.95);
    s.p99 = at(0.99);
    return s;
}

class HiddenPresentWindow {
public:
    HiddenPresentWindow(std::uint32_t width, std::uint32_t height) {
        RECT rect{0, 0, static_cast<LONG>(width), static_cast<LONG>(height)};
        AdjustWindowRectEx(&rect, WS_OVERLAPPEDWINDOW, FALSE, 0);
        hwnd_ = CreateWindowExW(
            WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, L"STATIC", L"GraphicsUI P35-02 Present Bench",
            WS_OVERLAPPEDWINDOW, 0, 0,
            rect.right - rect.left, rect.bottom - rect.top,
            nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
        if (!hwnd_ || IsWindowVisible(hwnd_)) {
            throw std::runtime_error("숨김 Win32 창 생성 실패");
        }
    }
    ~HiddenPresentWindow() {
        if (hwnd_) DestroyWindow(hwnd_);
    }
    HiddenPresentWindow(const HiddenPresentWindow&) = delete;
    HiddenPresentWindow& operator=(const HiddenPresentWindow&) = delete;
    HWND hwnd() const noexcept { return hwnd_; }

private:
    HWND hwnd_{nullptr};
};

core::DisplayList buildBenchmarkScene(
    std::shared_ptr<core::ThemeManager> tm,
    std::shared_ptr<core::ControlTemplateRegistry> tpl,
    std::uint32_t width,
    std::uint32_t height) {
    auto host_res = core::UiControlHost::create(tm, tpl);
    if (!host_res) throw std::runtime_error("UiControlHost::create failed");
    auto& host = **host_res;

    core::UiElementSpec root{};
    root.id = "benchRoot";
    root.kind = core::TemplateControlKind::card_panel;
    root.control_kind = core::UiControlKind::panel;
    root.focusable = false;
    root.layout_mode = core::UiLayoutMode::flow_column;
    root.layout_style.preferred_width = static_cast<double>(width);
    root.layout_style.preferred_height = static_cast<double>(height);
    root.layout_style.padding = {12.0, 12.0, 12.0, 12.0};
    root.layout_style.gap = 6.0;
    if (!host.createElement(root)) throw std::runtime_error("root create failed");

    // 실제 200개 혼합 컨트롤(버튼/체크박스/텍스트박스/프로그레스바) 구성.
    for (int r = 0; r < 10; ++r) {
        core::UiElementSpec row{};
        row.id = "row_" + std::to_string(r);
        row.parent_id = "benchRoot";
        row.kind = core::TemplateControlKind::card_panel;
        row.control_kind = core::UiControlKind::panel;
        row.focusable = false;
        row.layout_mode = core::UiLayoutMode::flow_row;
        row.layout_style.preferred_width = static_cast<double>(width) - 24.0;
        row.layout_style.preferred_height = 42.0;
        row.layout_style.gap = 6.0;
        if (!host.createElement(row)) throw std::runtime_error("row create failed");

        for (int c = 0; c < 20; ++c) {
            core::UiElementSpec el{};
            el.id = "el_" + std::to_string(r) + "_" + std::to_string(c);
            el.parent_id = row.id;
            const int mod = c % 4;
            if (mod == 0) {
                el.kind = core::TemplateControlKind::button;
                el.control_kind = core::UiControlKind::button;
                el.text = "Action";
            } else if (mod == 1) {
                el.kind = core::TemplateControlKind::check_box;
                el.control_kind = core::UiControlKind::check_box;
                el.text = "Opt";
                el.checked = (c % 2 == 0);
            } else if (mod == 2) {
                el.kind = core::TemplateControlKind::text_box;
                el.control_kind = core::UiControlKind::text_box;
                el.text = "Field";
            } else {
                el.kind = core::TemplateControlKind::progress_bar;
                el.control_kind = core::UiControlKind::progress_bar;
                el.progress = 0.65;
            }
            el.layout_style.preferred_width = 84.0;
            el.layout_style.preferred_height = 32.0;
            if (!host.createElement(el)) throw std::runtime_error("el create failed");
        }
    }

    auto dl = host.buildDisplayListForViewport({static_cast<double>(width), static_cast<double>(height)}, 1);
    if (!dl) throw std::runtime_error("buildDisplayListForViewport failed");
    return std::move(*dl);
}

struct ResolutionBench {
    std::uint32_t width{};
    std::uint32_t height{};
    std::size_t draw_commands{};
    std::uint32_t draw_calls{};
    Stats present_wall_ms{};
    Stats present_cpu_submit_ms{};
    Stats present_call_cpu_ms{};
    Stats gpu_pass_ms{};
    bool has_gpu_timestamp{false};
    double fps_p50{0.0};
    double fps_1pct_low{0.0};
    Stats offscreen_readback_ms{};
};

ResolutionBench measureResolution(
    sdk::Renderer& renderer,
    const core::DisplayList& dl,
    core::RenderColor clear_color,
    std::uint32_t width,
    std::uint32_t height,
    std::size_t warmup,
    std::size_t iters,
    std::size_t offscreen_iters) {
    ResolutionBench res{};
    res.width = width;
    res.height = height;
    res.draw_commands = dl.commands().size();

    HiddenPresentWindow win(width, height);
    auto surf_res = renderer.createSurface(sdk::Win32Surface{win.hwnd(), width, height}, 1.0);
    if (!surf_res) throw std::runtime_error("createSurface failed: " + surf_res.error().message);
    const auto surf = *surf_res;

    const bool gpu_timing_supported = renderer.selection().capabilities.gpu_pass_timing;

    // 1) Warmup.
    for (std::size_t i = 0; i < warmup; ++i) {
        auto r = renderer.presentSurface(surf, dl, clear_color, {1.0, {}}, gpu_timing_supported);
        if (!r) throw std::runtime_error("warmup presentSurface failed: " + r.error().message);
    }

    // 2) Native Swapchain Present (Readback 제외 + GPU Timestamp Query 분리 계측).
    std::vector<double> wall_vals, cpu_vals, pres_vals, gpu_vals;
    wall_vals.reserve(iters);
    cpu_vals.reserve(iters);
    pres_vals.reserve(iters);
    gpu_vals.reserve(iters);

    for (std::size_t i = 0; i < iters; ++i) {
        const auto t0 = std::chrono::steady_clock::now();
        auto r = renderer.presentSurface(surf, dl, clear_color, {1.0, {}}, gpu_timing_supported);
        const auto t1 = std::chrono::steady_clock::now();
        if (!r) throw std::runtime_error("presentSurface failed: " + r.error().message);

        wall_vals.push_back(std::chrono::duration<double, std::milli>(t1 - t0).count());
        cpu_vals.push_back(r->prepare_and_submit_cpu_ms);
        pres_vals.push_back(r->present_call_cpu_ms);
        res.draw_calls = r->statistics.draw_calls;
        if (r->gpu_pass_ms) {
            gpu_vals.push_back(*r->gpu_pass_ms);
            res.has_gpu_timestamp = true;
        }
    }

    res.present_wall_ms = computeStats(wall_vals);
    res.present_cpu_submit_ms = computeStats(cpu_vals);
    res.present_call_cpu_ms = computeStats(pres_vals);
    if (!gpu_vals.empty()) {
        res.gpu_pass_ms = computeStats(gpu_vals);
    }
    if (res.present_wall_ms.p50 > 0.0) res.fps_p50 = 1000.0 / res.present_wall_ms.p50;
    if (res.present_wall_ms.p99 > 0.0) res.fps_1pct_low = 1000.0 / res.present_wall_ms.p99;

    (void)renderer.destroySurface(surf);

    // 3) Offscreen With Readback 대조 (Readback 오버헤드 분리 비교).
    if (offscreen_iters > 0) {
        (void)renderer.render(dl, sdk::OffscreenTarget{width, height, sdk::Format::rgba8_unorm, clear_color});
        std::vector<double> off_vals;
        off_vals.reserve(offscreen_iters);
        for (std::size_t i = 0; i < offscreen_iters; ++i) {
            const auto t0 = std::chrono::steady_clock::now();
            auto out = renderer.render(dl, sdk::OffscreenTarget{width, height, sdk::Format::rgba8_unorm, clear_color});
            const auto t1 = std::chrono::steady_clock::now();
            if (!out) throw std::runtime_error("offscreen render failed: " + out.error().message);
            off_vals.push_back(std::chrono::duration<double, std::milli>(t1 - t0).count());
        }
        res.offscreen_readback_ms = computeStats(off_vals);
    }

    return res;
}

void writeStatsJson(std::ostream& os, const Stats& s) {
    os << std::fixed << std::setprecision(4)
       << "{\"p50\": " << s.p50 << ", \"p95\": " << s.p95 << ", \"p99\": " << s.p99
       << ", \"avg\": " << s.avg << ", \"samples\": " << s.samples << "}";
}

void writeResJson(std::ostream& os, const ResolutionBench& b) {
    os << "{\n"
       << "    \"width\": " << b.width << ", \"height\": " << b.height << ",\n"
       << "    \"draw_commands\": " << b.draw_commands << ", \"draw_calls\": " << b.draw_calls << ",\n"
       << "    \"present_wall_ms\": "; writeStatsJson(os, b.present_wall_ms); os << ",\n"
       << "    \"present_cpu_submit_ms\": "; writeStatsJson(os, b.present_cpu_submit_ms); os << ",\n"
       << "    \"present_call_cpu_ms\": "; writeStatsJson(os, b.present_call_cpu_ms); os << ",\n"
       << "    \"gpu_pass_ms\": ";
    if (b.has_gpu_timestamp) {
        writeStatsJson(os, b.gpu_pass_ms);
    } else {
        os << "null";
    }
    os << ",\n"
       << "    \"fps_p50\": " << std::fixed << std::setprecision(2) << b.fps_p50
       << ", \"fps_1pct_low\": " << b.fps_1pct_low << ",\n"
       << "    \"offscreen_readback_ms\": ";
    if (b.offscreen_readback_ms.samples > 0) {
        writeStatsJson(os, b.offscreen_readback_ms);
    } else {
        os << "null";
    }
    os << "\n  }";
}

} // namespace

int main(int argc, char** argv) {
    bool use_warp = false;
    bool use_validation = false;
    bool run_4k = true;
    std::string json_out_path;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--warp") { use_warp = true; run_4k = false; }
        else if (arg == "--validation") use_validation = true;
        else if (arg == "--include-4k") run_4k = true;
        else if (arg == "--json-out" && i + 1 < argc) json_out_path = argv[++i];
    }

    try {
        auto tm_res = core::ThemeManager::create();
        auto tpl_res = core::ControlTemplateRegistry::create();
        if (!tm_res || !tpl_res) return 1;
        std::shared_ptr<core::ThemeManager> tm = std::move(*tm_res);
        std::shared_ptr<core::ControlTemplateRegistry> tpl = std::move(*tpl_res);
        if (!core::registerAllOfficialThemes(*tm) || !tm->setTheme("fluent2.dark")) return 2;
        const auto bg = tm->activeTheme().colors.background;

        sdk::Options opts{};
        opts.backend = sdk::Backend::d3d12;
        opts.adapter_class = use_warp ? sdk::AdapterClass::software : sdk::AdapterClass::hardware;
        opts.validation = use_validation;
        opts.reuse_upload_buffers = true;
        opts.reuse_command_lists = true;

        auto renderer_res = sdk::Renderer::create(opts);
        if (!renderer_res) {
            std::cerr << "FAIL: Renderer::create: " << renderer_res.error().message << "\n";
            return 3;
        }
        auto& renderer = **renderer_res;
        (void)renderer.registerFont(1, "Segoe UI");

        const auto dl_1080 = buildBenchmarkScene(tm, tpl, 1920, 1080);
        const std::size_t iters_1080 = use_warp ? 6u : 40u;
        const std::size_t off_1080 = use_warp ? 3u : 10u;
        const auto b1080 = measureResolution(renderer, dl_1080, bg, 1920, 1080, 3, iters_1080, off_1080);

        bool has_4k = false;
        ResolutionBench b4k{};
        if (run_4k) {
            const auto dl_4k = buildBenchmarkScene(tm, tpl, 3840, 2160);
            b4k = measureResolution(renderer, dl_4k, bg, 3840, 2160, 3, 30, 6);
            has_4k = true;
        }

        const auto stats = renderer.resourceStatistics();
        if (!stats || stats->active_surfaces != 0 || stats->pending_frames != 0) {
            std::cerr << "FAIL: Surface/frame leak detected at end of benchmark\n";
            return 4;
        }

        std::ostringstream js;
        js << "{\n"
           << "  \"task\": \"P35-02\",\n"
           << "  \"adapter\": \"" << (use_warp ? "WARP" : "Hardware") << "\",\n"
           << "  \"validation\": " << (use_validation ? "true" : "false") << ",\n"
           << "  \"measurement_mode\": \"native_swapchain_present_no_readback\",\n"
           << "  \"gpu_pass_timing_supported\": " << (renderer.selection().capabilities.gpu_pass_timing ? "true" : "false") << ",\n"
           << "  \"res_1080p\": "; writeResJson(js, b1080); js << ",\n"
           << "  \"res_4k\": ";
        if (has_4k) writeResJson(js, b4k); else js << "null";
        js << "\n}\n";

        if (!json_out_path.empty()) {
            std::filesystem::path p(json_out_path);
            if (p.has_parent_path()) std::filesystem::create_directories(p.parent_path());
            std::ofstream ofs(p, std::ios::binary);
            ofs << js.str();
        }

        std::cout << "sdk_p35_gpu_present_benchmark PASS "
                  << "(adapter=" << (use_warp ? "WARP" : "Hardware")
                  << ", validation=" << (use_validation ? "true" : "false")
                  << ", 1080p_wall_p50=" << std::fixed << std::setprecision(3) << b1080.present_wall_ms.p50 << "ms"
                  << ", 1080p_cpu_p50=" << b1080.present_cpu_submit_ms.p50 << "ms"
                  << ", 1080p_gpu_p50=" << (b1080.has_gpu_timestamp ? std::to_string(b1080.gpu_pass_ms.p50) + "ms" : "null")
                  << ", 1080p_fps=" << std::setprecision(1) << b1080.fps_p50
                  << ", 1080p_offscreen_p50=" << std::setprecision(3) << b1080.offscreen_readback_ms.p50 << "ms";
        if (has_4k) {
            std::cout << ", 4k_wall_p50=" << b4k.present_wall_ms.p50 << "ms"
                      << ", 4k_gpu_p50=" << (b4k.has_gpu_timestamp ? std::to_string(b4k.gpu_pass_ms.p50) + "ms" : "null")
                      << ", 4k_fps=" << std::setprecision(1) << b4k.fps_p50
                      << ", 4k_offscreen_p50=" << std::setprecision(3) << b4k.offscreen_readback_ms.p50 << "ms";
        }
        std::cout << ", leaked_surfaces=0)\n";
        return 0;
    } catch (const std::exception& ex) {
        std::cerr << "FAIL: " << ex.what() << "\n";
        return 5;
    }
}

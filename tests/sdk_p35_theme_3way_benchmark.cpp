// P35-05: GCSS/GXML 테마 3-Way 성능 비교 벤치마크 (C++ Built-in vs GCSS Runtime vs .guit v2 Binary AOT).
// 동일 하드웨어에서 Theme Load / Switch / CPU Build / GPU Present Timestamp / Package Size / Hot Reload Latency를 실측한다.

#include <graphics-ui/core/control_templates.hpp>
#include <graphics-ui/core/official_themes.hpp>
#include <graphics-ui/core/resource_compiler.hpp>
#include <graphics-ui/core/theme_package.hpp>
#include <graphics-ui/core/theme_resource_loader.hpp>
#include <graphics-ui/core/ui_control_runtime.hpp>
#include <graphics-ui/sdk/renderer.hpp>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <psapi.h>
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
    std::size_t samples{0};
};

Stats computeStats(std::vector<double> v) {
    Stats s{};
    s.samples = v.size();
    if (v.empty()) return s;
    std::sort(v.begin(), v.end());
    auto at = [&](double q) {
        return v[static_cast<std::size_t>(std::llround(q * static_cast<double>(v.size() - 1)))];
    };
    s.p50 = at(0.50);
    s.p95 = at(0.95);
    s.p99 = at(0.99);
    return s;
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

std::filesystem::path findThemeDir(const std::string& name) {
    std::filesystem::path cur = std::filesystem::current_path();
    for (int i = 0; i < 6; ++i) {
        auto cand = cur / "themes" / "official" / name;
        if (std::filesystem::is_directory(cand)) return cand;
        if (!cur.has_parent_path()) break;
        cur = cur.parent_path();
    }
    return {};
}

std::uintmax_t dirTotalBytes(const std::filesystem::path& dir) {
    std::uintmax_t sum = 0;
    for (const auto& e : std::filesystem::recursive_directory_iterator(dir)) {
        if (e.is_regular_file()) sum += e.file_size();
    }
    return sum;
}

double currentPrivateMiB() noexcept {
    PROCESS_MEMORY_COUNTERS_EX pmc{};
    if (GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&pmc), sizeof(pmc))) {
        return static_cast<double>(pmc.PrivateUsage) / (1024.0 * 1024.0);
    }
    return 0.0;
}

class HiddenBenchWindow {
public:
    HiddenBenchWindow(std::uint32_t w, std::uint32_t h) {
        RECT r{0, 0, static_cast<LONG>(w), static_cast<LONG>(h)};
        AdjustWindowRectEx(&r, WS_OVERLAPPEDWINDOW, FALSE, 0);
        hwnd_ = CreateWindowExW(
            WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, L"STATIC", L"GraphicsUI P35-05 3Way Theme Bench",
            WS_OVERLAPPEDWINDOW, 0, 0, r.right - r.left, r.bottom - r.top,
            nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
        if (!hwnd_ || IsWindowVisible(hwnd_)) throw std::runtime_error("Hidden HWND failed");
    }
    ~HiddenBenchWindow() { if (hwnd_) DestroyWindow(hwnd_); }
    HWND hwnd() const noexcept { return hwnd_; }
private:
    HWND hwnd_{nullptr};
};

void populate100Controls(core::UiControlHost& host) {
    core::UiElementSpec root{};
    root.id = "tRoot"; root.kind = core::TemplateControlKind::card_panel;
    root.control_kind = core::UiControlKind::panel; root.focusable = false;
    root.layout_mode = core::UiLayoutMode::flow_column;
    root.layout_style.preferred_width = 1920.0; root.layout_style.preferred_height = 1080.0;
    if (!host.createElement(root)) throw std::runtime_error("root failed");
    for (int r = 0; r < 10; ++r) {
        core::UiElementSpec row{};
        row.id = "r_" + std::to_string(r); row.parent_id = "tRoot";
        row.kind = core::TemplateControlKind::card_panel;
        row.control_kind = core::UiControlKind::panel; row.focusable = false;
        row.layout_mode = core::UiLayoutMode::flow_row;
        row.layout_style.preferred_width = 1880.0; row.layout_style.preferred_height = 44.0;
        if (!host.createElement(row)) throw std::runtime_error("row failed");
        for (int c = 0; c < 10; ++c) {
            core::UiElementSpec el{};
            el.id = "e_" + std::to_string(r) + "_" + std::to_string(c);
            el.parent_id = row.id;
            el.kind = (c % 2 == 0) ? core::TemplateControlKind::button : core::TemplateControlKind::check_box;
            el.control_kind = (c % 2 == 0) ? core::UiControlKind::button : core::UiControlKind::check_box;
            el.text = "Item";
            el.layout_style.preferred_width = 120.0; el.layout_style.preferred_height = 32.0;
            if (!host.createElement(el)) throw std::runtime_error("el failed");
        }
    }
}

void writeStats(std::ostream& os, const Stats& s) {
    os << std::fixed << std::setprecision(4)
       << "{\"p50\": " << s.p50 << ", \"p95\": " << s.p95 << ", \"p99\": " << s.p99
       << ", \"samples\": " << s.samples << "}";
}

} // namespace

int main(int argc, char** argv) {
    bool use_warp = false;
    bool use_validation = false;
    std::string json_out;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--warp") use_warp = true;
        else if (a == "--validation") use_validation = true;
        else if (a == "--json-out" && i + 1 < argc) json_out = argv[++i];
    }

    try {
        const auto theme_dir = findThemeDir("fluent2.dark");
        if (theme_dir.empty()) throw std::runtime_error("themes/official/fluent2.dark not found");

        auto tm_res = core::ThemeManager::create();
        auto tpl_res = core::ControlTemplateRegistry::create();
        if (!tm_res || !tpl_res) return 1;
        std::shared_ptr<core::ThemeManager> tm = std::move(*tm_res);
        std::shared_ptr<core::ControlTemplateRegistry> tpl = std::move(*tpl_res);
        if (!core::registerAllOfficialThemes(*tm)) return 2;

        // 3-Way 프로파일 준비: C++ Built-in, GCSS Runtime Disk, .guit v2 Binary AOT.
        core::ThemeProfile p_cpp = core::makeFluent2DarkTheme();
        p_cpp.id = "bench.cpp";
        auto gcss_loaded = core::ThemeResourceLoader::loadFromDirectory(theme_dir.string(), *tm);
        if (!gcss_loaded) throw std::runtime_error("loadFromDirectory failed");
        core::ThemeProfile p_gcss = gcss_loaded->profile;
        p_gcss.id = "bench.gcss";

        auto aot_bytes_res = core::compileThemeToBinaryAot(p_gcss);
        if (!aot_bytes_res) throw std::runtime_error("compileThemeToBinaryAot failed");
        const auto aot_bytes = std::move(*aot_bytes_res);
        auto p_aot_res = core::loadThemeFromBinaryAot(aot_bytes);
        if (!p_aot_res) throw std::runtime_error("loadThemeFromBinaryAot failed");
        core::ThemeProfile p_aot = *p_aot_res;
        p_aot.id = "bench.aot";

        if (!tm->registerTheme(p_cpp) || !tm->registerTheme(p_gcss) || !tm->registerTheme(p_aot)) {
            throw std::runtime_error("register 3-way themes failed");
        }

        // Package Size 실측.
        const std::uintmax_t gcss_dir_bytes = dirTotalBytes(theme_dir);
        const std::size_t guit_aot_bytes = aot_bytes.size();

        // 1) Theme Load (C++ vs GCSS Runtime vs .guit AOT).
        const Stats load_cpp = measureMs(5, 50, [&]() {
            volatile auto acc = core::makeFluent2DarkTheme().colors.accent.blue;
            (void)acc;
        });
        const Stats load_gcss = measureMs(2, 20, [&]() {
            auto r = core::ThemeResourceLoader::loadFromDirectory(theme_dir.string(), *tm);
            if (!r) throw std::runtime_error("gcss load failed");
        });
        const Stats load_aot = measureMs(5, 50, [&]() {
            auto r = core::loadThemeFromBinaryAot(aot_bytes);
            if (!r) throw std::runtime_error("aot load failed");
        });

        // 2) Theme Switch.
        const Stats sw_cpp = measureMs(10, 100, [&]() { (void)tm->setTheme("bench.cpp"); });
        const Stats sw_gcss = measureMs(10, 100, [&]() { (void)tm->setTheme("bench.gcss"); });
        const Stats sw_aot = measureMs(10, 100, [&]() { (void)tm->setTheme("bench.aot"); });

        // 3) CPU Style + Template + Layout + DisplayList Build (100 controls).
        auto host_res = core::UiControlHost::create(tm, tpl);
        if (!host_res) return 3;
        auto& host = **host_res;
        populate100Controls(host);

        auto measureCpuBuild = [&](const char* tid) -> Stats {
            (void)tm->setTheme(tid);
            return measureMs(2, 20, [&]() {
                auto dl = host.buildDisplayListForViewport({1920.0, 1080.0}, 1);
                if (!dl || dl->commands().empty()) throw std::runtime_error("buildDisplayList failed");
            });
        };
        const Stats cpu_cpp = measureCpuBuild("bench.cpp");
        const Stats cpu_gcss = measureCpuBuild("bench.gcss");
        const Stats cpu_aot = measureCpuBuild("bench.aot");

        // 4) GPU Frame (1080p Native Swapchain Present + GPU Timestamp Query).
        sdk::Options opts{};
        opts.backend = sdk::Backend::d3d12;
        opts.adapter_class = use_warp ? sdk::AdapterClass::software : sdk::AdapterClass::hardware;
        opts.validation = use_validation;
        opts.reuse_upload_buffers = true;
        opts.reuse_command_lists = true;

        auto renderer_res = sdk::Renderer::create(opts);
        if (!renderer_res) throw std::runtime_error("Renderer::create failed");
        auto& renderer = **renderer_res;
        (void)renderer.registerFont(1, "Segoe UI");

        HiddenBenchWindow win(1920, 1080);
        auto surf_res = renderer.createSurface(sdk::Win32Surface{win.hwnd(), 1920, 1080}, 1.0);
        if (!surf_res) throw std::runtime_error("createSurface failed");
        const auto surf = *surf_res;

        const bool gpu_timing = renderer.selection().capabilities.gpu_pass_timing;
        const std::size_t gpu_iters = use_warp ? 5u : 25u;

        auto measureGpuFrame = [&](const char* tid) -> std::pair<Stats, Stats> {
            (void)tm->setTheme(tid);
            const auto bg = tm->activeTheme().colors.background;
            auto dl = host.buildDisplayListForViewport({1920.0, 1080.0}, 1);
            if (!dl) throw std::runtime_error("dl failed");
            for (int w = 0; w < 2; ++w) {
                if (!renderer.presentSurface(surf, *dl, bg, {1.0, {}}, gpu_timing)) throw std::runtime_error("warmup failed");
            }
            std::vector<double> wall_v, gpu_v;
            wall_v.reserve(gpu_iters);
            gpu_v.reserve(gpu_iters);
            for (std::size_t i = 0; i < gpu_iters; ++i) {
                const auto t0 = std::chrono::steady_clock::now();
                auto rec = renderer.presentSurface(surf, *dl, bg, {1.0, {}}, gpu_timing);
                const auto t1 = std::chrono::steady_clock::now();
                if (!rec) throw std::runtime_error("present failed");
                wall_v.push_back(std::chrono::duration<double, std::milli>(t1 - t0).count());
                if (rec->gpu_pass_ms) gpu_v.push_back(*rec->gpu_pass_ms);
            }
            return {computeStats(wall_v), computeStats(gpu_v)};
        };

        const auto [gpu_wall_cpp, gpu_ts_cpp] = measureGpuFrame("bench.cpp");
        const auto [gpu_wall_gcss, gpu_ts_gcss] = measureGpuFrame("bench.gcss");
        const auto [gpu_wall_aot, gpu_ts_aot] = measureGpuFrame("bench.aot");

        // 5) Hot Reload Latency (GCSS tokens patch -> reload -> rebuild DisplayList).
        const Stats hot_reload = measureMs(2, 10, [&]() {
            auto r = core::ThemeResourceLoader::loadFromDirectory(theme_dir.string(), *tm);
            if (!r) throw std::runtime_error("hot reload failed");
            auto prof = r->profile;
            prof.id = "bench.hotreload";
            (void)tm->registerTheme(prof);
            (void)tm->setTheme("bench.hotreload");
            auto dl = host.buildDisplayListForViewport({1920.0, 1080.0}, 1);
            if (!dl) throw std::runtime_error("hot reload dl failed");
        });

        (void)renderer.destroySurface(surf);
        const auto rstats = renderer.resourceStatistics();
        if (!rstats || rstats->active_surfaces != 0) throw std::runtime_error("surface leak");

        // AOT 회귀 검증: AOT 로드 < 1.0ms 및 AOT CPU 빌드 <= C++ 대비 +25% 이내.
        if (load_aot.p50 > 1.0 || cpu_aot.p50 > cpu_cpp.p50 * 1.25 + 0.1) {
            throw std::runtime_error("AOT theme performance regression exceeded threshold");
        }

        const double mem_mib = currentPrivateMiB();
        if (!json_out.empty()) {
            std::filesystem::path p(json_out);
            if (p.has_parent_path()) std::filesystem::create_directories(p.parent_path());
            std::ofstream ofs(p, std::ios::binary);
            ofs << "{\n"
                << "  \"task\": \"P35-05\",\n"
                << "  \"adapter\": \"" << (use_warp ? "WARP" : "Hardware") << "\",\n"
                << "  \"validation\": " << (use_validation ? "true" : "false") << ",\n"
                << "  \"package_size_bytes\": {\"gcss_dir\": " << gcss_dir_bytes << ", \"guit_aot\": " << guit_aot_bytes << "},\n"
                << "  \"private_memory_mib\": " << std::fixed << std::setprecision(3) << mem_mib << ",\n"
                << "  \"load_ms\": {\"cpp\": "; writeStats(ofs, load_cpp);
            ofs << ", \"gcss_runtime\": "; writeStats(ofs, load_gcss);
            ofs << ", \"guit_aot\": "; writeStats(ofs, load_aot); ofs << "},\n"
                << "  \"switch_ms\": {\"cpp\": "; writeStats(ofs, sw_cpp);
            ofs << ", \"gcss_runtime\": "; writeStats(ofs, sw_gcss);
            ofs << ", \"guit_aot\": "; writeStats(ofs, sw_aot); ofs << "},\n"
                << "  \"cpu_build_100ctrl_ms\": {\"cpp\": "; writeStats(ofs, cpu_cpp);
            ofs << ", \"gcss_runtime\": "; writeStats(ofs, cpu_gcss);
            ofs << ", \"guit_aot\": "; writeStats(ofs, cpu_aot); ofs << "},\n"
                << "  \"gpu_present_wall_1080p_ms\": {\"cpp\": "; writeStats(ofs, gpu_wall_cpp);
            ofs << ", \"gcss_runtime\": "; writeStats(ofs, gpu_wall_gcss);
            ofs << ", \"guit_aot\": "; writeStats(ofs, gpu_wall_aot); ofs << "},\n"
                << "  \"gpu_timestamp_1080p_ms\": {\"cpp\": "; writeStats(ofs, gpu_ts_cpp);
            ofs << ", \"gcss_runtime\": "; writeStats(ofs, gpu_ts_gcss);
            ofs << ", \"guit_aot\": "; writeStats(ofs, gpu_ts_aot); ofs << "},\n"
                << "  \"hot_reload_latency_ms\": "; writeStats(ofs, hot_reload); ofs << "\n"
                << "}\n";
        }

        std::cout << "sdk_p35_theme_3way_benchmark PASS "
                  << "(adapter=" << (use_warp ? "WARP" : "Hardware")
                  << ", load_p50_ms=cpp:" << std::fixed << std::setprecision(4) << load_cpp.p50
                  << "/gcss:" << load_gcss.p50 << "/aot:" << load_aot.p50
                  << ", cpu_p50_ms=cpp:" << cpu_cpp.p50 << "/gcss:" << cpu_gcss.p50 << "/aot:" << cpu_aot.p50
                  << ", gpu_ts_p50_ms=cpp:" << gpu_ts_cpp.p50 << "/gcss:" << gpu_ts_gcss.p50 << "/aot:" << gpu_ts_aot.p50
                  << ", hot_reload_p50=" << hot_reload.p50 << "ms"
                  << ", size=gcss:" << gcss_dir_bytes << "B/aot:" << guit_aot_bytes << "B)\n";
        return 0;
    } catch (const std::exception& ex) {
        std::cerr << "FAIL: " << ex.what() << "\n";
        return 1;
    }
}

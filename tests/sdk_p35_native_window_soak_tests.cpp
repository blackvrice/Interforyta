// P35-03: 실제 Native Window 장시간 안정성(30분+ Soak) 및 리소스 추세 검증 테스트다.
// 숨김 Win32 HWND + D3D12 Swapchain에서 Resize, 최소화/복원, 다중 창/Docking, DPI, Dialog,
// 테마 전환, Device Lost(WARP) 반복 시 메모리 기울기·GDI/USER 핸들·GPU Live Surface를 계측한다.

#include <graphics-ui/core/control_templates.hpp>
#include <graphics-ui/core/dialog_tooltip.hpp>
#include <graphics-ui/core/docking.hpp>
#include <graphics-ui/core/official_themes.hpp>
#include <graphics-ui/core/render_policy.hpp>
#include <graphics-ui/core/ui_control_runtime.hpp>
#include <graphics-ui/sdk/renderer.hpp>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <psapi.h>
#undef DrawText

#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace {

namespace core = graphics_ui::core;
namespace sdk = graphics_ui::sdk;

void require(bool cond, const char* msg) {
    if (!cond) throw std::runtime_error(msg);
}

class HiddenSoakWindow {
public:
    HiddenSoakWindow(std::uint32_t w, std::uint32_t h, const wchar_t* title) {
        RECT rect{0, 0, static_cast<LONG>(w), static_cast<LONG>(h)};
        AdjustWindowRectEx(&rect, WS_OVERLAPPEDWINDOW, FALSE, 0);
        hwnd_ = CreateWindowExW(
            WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, L"STATIC", title,
            WS_OVERLAPPEDWINDOW, 0, 0,
            rect.right - rect.left, rect.bottom - rect.top,
            nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
        require(hwnd_ != nullptr && !IsWindowVisible(hwnd_), "숨김 Win32 창 생성 실패");
    }
    ~HiddenSoakWindow() {
        if (hwnd_) DestroyWindow(hwnd_);
    }
    HiddenSoakWindow(const HiddenSoakWindow&) = delete;
    HiddenSoakWindow& operator=(const HiddenSoakWindow&) = delete;

    void resizeClient(std::uint32_t w, std::uint32_t h) {
        RECT rect{0, 0, static_cast<LONG>(w), static_cast<LONG>(h)};
        AdjustWindowRectEx(&rect, WS_OVERLAPPEDWINDOW, FALSE, 0);
        SetWindowPos(hwnd_, nullptr, 0, 0, rect.right - rect.left, rect.bottom - rect.top,
                     SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    }

    HWND hwnd() const noexcept { return hwnd_; }

private:
    HWND hwnd_{nullptr};
};

struct ResourceSample {
    double elapsed_sec{};
    std::uint64_t cycles{};
    std::uint64_t total_presents{};
    double private_mib{};
    double working_set_mib{};
    std::uint32_t gdi_handles{};
    std::uint32_t user_handles{};
    std::size_t live_surfaces{};
};

ResourceSample captureSample(double elapsed_sec, std::uint64_t cycles, std::uint64_t presents,
                             std::size_t live_surfaces) {
    ResourceSample s{};
    s.elapsed_sec = elapsed_sec;
    s.cycles = cycles;
    s.total_presents = presents;
    s.live_surfaces = live_surfaces;
    PROCESS_MEMORY_COUNTERS_EX pmc{};
    if (GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&pmc), sizeof(pmc))) {
        s.private_mib = static_cast<double>(pmc.PrivateUsage) / (1024.0 * 1024.0);
        s.working_set_mib = static_cast<double>(pmc.WorkingSetSize) / (1024.0 * 1024.0);
    }
    s.gdi_handles = GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS);
    s.user_handles = GetGuiResources(GetCurrentProcess(), GR_USEROBJECTS);
    return s;
}

// 최소자승법 선형 회귀 기울기(MiB / hour) 계산.
double computeSlopeMiBPerHour(const std::vector<ResourceSample>& samples, std::size_t start_idx, bool use_private) {
    if (samples.size() <= start_idx + 1) return 0.0;
    const std::size_t n = samples.size() - start_idx;
    double sum_x = 0.0, sum_y = 0.0, sum_xx = 0.0, sum_xy = 0.0;
    for (std::size_t i = start_idx; i < samples.size(); ++i) {
        const double x = samples[i].elapsed_sec / 3600.0;
        const double y = use_private ? samples[i].private_mib : samples[i].working_set_mib;
        sum_x += x;
        sum_y += y;
        sum_xx += x * x;
        sum_xy += x * y;
    }
    const double denom = static_cast<double>(n) * sum_xx - sum_x * sum_x;
    if (std::abs(denom) < 1e-12) return 0.0;
    return (static_cast<double>(n) * sum_xy - sum_x * sum_y) / denom;
}

} // namespace

int main(int argc, char** argv) {
    bool use_warp = false;
    bool use_validation = false;
    double duration_sec = 1810.0; // 기본 30분 10초 (30분+ 기준 보존)
    double sample_interval_sec = 10.0;
    int sleep_ms_per_cycle = 25;
    std::string json_out;

    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--warp") use_warp = true;
        else if (arg == "--validation") use_validation = true;
        else if (arg == "--duration-sec" && i + 1 < argc) duration_sec = std::stod(argv[++i]);
        else if (arg == "--sample-interval-sec" && i + 1 < argc) sample_interval_sec = std::stod(argv[++i]);
        else if (arg == "--sleep-ms" && i + 1 < argc) sleep_ms_per_cycle = std::stoi(argv[++i]);
        else if (arg == "--json-out" && i + 1 < argc) json_out = argv[++i];
    }

    try {
        auto tm_res = core::ThemeManager::create();
        auto tpl_res = core::ControlTemplateRegistry::create();
        auto dlg_res = core::DialogManager::create();
        const std::array<core::DockPaneId, 3> panes{1, 2, 3};
        auto dock_res = core::DockLayout::create(panes);
        require(tm_res && tpl_res && dlg_res && dock_res, "Core models init failed");

        std::shared_ptr<core::ThemeManager> tm = std::move(*tm_res);
        std::shared_ptr<core::ControlTemplateRegistry> tpl = std::move(*tpl_res);
        auto& dlg_mgr = **dlg_res;
        auto& dock = **dock_res;
        require(core::registerAllOfficialThemes(*tm).has_value() && tm->setTheme("fluent2.dark").has_value(),
                "Official themes init failed");

        auto host_res = core::UiControlHost::create(tm, tpl);
        require(host_res.has_value(), "UiControlHost::create failed");
        auto& host = **host_res;

        core::UiElementSpec root{};
        root.id = "soak_root";
        root.kind = core::TemplateControlKind::card_panel;
        root.control_kind = core::UiControlKind::panel;
        root.focusable = false;
        root.layout_style.preferred_width = 1280.0;
        root.layout_style.preferred_height = 720.0;
        require(host.createElement(root).has_value(), "root failed");

        for (int i = 0; i < 24; ++i) {
            core::UiElementSpec ctrl{};
            ctrl.id = "soak_ctrl_" + std::to_string(i);
            ctrl.parent_id = "soak_root";
            ctrl.kind = (i % 3 == 0) ? core::TemplateControlKind::button
                      : (i % 3 == 1) ? core::TemplateControlKind::check_box
                                     : core::TemplateControlKind::progress_bar;
            ctrl.control_kind = (i % 3 == 0) ? core::UiControlKind::button
                              : (i % 3 == 1) ? core::UiControlKind::check_box
                                             : core::UiControlKind::panel;
            ctrl.text = "Soak Control " + std::to_string(i);
            ctrl.layout_style.preferred_width = 160.0;
            ctrl.layout_style.preferred_height = 32.0;
            require(host.createElement(ctrl).has_value(), "ctrl failed");
        }

        sdk::Options opts{};
        opts.backend = sdk::Backend::d3d12;
        opts.adapter_class = use_warp ? sdk::AdapterClass::software : sdk::AdapterClass::hardware;
        opts.validation = use_validation;
        opts.reuse_upload_buffers = true;
        opts.reuse_command_lists = true;
        opts.enable_device_loss_testing = use_warp;

        auto renderer_res = sdk::Renderer::create(opts);
        require(renderer_res.has_value(), "Renderer::create failed");
        auto& renderer = **renderer_res;
        (void)renderer.registerFont(1, "Segoe UI");

        HiddenSoakWindow main_win(1280, 720, L"GraphicsUI P35-03 Native Soak Main");
        auto main_surf_res = renderer.createSurface(sdk::Win32Surface{main_win.hwnd(), 1280, 720}, 1.0);
        require(main_surf_res.has_value(), "main createSurface failed");
        auto main_surf = *main_surf_res;

        const std::array<std::pair<std::uint32_t, std::uint32_t>, 3> sizes{{{1280, 720}, {1600, 900}, {1024, 640}}};
        const std::array<double, 4> dpis{1.0, 1.25, 1.5, 2.0};
        const std::array<const char*, 6> themes{
            "fluent2.dark", "fluent2.light", "material3.dark",
            "material3.light", "nord.dark", "game_editor.dark"
        };

        core::RenderPolicyController policy(core::RenderPolicyMode::on_demand);
        std::vector<ResourceSample> samples;
        const auto t_start = std::chrono::steady_clock::now();
        double next_sample_sec = 0.0;
        double next_log_sec = 60.0;

        std::uint64_t cycles = 0;
        std::uint64_t total_presents = 0;
        std::uint64_t resize_count = 0;
        std::uint64_t minimize_restore_count = 0;
        std::uint64_t dock_float_cycle_count = 0;
        std::uint64_t dpi_switch_count = 0;
        std::uint64_t dialog_cycle_count = 0;
        std::uint64_t theme_switch_count = 0;
        std::uint64_t device_recovery_count = 0;

        double current_dpi = 1.0;
        std::uint32_t current_w = 1280;
        std::uint32_t current_h = 720;

        auto queryLiveSurfaces = [&]() -> std::size_t {
            const auto st = renderer.resourceStatistics();
            return st ? st->active_surfaces : 0;
        };
        samples.push_back(captureSample(0.0, 0, 0, queryLiveSurfaces()));

        while (true) {
            const double elapsed =
                std::chrono::duration<double>(std::chrono::steady_clock::now() - t_start).count();
            if (elapsed >= duration_sec && cycles >= 10) break;

            // 1. 테마 전환 (매 5 사이클)
            if (cycles % 5 == 0) {
                const char* tid = themes[(cycles / 5) % themes.size()];
                require(tm->setTheme(tid).has_value(), "setTheme failed");
                ++theme_switch_count;
            }

            // 2. DPI 전환 (매 7 사이클)
            if (cycles % 7 == 0) {
                current_dpi = dpis[(cycles / 7) % dpis.size()];
                ++dpi_switch_count;
            }

            // 3. Swapchain Resize (매 11 사이클)
            if (cycles % 11 == 0) {
                const auto [nw, nh] = sizes[(cycles / 11) % sizes.size()];
                if (nw != current_w || nh != current_h) {
                    main_win.resizeClient(nw, nh);
                    require(renderer.resizeSurface(main_surf, nw, nh, current_dpi).has_value(),
                            "resizeSurface failed");
                    current_w = nw;
                    current_h = nh;
                    ++resize_count;
                }
            }

            // 4. 최소화 / 복원 시뮬레이션 (매 13 사이클: 최소화 중 On-Demand Present 0 -> 복원 Present)
            if (cycles % 13 == 0) {
                policy.recordFramePresented();
                require(!policy.shouldRenderFrame(), "minimized idle skip failed");
                policy.markDirty();
                ++minimize_restore_count;
            }

            // 5. Modal Dialog 열기/닫기 (매 6 사이클)
            if (cycles % 6 == 0) {
                core::DialogSpec dspec{};
                dspec.title = "Soak Modal Dialog";
                dspec.modality = core::DialogModality::modal;
                auto opened = dlg_mgr.openDialog(dspec);
                require(opened.has_value(), "DialogManager::openDialog failed");
                require(dlg_mgr.closeDialog(*opened, core::DialogResultKind::accepted).has_value(),
                        "DialogManager::closeDialog failed");
                ++dialog_cycle_count;
            }

            // 6. 다중 창 + Docking Tear-Off Floating -> 보조 Swapchain Present -> 재도킹 및 즉시 파괴 (매 19 사이클)
            if (cycles % 19 == 0) {
                require(dock.undock(2, {100, 100, 480, 320}).has_value(), "dock undock failed");
                {
                    HiddenSoakWindow aux_win(480, 320, L"GraphicsUI P35-03 Floating Aux");
                    auto aux_surf_res = renderer.createSurface(sdk::Win32Surface{aux_win.hwnd(), 480, 320}, current_dpi);
                    require(aux_surf_res.has_value(), "aux createSurface failed");
                    const auto aux_surf = *aux_surf_res;
                    auto aux_dl = host.buildDisplayListForViewport({480.0, 320.0}, 1);
                    require(aux_dl.has_value(), "aux buildDisplayList failed");
                    const auto aux_bg = tm->activeTheme().colors.background;
                    require(renderer.presentSurface(aux_surf, *aux_dl, aux_bg, {current_dpi, {}}, false).has_value(),
                            "aux presentSurface failed");
                    ++total_presents;
                    require(renderer.destroySurface(aux_surf).has_value(), "aux destroySurface failed");
                }
                require(dock.dock(2, 1, core::DockSide::right).has_value(), "dock re-dock failed");
                ++dock_float_cycle_count;
            }

            // 7. WARP Device Lost & Recovery 반복 (매 25 사이클, 최대 3회 스모크/장기 주기적 수행)
            if (use_warp && cycles > 0 && cycles % 25 == 0) {
                require(renderer.removeDeviceForTesting().has_value(), "removeDeviceForTesting failed");
                require(renderer.recoverDevice().has_value(), "recoverDevice failed");
                ++device_recovery_count;
            }

            // 8. 주 Native Window Present
            auto dl = host.buildDisplayListForViewport({static_cast<double>(current_w), static_cast<double>(current_h)}, 1);
            require(dl.has_value(), "main buildDisplayList failed");
            const auto bg = tm->activeTheme().colors.background;
            require(renderer.presentSurface(main_surf, *dl, bg, {current_dpi, {}}, false).has_value(),
                    "main presentSurface failed");
            ++total_presents;
            ++cycles;

            // Win32 메시지 펌프 (비차단)
            MSG msg{};
            while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }

            const double now_sec =
                std::chrono::duration<double>(std::chrono::steady_clock::now() - t_start).count();
            if (now_sec >= next_sample_sec) {
                samples.push_back(captureSample(now_sec, cycles, total_presents, queryLiveSurfaces()));
                next_sample_sec = now_sec + sample_interval_sec;
            }
            if (now_sec >= next_log_sec) {
                const auto& last = samples.back();
                std::cout << "[P35-03 Soak] t=" << std::fixed << std::setprecision(1) << now_sec
                          << "s cycles=" << cycles << " presents=" << total_presents
                          << " priv=" << std::setprecision(2) << last.private_mib << "MiB"
                          << " ws=" << last.working_set_mib << "MiB"
                          << " gdi=" << last.gdi_handles << " user=" << last.user_handles
                          << " live_surf=" << last.live_surfaces << std::endl;
                next_log_sec += 60.0;
            }

            if (sleep_ms_per_cycle > 0) {
                std::this_thread::sleep_for(std::chrono::milliseconds(sleep_ms_per_cycle));
            }
        }

        // 최종 샘플 수집 및 모든 Surface 정리 검증
        const double final_elapsed =
            std::chrono::duration<double>(std::chrono::steady_clock::now() - t_start).count();
        samples.push_back(captureSample(final_elapsed, cycles, total_presents, queryLiveSurfaces()));

        require(renderer.destroySurface(main_surf).has_value(), "main destroySurface failed");
        const std::size_t leaked_surfaces = queryLiveSurfaces();

        // 안정 구간(워밍업 이후: duration >= 120s이면 t >= 60s, 단기 스모크면 후반 50%) 추세 계산
        std::size_t steady_idx = 0;
        if (duration_sec >= 120.0) {
            for (std::size_t i = 0; i < samples.size(); ++i) {
                if (samples[i].elapsed_sec >= 60.0) { steady_idx = i; break; }
            }
        } else {
            steady_idx = samples.size() / 2;
        }
        const double priv_slope_mib_per_hr = computeSlopeMiBPerHour(samples, steady_idx, true);
        const double ws_slope_mib_per_hr = computeSlopeMiBPerHour(samples, steady_idx, false);
        const auto& s_steady = samples[steady_idx];
        const auto& s_final = samples.back();
        const double steady_priv_drift_mib = s_final.private_mib - s_steady.private_mib;
        const int gdi_drift = static_cast<int>(s_final.gdi_handles) - static_cast<int>(s_steady.gdi_handles);
        const int user_drift = static_cast<int>(s_final.user_handles) - static_cast<int>(s_steady.user_handles);

        const bool pass_surfaces = (leaked_surfaces == 0);
        const bool pass_handles = (gdi_drift <= 2 && user_drift <= 2);
        const bool pass_memory = (duration_sec >= 120.0)
            ? (priv_slope_mib_per_hr <= 5.0 || steady_priv_drift_mib <= 5.0)
            : (steady_priv_drift_mib <= 16.0);

        if (!json_out.empty()) {
            const std::filesystem::path out_p(json_out);
            std::filesystem::create_directories(out_p.parent_path());
            std::ofstream ofs(out_p, std::ios::binary);
            ofs << std::fixed << std::setprecision(4);
            ofs << "{\n";
            ofs << "  \"task\": \"P35-03\",\n";
            ofs << "  \"adapter\": \"" << (use_warp ? "WARP" : "Hardware") << "\",\n";
            ofs << "  \"validation\": " << (use_validation ? "true" : "false") << ",\n";
            ofs << "  \"requested_duration_sec\": " << duration_sec << ",\n";
            ofs << "  \"actual_duration_sec\": " << final_elapsed << ",\n";
            ofs << "  \"cycles\": " << cycles << ",\n";
            ofs << "  \"total_presents\": " << total_presents << ",\n";
            ofs << "  \"operations\": {\n";
            ofs << "    \"resize\": " << resize_count << ",\n";
            ofs << "    \"minimize_restore\": " << minimize_restore_count << ",\n";
            ofs << "    \"dock_float_multi_window\": " << dock_float_cycle_count << ",\n";
            ofs << "    \"dpi_switch\": " << dpi_switch_count << ",\n";
            ofs << "    \"dialog_modal\": " << dialog_cycle_count << ",\n";
            ofs << "    \"theme_switch\": " << theme_switch_count << ",\n";
            ofs << "    \"device_recovery\": " << device_recovery_count << "\n";
            ofs << "  },\n";
            ofs << "  \"trend_summary\": {\n";
            ofs << "    \"steady_start_sec\": " << s_steady.elapsed_sec << ",\n";
            ofs << "    \"steady_start_private_mib\": " << s_steady.private_mib << ",\n";
            ofs << "    \"final_private_mib\": " << s_final.private_mib << ",\n";
            ofs << "    \"steady_private_drift_mib\": " << steady_priv_drift_mib << ",\n";
            ofs << "    \"private_slope_mib_per_hour\": " << priv_slope_mib_per_hr << ",\n";
            ofs << "    \"working_set_slope_mib_per_hour\": " << ws_slope_mib_per_hr << ",\n";
            ofs << "    \"steady_start_gdi\": " << s_steady.gdi_handles << ",\n";
            ofs << "    \"final_gdi\": " << s_final.gdi_handles << ",\n";
            ofs << "    \"gdi_drift\": " << gdi_drift << ",\n";
            ofs << "    \"steady_start_user\": " << s_steady.user_handles << ",\n";
            ofs << "    \"final_user\": " << s_final.user_handles << ",\n";
            ofs << "    \"user_drift\": " << user_drift << ",\n";
            ofs << "    \"leaked_surfaces\": " << leaked_surfaces << ",\n";
            ofs << "    \"pass_surfaces\": " << (pass_surfaces ? "true" : "false") << ",\n";
            ofs << "    \"pass_handles\": " << (pass_handles ? "true" : "false") << ",\n";
            ofs << "    \"pass_memory\": " << (pass_memory ? "true" : "false") << "\n";
            ofs << "  },\n";
            ofs << "  \"samples_count\": " << samples.size() << ",\n";
            ofs << "  \"samples\": [\n";
            for (std::size_t i = 0; i < samples.size(); ++i) {
                const auto& s = samples[i];
                ofs << "    {\"t\": " << s.elapsed_sec
                    << ", \"cycles\": " << s.cycles
                    << ", \"presents\": " << s.total_presents
                    << ", \"priv_mib\": " << s.private_mib
                    << ", \"ws_mib\": " << s.working_set_mib
                    << ", \"gdi\": " << s.gdi_handles
                    << ", \"user\": " << s.user_handles
                    << ", \"live_surf\": " << s.live_surfaces << "}"
                    << (i + 1 < samples.size() ? ",\n" : "\n");
            }
            ofs << "  ]\n";
            ofs << "}\n";
        }

        require(pass_surfaces, "GPU live surface leak detected");
        require(pass_handles, "GDI/USER handle drift exceeded threshold");
        require(pass_memory, "Private memory trend exceeded threshold");

        std::cout << "sdk_p35_native_window_soak PASS"
                  << " (adapter=" << (use_warp ? "WARP" : "Hardware")
                  << ", duration=" << std::fixed << std::setprecision(1) << final_elapsed << "s"
                  << ", cycles=" << cycles
                  << ", presents=" << total_presents
                  << ", priv_slope=" << std::setprecision(3) << priv_slope_mib_per_hr << "MiB/h"
                  << ", priv_drift=" << steady_priv_drift_mib << "MiB"
                  << ", gdi_drift=" << gdi_drift
                  << ", user_drift=" << user_drift
                  << ", leaked_surfaces=" << leaked_surfaces
                  << ", device_recovery=" << device_recovery_count << ")\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "sdk_p35_native_window_soak FAIL: " << e.what() << "\n";
        return 1;
    }
}

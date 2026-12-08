// P35-04: Idle 및 렌더링 정책(On-Demand / Continuous / Hybrid) GPU Present Count 실측 검증 테스트다.

#include <graphics-ui/core/control_templates.hpp>
#include <graphics-ui/core/official_themes.hpp>
#include <graphics-ui/core/render_policy.hpp>
#include <graphics-ui/core/ui_control_runtime.hpp>
#include <graphics-ui/sdk/renderer.hpp>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#undef DrawText

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>

namespace {

namespace core = graphics_ui::core;
namespace sdk = graphics_ui::sdk;

void require(bool cond, const char* msg) {
    if (!cond) throw std::runtime_error(msg);
}

class HiddenPolicyWindow {
public:
    HiddenPolicyWindow(std::uint32_t w, std::uint32_t h) {
        RECT rect{0, 0, static_cast<LONG>(w), static_cast<LONG>(h)};
        AdjustWindowRectEx(&rect, WS_OVERLAPPEDWINDOW, FALSE, 0);
        hwnd_ = CreateWindowExW(
            WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, L"STATIC", L"GraphicsUI P35-04 Render Policy",
            WS_OVERLAPPEDWINDOW, 0, 0,
            rect.right - rect.left, rect.bottom - rect.top,
            nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
        require(hwnd_ != nullptr && !IsWindowVisible(hwnd_), "숨김 Win32 창 생성 실패");
    }
    ~HiddenPolicyWindow() {
        if (hwnd_) DestroyWindow(hwnd_);
    }
    HWND hwnd() const noexcept { return hwnd_; }

private:
    HWND hwnd_{nullptr};
};

} // namespace

int main(int argc, char** argv) {
    bool use_warp = false;
    bool use_validation = false;
    std::string json_out;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--warp") use_warp = true;
        else if (arg == "--validation") use_validation = true;
        else if (arg == "--json-out" && i + 1 < argc) json_out = argv[++i];
    }

    try {
        auto tm_res = core::ThemeManager::create();
        auto tpl_res = core::ControlTemplateRegistry::create();
        require(tm_res && tpl_res, "Core init failed");
        std::shared_ptr<core::ThemeManager> tm = std::move(*tm_res);
        std::shared_ptr<core::ControlTemplateRegistry> tpl = std::move(*tpl_res);
        require(core::registerAllOfficialThemes(*tm).has_value() && tm->setTheme("fluent2.dark").has_value(),
                "Theme init failed");

        auto host_res = core::UiControlHost::create(tm, tpl);
        require(host_res.has_value(), "UiControlHost::create failed");
        auto& host = **host_res;

        core::UiElementSpec root{};
        root.id = "pr"; root.kind = core::TemplateControlKind::card_panel;
        root.control_kind = core::UiControlKind::panel; root.focusable = false;
        root.layout_style.preferred_width = 640.0; root.layout_style.preferred_height = 360.0;
        core::UiElementSpec btn{};
        btn.id = "pb"; btn.parent_id = "pr"; btn.kind = core::TemplateControlKind::button;
        btn.control_kind = core::UiControlKind::button; btn.text = "Policy";
        btn.layout_style.preferred_width = 160.0; btn.layout_style.preferred_height = 36.0;
        require(host.createElement(root).has_value() && host.createElement(btn).has_value(), "elements failed");

        sdk::Options opts{};
        opts.backend = sdk::Backend::d3d12;
        opts.adapter_class = use_warp ? sdk::AdapterClass::software : sdk::AdapterClass::hardware;
        opts.validation = use_validation;
        opts.reuse_upload_buffers = true;
        opts.reuse_command_lists = true;

        auto renderer_res = sdk::Renderer::create(opts);
        require(renderer_res.has_value(), "Renderer::create failed");
        auto& renderer = **renderer_res;
        (void)renderer.registerFont(1, "Segoe UI");

        HiddenPolicyWindow win(640, 360);
        auto surf_res = renderer.createSurface(sdk::Win32Surface{win.hwnd(), 640, 360}, 1.0);
        require(surf_res.has_value(), "createSurface failed");
        const auto surf = *surf_res;
        const auto bg = tm->activeTheme().colors.background;

        std::uint64_t actual_gpu_presents = 0;
        auto doPresent = [&]() {
            auto dl = host.buildDisplayListForViewport({640.0, 360.0}, 1);
            require(dl.has_value(), "buildDisplayList failed");
            auto rec = renderer.presentSurface(surf, *dl, bg, {1.0, {}}, false);
            require(rec.has_value(), "presentSurface failed");
            ++actual_gpu_presents;
        };

        // --------------------------------------------------------------------
        // A) On-Demand: 초기 1회 Present -> 30틱 유휴(Present=0) -> 입력 1회(Present+1) -> 20틱 유휴(Present=0)
        // --------------------------------------------------------------------
        core::RenderPolicyController policy(core::RenderPolicyMode::on_demand);
        if (policy.beginTick()) { doPresent(); policy.recordFramePresented(); }
        require(actual_gpu_presents == 1 && policy.metrics().currently_idle, "On-Demand initial present failed");

        const auto idle_start_t0 = std::chrono::steady_clock::now();
        const std::uint64_t pres_before_idle = actual_gpu_presents;
        for (int i = 0; i < 30; ++i) {
            if (policy.beginTick()) { doPresent(); policy.recordFramePresented(); }
        }
        const double on_demand_idle_30ticks_ms =
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - idle_start_t0).count();
        const std::uint64_t on_demand_idle_present_delta = actual_gpu_presents - pres_before_idle;
        require(on_demand_idle_present_delta == 0, "On-Demand idle must produce 0 GPU presents");

        // 입력 발생 -> 정확히 1회 Present 후 다시 Idle 복귀.
        policy.markDirty();
        if (policy.beginTick()) { doPresent(); policy.recordFramePresented(); }
        for (int i = 0; i < 20; ++i) {
            if (policy.beginTick()) { doPresent(); policy.recordFramePresented(); }
        }
        const auto m_ondemand = policy.metrics();
        require(m_ondemand.present_count == 2 && m_ondemand.idle_ticks_skipped == 50 && m_ondemand.currently_idle,
                "On-Demand metrics mismatch");

        // --------------------------------------------------------------------
        // B) Continuous: 12틱 연속 Present (idle_ticks_skipped == 0)
        // --------------------------------------------------------------------
        policy.setMode(core::RenderPolicyMode::continuous);
        policy.resetMetrics();
        const std::uint64_t cont_before = actual_gpu_presents;
        for (int i = 0; i < 12; ++i) {
            if (policy.beginTick()) { doPresent(); policy.recordFramePresented(); }
        }
        const auto m_cont = policy.metrics();
        require(m_cont.present_count == 12 && (actual_gpu_presents - cont_before) == 12 &&
                    m_cont.idle_ticks_skipped == 0 && !m_cont.currently_idle,
                "Continuous policy mismatch");

        // --------------------------------------------------------------------
        // C) Hybrid: 애니메이션 활성 8틱 연속 Present -> 애니메이션 종료 후 25틱 Idle(Present=0) 자동 복귀
        // --------------------------------------------------------------------
        policy.setMode(core::RenderPolicyMode::hybrid);
        policy.resetMetrics();
        policy.setActiveAnimationCount(1);
        const std::uint64_t hyb_anim_before = actual_gpu_presents;
        for (int i = 0; i < 8; ++i) {
            if (policy.beginTick()) { doPresent(); policy.recordFramePresented(); }
        }
        const std::uint64_t hyb_anim_presents = actual_gpu_presents - hyb_anim_before;
        require(hyb_anim_presents == 8, "Hybrid active animation must render continuously");

        policy.setActiveAnimationCount(0);
        const std::uint64_t hyb_idle_before = actual_gpu_presents;
        for (int i = 0; i < 25; ++i) {
            if (policy.beginTick()) { doPresent(); policy.recordFramePresented(); }
        }
        const std::uint64_t hyb_idle_delta = actual_gpu_presents - hyb_idle_before;
        const auto m_hyb = policy.metrics();
        require(hyb_idle_delta == 0 && m_hyb.idle_ticks_skipped == 25 && m_hyb.currently_idle,
                "Hybrid post-animation idle must return to Present=0");

        require(renderer.destroySurface(surf).has_value(), "destroySurface failed");
        const auto rstats = renderer.resourceStatistics();
        require(rstats && rstats->active_surfaces == 0 && rstats->pending_frames == 0, "leaked surfaces");

        if (!json_out.empty()) {
            std::filesystem::path p(json_out);
            if (p.has_parent_path()) std::filesystem::create_directories(p.parent_path());
            std::ofstream ofs(p, std::ios::binary);
            ofs << "{\n"
                << "  \"task\": \"P35-04\",\n"
                << "  \"adapter\": \"" << (use_warp ? "WARP" : "Hardware") << "\",\n"
                << "  \"validation\": " << (use_validation ? "true" : "false") << ",\n"
                << "  \"on_demand\": {\"presents\": " << m_ondemand.present_count
                << ", \"idle_ticks_skipped\": " << m_ondemand.idle_ticks_skipped
                << ", \"idle_present_delta\": " << on_demand_idle_present_delta
                << ", \"idle_30ticks_cpu_ms\": " << std::fixed << std::setprecision(4) << on_demand_idle_30ticks_ms << "},\n"
                << "  \"continuous\": {\"presents\": " << m_cont.present_count
                << ", \"idle_ticks_skipped\": " << m_cont.idle_ticks_skipped << "},\n"
                << "  \"hybrid\": {\"anim_presents\": " << hyb_anim_presents
                << ", \"post_anim_idle_present_delta\": " << hyb_idle_delta
                << ", \"idle_ticks_skipped\": " << m_hyb.idle_ticks_skipped
                << ", \"returned_to_idle\": true},\n"
                << "  \"total_gpu_presents\": " << actual_gpu_presents << ",\n"
                << "  \"leaked_surfaces\": 0\n"
                << "}\n";
        }

        std::cout << "sdk_p35_render_policy_idle PASS "
                  << "(adapter=" << (use_warp ? "WARP" : "Hardware")
                  << ", validation=" << (use_validation ? "true" : "false")
                  << ", on_demand_idle_presents=0, continuous_presents=12/12"
                  << ", hybrid_anim_presents=8, hybrid_post_idle_presents=0, leaked_surfaces=0)\n";
        return 0;
    } catch (const std::exception& ex) {
        std::cerr << "FAIL: " << ex.what() << "\n";
        return 1;
    }
}

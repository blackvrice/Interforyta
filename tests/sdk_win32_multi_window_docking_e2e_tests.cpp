// P33-04: 실제 OS Native Multi-Window(다중 Win32 HWND + D3D12 Swapchain) 및 Docking 교차 창 드래그·
// Dock Preview·재도킹·Auto-Hide·멀티 DPI·창별 테마·Device Lost/Recovery 0 누수 실기 검증 테스트다.

#include <graphics-ui/core/component_tree.hpp>
#include <graphics-ui/core/control_templates.hpp>
#include <graphics-ui/core/docking.hpp>
#include <graphics-ui/core/layout.hpp>
#include <graphics-ui/core/official_themes.hpp>
#include <graphics-ui/core/render.hpp>
#include <graphics-ui/sdk/renderer.hpp>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#undef DrawText

#include <array>
#include <cstdint>
#include <iostream>
#include <memory>
#include <set>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {

namespace core = graphics_ui::core;
namespace sdk = graphics_ui::sdk;

void require(bool condition, std::string_view message) {
    if (!condition) throw std::runtime_error(std::string(message));
}

template<class T>
T must(sdk::Result<T> r, std::string_view label) {
    if (!r) throw std::runtime_error(std::string(label) + ": " + r.error().message);
    if constexpr (!std::is_void_v<T>) return std::move(*r);
}

// 전경 창을 띄우지 않는 숨김 Win32 창 RAII 래퍼다.
class HiddenDockWindow {
public:
    HiddenDockWindow(std::uint32_t width, std::uint32_t height, const wchar_t* title) {
        RECT rect{0, 0, static_cast<LONG>(width), static_cast<LONG>(height)};
        AdjustWindowRectEx(&rect, WS_OVERLAPPEDWINDOW, FALSE, 0);
        hwnd_ = CreateWindowExW(
            WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, L"STATIC", title,
            WS_OVERLAPPEDWINDOW, 0, 0,
            rect.right - rect.left, rect.bottom - rect.top,
            nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
        require(hwnd_ != nullptr && !IsWindowVisible(hwnd_), "숨김 Win32 HWND 생성 실패");
    }

    ~HiddenDockWindow() {
        if (hwnd_) DestroyWindow(hwnd_);
    }

    HiddenDockWindow(const HiddenDockWindow&) = delete;
    HiddenDockWindow& operator=(const HiddenDockWindow&) = delete;

    HWND hwnd() const noexcept { return hwnd_; }

private:
    HWND hwnd_{nullptr};
};

std::uint64_t hashImage(const sdk::OffscreenImage& img) noexcept {
    std::uint64_t h = 14695981039346656037ULL;
    for (const auto& px : img.pixels) {
        h ^= px.red;   h *= 1099511628211ULL;
        h ^= px.green; h *= 1099511628211ULL;
        h ^= px.blue;  h *= 1099511628211ULL;
        h ^= px.alpha; h *= 1099511628211ULL;
    }
    return h;
}

core::DisplayList buildDockWindowScene(
    const core::ThemeProfile& theme,
    const core::ControlTemplateRegistry& tpl,
    double logical_w,
    double logical_h,
    std::string_view title,
    bool dock_preview,
    bool autohide_overlay) {
    auto tree = core::ComponentTree::create().value();
    const core::ComponentSpec root_spec{std::nullopt, 1, 1};
    require(tree->commit(std::span<const core::ComponentSpec>(&root_spec, 1)).has_value(), "tree commit 실패");
    const auto snap = tree->snapshot().value();
    const auto root = snap.components.front().handle;

    core::LayoutNode lnode{};
    lnode.component = root;
    lnode.style.preferred_width = logical_w;
    lnode.style.preferred_height = logical_h;
    const auto measured = core::measureLayout(snap, std::span<const core::LayoutNode>(&lnode, 1)).value();
    const auto frame = core::arrangeLayout(measured).value();

    std::vector<core::DrawCommand> draws;
    draws.push_back(core::FillRect{{0.0, 0.0, logical_w, logical_h}, theme.colors.background});
    draws.push_back(core::FillRect{{0.0, 0.0, logical_w, 28.0}, theme.colors.surface_elevated});

    const core::ControlTemplateRenderContext btn_ctx{
        core::TemplateControlKind::button,
        core::LayoutRect{12.0, 36.0, 128.0, 32.0},
        std::string(title), "check", core::ThemeControlState::normal, false, 0.0, 1
    };
    auto btn_draws = tpl.renderControl(theme, btn_ctx, "graphics.icons.default", core::ThemeDensity::standard, core::EffectQuality::high);
    require(btn_draws.has_value(), "템플릿 버튼 렌더 실패");
    draws.insert(draws.end(), btn_draws->begin(), btn_draws->end());

    if (dock_preview) {
        // 우측 Dock Preview 하이라이트 오버레이.
        draws.push_back(core::FillRect{
            {logical_w * 0.5, 32.0, logical_w * 0.5 - 8.0, logical_h - 40.0},
            core::RenderColor{theme.colors.accent.red, theme.colors.accent.green, theme.colors.accent.blue, 140}});
    }
    if (autohide_overlay) {
        // 좌측 Auto-Hide 확장 패널 오버레이.
        draws.push_back(core::FillRect{
            {0.0, 28.0, 80.0, logical_h - 28.0}, theme.colors.accent});
    }

    core::RenderNode rnode{root, false, draws, {}};
    auto dl = core::buildDisplayList(frame, std::span<const core::RenderNode>(&rnode, 1));
    require(dl.has_value(), "DisplayList 빌드 실패");
    return std::move(*dl);
}

void runE2ESuite(sdk::AdapterClass adapter_class, bool validation) {
    auto tm = core::ThemeManager::create().value();
    auto tpl = core::ControlTemplateRegistry::create().value();
    auto dock = core::DockLayout::create(std::array<core::DockPaneId, 4>{101, 102, 103, 104}).value();
    require(core::registerAllOfficialThemes(*tm).has_value(), "공식 테마 등록 실패");

    // 창별 테마 & 멀티 모니터 DPI 설정.
    require(dock->setWindowThemeOverride(0, "fluent2.dark").has_value(), "main theme override 실패");
    require(dock->setWindowThemeOverride(102, "material3.light").has_value(), "pane 102 theme override 실패");
    require(dock->setWindowThemeOverride(104, "nord.dark").has_value(), "pane 104 theme override 실패");
    require(dock->setWindowDpiScale(0, 1.0).has_value(), "main DPI 실패");
    require(dock->setWindowDpiScale(102, 1.5).has_value(), "pane 102 DPI 실패");
    require(dock->setWindowDpiScale(104, 2.0).has_value(), "pane 104 DPI 실패");

    sdk::Options opts{};
    opts.backend = sdk::Backend::d3d12;
    opts.adapter_class = adapter_class;
    opts.validation = validation;
    opts.enable_device_loss_testing = (adapter_class == sdk::AdapterClass::software);

    auto renderer = must(sdk::Renderer::create(opts), "Renderer::create");
    (void)renderer->registerFont(1, "Segoe UI");
    require(renderer->selection().capabilities.surface_frames, "surface_frames 미지원");

    const auto init_stats = must(renderer->resourceStatistics(), "init stats");
    require(init_stats.active_surfaces == 0, "초기 active_surfaces != 0");

    auto getTheme = [&](core::DockPaneId win_pane) -> core::ThemeProfile {
        const auto tid = dock->effectiveWindowTheme(win_pane, "graphics.modern.dark").value();
        require(tm->setTheme(tid).has_value(), "setTheme 실패: " + tid);
        return tm->activeTheme();
    };

    // 1) Main Win32 HWND + D3D12 Swapchain Surface (320x200 @ 1.0x DPI).
    HiddenDockWindow main_win(320, 200, L"GraphicsUI Main Dock Window");
    const auto surf_main = must(renderer->createSurface(sdk::Win32Surface{main_win.hwnd(), 320, 200}, 1.0), "createSurface main");
    const auto main_theme = getTheme(0);
    const auto dl_main_base = buildDockWindowScene(main_theme, *tpl, 320.0, 200.0, "Main", false, false);
    const auto img_main_base = must(renderer->finishFrame(must(
        renderer->submitSurfaceFrame(surf_main, dl_main_base, main_theme.colors.background, {1.0, {}}), "submit main")), "finish main");
    const auto h_main_base = hashImage(img_main_base);

    // 2) 탭 드래그 -> 실제 OS Floating Window 1 (pane 102, 1.5x DPI -> 360x240, material3.light).
    require(dock->beginDrag(102).has_value(), "beginDrag 102 실패");
    require(dock->completeDragToFloating({80, 90, 240, 160}).has_value(), "completeDragToFloating 102 실패");

    auto float_win_1 = std::make_unique<HiddenDockWindow>(360, 240, L"GraphicsUI Floating Pane 102");
    const auto surf_float_1 = must(renderer->createSurface(sdk::Win32Surface{float_win_1->hwnd(), 360, 240}, 1.5), "createSurface float 1");
    const auto float1_theme = getTheme(102);
    const auto dl_float_1 = buildDockWindowScene(float1_theme, *tpl, 240.0, 160.0, "Pane 102", false, false);
    const auto img_float_1 = must(renderer->finishFrame(must(
        renderer->submitSurfaceFrame(surf_float_1, dl_float_1, float1_theme.colors.background, {1.5, {}}), "submit float 1")), "finish float 1");
    require(img_float_1.width == 360 && img_float_1.height == 240, "Floating 1 1.5x 물리 해상도 불일치");
    require(hashImage(img_float_1) != h_main_base, "창별 테마 픽셀 해시 충돌");

    // 3) 두 번째 Floating Window (pane 104, 2.0x DPI -> 320x200, nord.dark) + Dock Preview 렌더링.
    require(dock->beginDrag(104).has_value(), "beginDrag 104 실패");
    require(dock->completeDragToFloating({420, 90, 160, 100}).has_value(), "completeDragToFloating 104 실패");

    auto float_win_2 = std::make_unique<HiddenDockWindow>(320, 200, L"GraphicsUI Floating Pane 104");
    const auto surf_float_2 = must(renderer->createSurface(sdk::Win32Surface{float_win_2->hwnd(), 320, 200}, 2.0), "createSurface float 2");
    require(must(renderer->resourceStatistics(), "stats 3 wins").active_surfaces == 3, "3개 동시 Surface 수 불일치");

    const auto float2_theme = getTheme(104);
    const auto dl_float_2 = buildDockWindowScene(float2_theme, *tpl, 160.0, 100.0, "Pane 104", false, false);
    const auto img_float_2 = must(renderer->finishFrame(must(
        renderer->submitSurfaceFrame(surf_float_2, dl_float_2, float2_theme.colors.background, {2.0, {}}), "submit float 2")), "finish float 2");
    require(img_float_2.width == 320 && img_float_2.height == 200, "Floating 2 2.0x 물리 해상도 불일치");

    // Dock Preview 오버레이 렌더링 (드래그 중 우측 도킹 미리보기).
    const auto dl_main_preview = buildDockWindowScene(main_theme, *tpl, 320.0, 200.0, "Main", true, false);
    const auto img_main_preview = must(renderer->finishFrame(must(
        renderer->submitSurfaceFrame(surf_main, dl_main_preview, main_theme.colors.background, {1.0, {}}), "submit preview")), "finish preview");
    require(hashImage(img_main_preview) != h_main_base, "Dock Preview 픽셀 변화 없음");

    // 4) 재도킹 -> Floating Window Swapchain/HWND 즉시 파괴.
    require(dock->beginDrag(102).has_value(), "re-dock beginDrag 102 실패");
    require(dock->completeDragToDock(101, core::DockSide::right).has_value(), "re-dock 102 실패");
    must(renderer->destroySurface(surf_float_1), "destroySurface float 1");
    float_win_1.reset();
    require(must(renderer->resourceStatistics(), "stats 2 wins").active_surfaces == 2, "재도킹 후 active_surfaces != 2");

    // 5) Auto-Hide 등록 -> 확장 오버레이 렌더링 -> 축소.
    require(dock->setAutoHide(103, core::DockAutoHideEdge::left).has_value(), "setAutoHide 103 실패");
    require(dock->expandAutoHide(103).has_value(), "expandAutoHide 103 실패");
    const auto dl_main_autohide = buildDockWindowScene(main_theme, *tpl, 320.0, 200.0, "Main", false, true);
    const auto img_main_autohide = must(renderer->finishFrame(must(
        renderer->submitSurfaceFrame(surf_main, dl_main_autohide, main_theme.colors.background, {1.0, {}}), "submit autohide")), "finish autohide");
    require(hashImage(img_main_autohide) != h_main_base, "Auto-Hide 오버레이 픽셀 변화 없음");
    require(dock->collapseAutoHide().has_value(), "collapseAutoHide 실패");

    // 6) Device Lost / Recovery 실기 검증 (지원 어댑터: WARP Owned Renderer).
    bool device_recovery_verified = false;
    if (renderer->selection().capabilities.device_recovery &&
        renderer->selection().capabilities.device_loss_testing) {
        // 2개 활성 Surface(main + float_2) 상태에서 기준 픽셀 확보.
        const auto ref_main = must(renderer->finishFrame(must(
            renderer->submitSurfaceFrame(surf_main, dl_main_base, main_theme.colors.background, {1.0, {}}), "ref main")), "finish ref main");
        const auto ref_f2 = must(renderer->finishFrame(must(
            renderer->submitSurfaceFrame(surf_float_2, dl_float_2, float2_theme.colors.background, {2.0, {}}), "ref f2")), "finish ref f2");

        must(renderer->removeDeviceForTesting(), "removeDeviceForTesting");
        auto lost_res = renderer->submitSurfaceFrame(surf_main, dl_main_base, main_theme.colors.background, {1.0, {}});
        require(!lost_res && lost_res.error().code == sdk::ErrorCode::device_lost, "device_lost 미보고");

        must(renderer->recoverDevice(), "recoverDevice");
        const auto rec_stats = must(renderer->resourceStatistics(), "post-recovery stats");
        require(rec_stats.device_generation == 2 && rec_stats.active_surfaces == 2 && rec_stats.pending_frames == 0,
                "복구 후 세대/Surface/pending 상태 불일치");
        require(must(renderer->surfaceState(surf_main), "main state").session_generation == 2 &&
                must(renderer->surfaceState(surf_float_2), "f2 state").session_generation == 2,
                "복구 후 Surface session_generation 불일치");

        const auto rec_main = must(renderer->finishFrame(must(
            renderer->submitSurfaceFrame(surf_main, dl_main_base, main_theme.colors.background, {1.0, {}}), "rec main")), "finish rec main");
        const auto rec_f2 = must(renderer->finishFrame(must(
            renderer->submitSurfaceFrame(surf_float_2, dl_float_2, float2_theme.colors.background, {2.0, {}}), "rec f2")), "finish rec f2");
        require(rec_main.pixels == ref_main.pixels && rec_f2.pixels == ref_f2.pixels,
                "Device Lost 복구 후 다중 창 픽셀 불일치");
        device_recovery_verified = true;
    }

    // 7) 잔여 Floating 창 재도킹 + 모든 Surface 파괴 -> 0 누수 검증.
    require(dock->beginDrag(104).has_value(), "re-dock beginDrag 104 실패");
    require(dock->completeDragToDock(101, core::DockSide::bottom).has_value(), "re-dock 104 실패");
    must(renderer->destroySurface(surf_float_2), "destroySurface float 2");
    float_win_2.reset();
    must(renderer->destroySurface(surf_main), "destroySurface main");

    const auto final_stats = must(renderer->resourceStatistics(), "final stats");
    require(final_stats.active_surfaces == 0 && final_stats.pending_frames == 0, "종료 시 Surface/Frame 누수 감지");

    std::cout << "sdk_win32_multi_window_docking_e2e PASS "
              << "(adapter=" << (adapter_class == sdk::AdapterClass::software ? "WARP" : "Hardware")
              << ", validation=" << (validation ? "true" : "false")
              << ", max_hwnd_surfaces=3, per_window_themes=3, multi_dpi=1.0/1.5/2.0"
              << ", dock_preview=true, autohide=true"
              << ", device_recovery=" << (device_recovery_verified ? "true" : "n/a")
              << ", leaked_surfaces=0)\n";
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
    try {
        runE2ESuite(use_warp ? sdk::AdapterClass::software : sdk::AdapterClass::hardware, use_validation);
        return 0;
    } catch (const std::exception& ex) {
        std::cerr << "FAIL: " << ex.what() << "\n";
        return 1;
    }
}

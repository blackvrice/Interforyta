// Windows D3D12 다중 Surface/Swapchain 독립 세션·세대·Zero-Extent·Multi-In-Flight 검증 테스트 (P11-20 / P11-07 Win32 D3D12 범위)
#include <graphics-ui/core/render.hpp>
#include <graphics-ui/sdk/renderer.hpp>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#undef DrawText

#include <array>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

namespace core = graphics_ui::core;
namespace sdk = graphics_ui::sdk;

void require(bool condition, std::string_view message) {
    if (!condition) throw std::runtime_error(std::string(message));
}

// 숨김 Win32 창 RAII 래퍼 (전경 창 조작 없이 격리 검증)
class HiddenWindow {
public:
    HiddenWindow(std::uint32_t width, std::uint32_t height) {
        RECT rect{0, 0, static_cast<LONG>(width), static_cast<LONG>(height)};
        AdjustWindowRectEx(&rect, WS_OVERLAPPEDWINDOW, FALSE, 0);
        hwnd_ = CreateWindowExW(
            WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, L"STATIC", L"GraphicsUI Multi-Surface Test",
            WS_OVERLAPPEDWINDOW, 0, 0,
            rect.right - rect.left, rect.bottom - rect.top,
            nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
        require(hwnd_ != nullptr && !IsWindowVisible(hwnd_), "숨김 Win32 창 생성 실패");
    }

    ~HiddenWindow() {
        if (hwnd_) DestroyWindow(hwnd_);
    }

    HiddenWindow(const HiddenWindow&) = delete;
    HiddenWindow& operator=(const HiddenWindow&) = delete;

    void resizeClient(std::uint32_t width, std::uint32_t height) {
        RECT rect{0, 0, static_cast<LONG>(width), static_cast<LONG>(height)};
        AdjustWindowRectEx(&rect, WS_OVERLAPPEDWINDOW, FALSE, 0);
        SetWindowPos(hwnd_, nullptr, 0, 0, rect.right - rect.left, rect.bottom - rect.top,
                     SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    }

    HWND hwnd() const noexcept { return hwnd_; }

private:
    HWND hwnd_{};
};

// 단색 사각형을 포함한 DisplayList 생성 (창별 독립 픽셀 오라클 검증용)
core::DisplayList makeSolidScene(double width, double height, core::RenderColor box_color, double box_x, double box_y,
                                 double box_w, double box_h) {
    auto tree = core::ComponentTree::create().value();
    const std::array<core::ComponentSpec, 1> spec{{{std::nullopt, 1, 0}}};
    require(tree->commit(spec) == 1, "ComponentTree commit 실패");
    const auto snapshot = tree->snapshot().value();
    const auto root = snapshot.components.front().handle;

    core::LayoutStyle layout{};
    layout.preferred_width = width;
    layout.preferred_height = height;
    const auto measured = core::measureLayout(snapshot, std::array{core::LayoutNode{root, layout, {}}}).value();
    const auto frame = core::arrangeLayout(measured).value();

    const std::array<core::DrawCommand, 1> draws{
        core::FillRect{{box_x, box_y, box_w, box_h}, box_color},
    };
    auto built = core::buildDisplayList(frame, std::array{core::RenderNode{root, false, draws}});
    require(built.has_value(), "DisplayList 생성 실패");
    return std::move(*built);
}

bool colorEquals(core::RenderColor a, core::RenderColor b) noexcept {
    return a.red == b.red && a.green == b.green && a.blue == b.blue && a.alpha == b.alpha;
}

void verifyPixel(const sdk::OffscreenImage& img, std::uint32_t x, std::uint32_t y, core::RenderColor expected,
                 std::string_view label) {
    require(x < img.width && y < img.height, std::string(label) + ": 픽셀 좌표 범위 초과");
    const auto actual = img.pixels[static_cast<std::size_t>(y) * img.width + x];
    if (!colorEquals(actual, expected)) {
        throw std::runtime_error(
            std::string(label) + ": 픽셀 불일치 (" +
            std::to_string(actual.red) + "," + std::to_string(actual.green) + "," +
            std::to_string(actual.blue) + "," + std::to_string(actual.alpha) + ") != (" +
            std::to_string(expected.red) + "," + std::to_string(expected.green) + "," +
            std::to_string(expected.blue) + "," + std::to_string(expected.alpha) + ")");
    }
}

void runMultiSurfaceSuite(sdk::AdapterClass adapter_class, bool validation) {
    sdk::Options options{};
    options.backend = sdk::Backend::d3d12;
    options.adapter_class = adapter_class;
    options.validation = validation;

    auto renderer_res = sdk::Renderer::create(options);
    require(renderer_res.has_value(), "Renderer 생성 실패: " + (renderer_res ? std::string{} : renderer_res.error().message));
    auto& renderer = **renderer_res;
    const auto& sel = renderer.selection();
    require(sel.route == sdk::Route::d3d12, "D3D12 라우트가 선택되지 않음");
    require(sel.capabilities.surface_frames, "surface_frames 기능 미지원");

    // 0. 초기 기준 자원 수 기록 (종료 후 live resources 0 / baseline 복귀 검증용)
    const auto baseline_stats = renderer.resourceStatistics();
    require(baseline_stats.has_value(), "초기 resourceStatistics 조회 실패");
    require(baseline_stats->active_surfaces == 0, "초기 active_surfaces는 0이어야 함");

    // 1. 숨김 Win32 창 3개 생성 (A: 240x160 @ 1.0x, B: 360x240 @ 1.5x, C: 0x0 최소화)
    HiddenWindow winA(240, 160);
    HiddenWindow winB(360, 240);
    HiddenWindow winC(128, 96);

    // 2. 부정 입력 및 타 렌더러 소유권 검증
    {
        auto empty_state = renderer.surfaceState(sdk::SurfaceHandle{});
        require(!empty_state && empty_state.error().code == sdk::ErrorCode::invalid_argument, "빈 SurfaceHandle 거부 실패");

        auto bad_dpi = renderer.createSurface(sdk::Win32Surface{winA.hwnd(), 240, 160}, 0.0);
        require(!bad_dpi && bad_dpi.error().code == sdk::ErrorCode::invalid_argument, "0 DPI 거부 실패");

        auto nan_dpi = renderer.createSurface(sdk::Win32Surface{winA.hwnd(), 240, 160}, std::numeric_limits<double>::quiet_NaN());
        require(!nan_dpi && nan_dpi.error().code == sdk::ErrorCode::invalid_argument, "NaN DPI 거부 실패");

        auto null_hwnd = renderer.createSurface(sdk::Win32Surface{nullptr, 240, 160}, 1.0);
        require(!null_hwnd && null_hwnd.error().code == sdk::ErrorCode::invalid_argument, "null HWND 거부 실패");

        // 다른 Renderer에서 만든 SurfaceHandle 거부 검증
        auto other_res = sdk::Renderer::create(options);
        require(other_res.has_value(), "보조 Renderer 생성 실패");
        HiddenWindow winOther(120, 80);
        auto foreign_handle = (*other_res)->createSurface(sdk::Win32Surface{winOther.hwnd(), 120, 80}, 1.0);
        require(foreign_handle.has_value(), "보조 Renderer Surface 생성 실패");

        auto foreign_state = renderer.surfaceState(*foreign_handle);
        require(!foreign_state && foreign_state.error().code == sdk::ErrorCode::wrong_device, "타 렌더러 핸들 거부 실패");
        require((*other_res)->destroySurface(*foreign_handle).has_value(), "보조 Surface 파괴 실패");
    }

    // 3. Surface A (1.0x DPI) & Surface B (1.5x DPI) 동시 생성 + 중복 HWND 거부
    auto surfA_res = renderer.createSurface(sdk::Win32Surface{winA.hwnd(), 240, 160}, 1.0);
    require(surfA_res.has_value(), "Surface A 생성 실패");
    const auto surfA = *surfA_res;

    auto dupA = renderer.createSurface(sdk::Win32Surface{winA.hwnd(), 240, 160}, 1.0);
    require(!dupA && dupA.error().code == sdk::ErrorCode::invalid_state, "중복 HWND 등록 거부 실패");

    auto surfB_res = renderer.createSurface(sdk::Win32Surface{winB.hwnd(), 360, 240}, 1.5);
    require(surfB_res.has_value(), "Surface B 생성 실패");
    const auto surfB = *surfB_res;

    auto stateA = renderer.surfaceState(surfA);
    auto stateB = renderer.surfaceState(surfB);
    require(stateA && stateA->width == 240 && stateA->height == 160 && stateA->dpi_scale == 1.0 && !stateA->suspended && stateA->session_generation == 1,
            "Surface A 초기 상태 불일치");
    require(stateB && stateB->width == 360 && stateB->height == 240 && stateB->dpi_scale == 1.5 && !stateB->suspended && stateB->session_generation == 1,
            "Surface B 초기 상태 불일치");

    // 4. Zero-extent / Minimize 생성 -> 거부 -> 복원 -> 픽셀 일치 -> 재최소화 -> 파괴
    {
        auto surfC_res = renderer.createSurface(sdk::Win32Surface{winC.hwnd(), 0, 0}, 2.0);
        require(surfC_res.has_value(), "Zero-extent Surface C 생성 실패");
        const auto surfC = *surfC_res;

        auto stC = renderer.surfaceState(surfC);
        require(stC && stC->suspended && stC->width == 0 && stC->height == 0 && stC->dpi_scale == 2.0,
                "Surface C 초기 suspended 상태 불일치");

        const auto sceneC = makeSolidScene(64, 48, core::RenderColor{20, 200, 180, 255}, 8, 8, 24, 24);
        auto subC = renderer.submitSurfaceFrame(surfC, sceneC, core::RenderColor{10, 10, 10, 255}, {2.0, {}});
        require(!subC && subC.error().code == sdk::ErrorCode::invalid_state, "Suspended Surface submit 거부 실패");
        auto presC = renderer.presentSurface(surfC, sceneC, core::RenderColor{10, 10, 10, 255}, {2.0, {}});
        require(!presC && presC.error().code == sdk::ErrorCode::invalid_state, "Suspended Surface present 거부 실패");

        // 복원 (128x96 @ 2.0x DPI -> logical 64x48)
        require(renderer.resizeSurface(surfC, 128, 96, 2.0).has_value(), "Surface C 복원 실패");
        stC = renderer.surfaceState(surfC);
        require(stC && !stC->suspended && stC->width == 128 && stC->height == 96 && stC->session_generation == 2,
                "Surface C 복원 상태 불일치");

        auto ticketC = renderer.submitSurfaceFrame(surfC, sceneC, core::RenderColor{10, 20, 30, 255}, {2.0, {}});
        require(ticketC.has_value(), "Surface C 복원 후 제출 실패");
        auto imgC = renderer.finishFrame(*ticketC);
        require(imgC.has_value() && imgC->width == 128 && imgC->height == 96, "Surface C 복원 후 finishFrame 실패");
        // 2.0x DPI이므로 logical (8..32, 8..32) -> physical (16..64, 16..64)
        verifyPixel(*imgC, 4, 4, core::RenderColor{10, 20, 30, 255}, "Surface C 배경");
        verifyPixel(*imgC, 32, 32, core::RenderColor{20, 200, 180, 255}, "Surface C 2.0x DPI 박스");

        // 다시 0x0 최소화 전환
        require(renderer.resizeSurface(surfC, 0, 0).has_value(), "Surface C 재최소화 실패");
        stC = renderer.surfaceState(surfC);
        require(stC && stC->suspended && stC->session_generation == 3, "Surface C 재최소화 상태 불일치");
        auto presC2 = renderer.presentSurface(surfC, sceneC, core::RenderColor{10, 10, 10, 255}, {2.0, {}});
        require(!presC2 && presC2.error().code == sdk::ErrorCode::invalid_state, "재최소화 Surface present 거부 실패");

        require(renderer.destroySurface(surfC).has_value(), "Surface C 파괴 실패");
        auto staleC = renderer.surfaceState(surfC);
        require(!staleC && staleC.error().code == sdk::ErrorCode::stale_surface, "파괴된 Surface C stale_surface 거부 실패");
    }

    // 5. 동시 Multi In-Flight (A 2프레임 + B 2프레임) + A만 독립 Resize -> A 티켓만 stale_frame, B 티켓은 정상 완료!
    {
        const auto sceneA1 = makeSolidScene(240, 160, core::RenderColor{220, 40, 40, 255}, 16, 16, 64, 48);
        const auto sceneA2 = makeSolidScene(240, 160, core::RenderColor{40, 220, 40, 255}, 16, 16, 64, 48);
        // B는 360x240 @ 1.5x DPI -> logical 240x160
        const auto sceneB1 = makeSolidScene(240, 160, core::RenderColor{40, 80, 230, 255}, 20, 20, 80, 40);
        const auto sceneB2 = makeSolidScene(240, 160, core::RenderColor{235, 200, 30, 255}, 20, 20, 80, 40);

        auto tA1 = renderer.submitSurfaceFrame(surfA, sceneA1, core::RenderColor{5, 5, 5, 255}, {1.0, {}});
        auto tB1 = renderer.submitSurfaceFrame(surfB, sceneB1, core::RenderColor{15, 15, 25, 255}, {1.5, {}});
        auto tA2 = renderer.submitSurfaceFrame(surfA, sceneA2, core::RenderColor{5, 5, 5, 255}, {1.0, {}});
        auto tB2 = renderer.submitSurfaceFrame(surfB, sceneB2, core::RenderColor{15, 15, 25, 255}, {1.5, {}});
        require(tA1 && tB1 && tA2 && tB2, "4개 교차 multi in-flight 제출 실패");

        auto mid_stats = renderer.resourceStatistics();
        require(mid_stats && mid_stats->active_surfaces == 2 && mid_stats->pending_surface_frames == 4,
                "multi in-flight 통계 불일치");
        require(renderer.surfaceState(surfA)->pending_frames == 2, "Surface A pending_frames != 2");
        require(renderer.surfaceState(surfB)->pending_frames == 2, "Surface B pending_frames != 2");

        // Surface A만 리사이즈 (320x180 @ 1.25x DPI)
        winA.resizeClient(320, 180);
        require(renderer.resizeSurface(surfA, 320, 180, 1.25).has_value(), "Surface A 독립 리사이즈 실패");

        // Surface A의 오래된 티켓 2개는 stale_frame 거부되어야 함
        auto fA1 = renderer.finishFrame(*tA1);
        require(!fA1 && fA1.error().code == sdk::ErrorCode::stale_frame, "Surface A 오래된 티켓 1 stale_frame 거부 실패");
        auto fA2 = renderer.discardFrame(*tA2);
        require(!fA2 && fA2.error().code == sdk::ErrorCode::stale_frame, "Surface A 오래된 티켓 2 discardFrame stale_frame 거부 실패");

        // Surface B의 기존 티켓 2개는 전혀 영향받지 않고 정확한 픽셀로 완료되어야 함!
        require(renderer.surfaceState(surfB)->pending_frames == 2, "Surface A 리사이즈 후 Surface B pending_frames 손상");
        auto imgB1 = renderer.finishFrame(*tB1);
        require(imgB1 && imgB1->width == 360 && imgB1->height == 240, "Surface B 티켓 1 완료 실패");
        verifyPixel(*imgB1, 4, 4, core::RenderColor{15, 15, 25, 255}, "Surface B1 배경");
        // 1.5x DPI: logical (20..100, 20..60) -> physical (30..150, 30..90)
        verifyPixel(*imgB1, 60, 60, core::RenderColor{40, 80, 230, 255}, "Surface B1 1.5x DPI 박스");

        auto imgB2 = renderer.finishFrame(*tB2);
        require(imgB2 && imgB2->width == 360 && imgB2->height == 240, "Surface B 티켓 2 완료 실패");
        verifyPixel(*imgB2, 60, 60, core::RenderColor{235, 200, 30, 255}, "Surface B2 1.5x DPI 박스");

        // Surface A 새 크기(320x180 @ 1.25x) 정상 렌더 및 present 확인
        const auto sceneA_new = makeSolidScene(256, 144, core::RenderColor{180, 50, 210, 255}, 16, 16, 48, 32);
        auto tA_new = renderer.submitSurfaceFrame(surfA, sceneA_new, core::RenderColor{25, 10, 10, 255}, {1.25, {}});
        require(tA_new.has_value(), "Surface A 리사이즈 후 제출 실패");
        auto imgA_new = renderer.finishFrame(*tA_new);
        require(imgA_new && imgA_new->width == 320 && imgA_new->height == 180, "Surface A 새 크기 완료 실패");
        verifyPixel(*imgA_new, 4, 4, core::RenderColor{25, 10, 10, 255}, "Surface A 새 배경");
        verifyPixel(*imgA_new, 40, 36, core::RenderColor{180, 50, 210, 255}, "Surface A 1.25x DPI 박스");
    }

    // 6. 2개 창 교차 반복 Resize + 서로 다른 DPI + 동시 Present 12회 스트레스
    std::uint64_t compared_pixels = 0;
    const std::pair<std::uint32_t, std::uint32_t> sizesA[] = {{240, 160}, {320, 200}, {400, 240}, {280, 180}};
    const std::pair<std::uint32_t, std::uint32_t> sizesB[] = {{360, 240}, {260, 180}, {440, 280}, {300, 200}};
    const double dpisA[] = {1.0, 1.25, 1.5, 2.0};
    const double dpisB[] = {2.0, 1.5, 1.25, 1.0};

    for (int i = 0; i < 12; ++i) {
        const auto [wA, hA] = sizesA[i % 4];
        const auto [wB, hB] = sizesB[i % 4];
        const double dpiA = dpisA[i % 4];
        const double dpiB = dpisB[i % 4];

        winA.resizeClient(wA, hA);
        require(renderer.resizeSurface(surfA, wA, hA, dpiA).has_value(), "반복 리사이즈 A 실패");
        winB.resizeClient(wB, hB);
        require(renderer.resizeSurface(surfB, wB, hB, dpiB).has_value(), "반복 리사이즈 B 실패");

        const core::RenderColor colA{static_cast<std::uint8_t>(40 + i * 15), 90, 200, 255};
        const core::RenderColor colB{200, static_cast<std::uint8_t>(50 + i * 15), 70, 255};
        const auto scA = makeSolidScene(wA / dpiA, hA / dpiA, colA, 8, 8, 32, 24);
        const auto scB = makeSolidScene(wB / dpiB, hB / dpiB, colB, 8, 8, 32, 24);

        auto pA = renderer.presentSurface(surfA, scA, core::RenderColor{12, 16, 20, 255}, {dpiA, {}});
        auto pB = renderer.presentSurface(surfB, scB, core::RenderColor{20, 16, 12, 255}, {dpiB, {}});
        require(pA.has_value() && pB.has_value(), "교차 presentSurface 실패");

        auto tA = renderer.submitSurfaceFrame(surfA, scA, core::RenderColor{12, 16, 20, 255}, {dpiA, {}});
        auto tB = renderer.submitSurfaceFrame(surfB, scB, core::RenderColor{20, 16, 12, 255}, {dpiB, {}});
        require(tA.has_value() && tB.has_value(), "교차 submitSurfaceFrame 실패");

        auto imA = renderer.finishFrame(*tA);
        auto imB = renderer.finishFrame(*tB);
        require(imA && imA->width == wA && imA->height == hA, "교차 finishFrame A 실패");
        require(imB && imB->width == wB && imB->height == hB, "교차 finishFrame B 실패");
        verifyPixel(*imA, static_cast<std::uint32_t>(std::lround(20 * dpiA)), static_cast<std::uint32_t>(std::lround(18 * dpiA)), colA, "교차 A 픽셀");
        verifyPixel(*imB, static_cast<std::uint32_t>(std::lround(20 * dpiB)), static_cast<std::uint32_t>(std::lround(18 * dpiB)), colB, "교차 B 픽셀");
        compared_pixels += static_cast<std::uint64_t>(wA) * hA + static_cast<std::uint64_t>(wB) * hB;
    }

    // 7. 두 Surface 모두 파괴 후 stale_surface 및 live resources 0 (초기 baseline 복귀) 검증
    require(renderer.destroySurface(surfA).has_value(), "Surface A 파괴 실패");
    require(renderer.destroySurface(surfB).has_value(), "Surface B 파괴 실패");
    require(!renderer.surfaceState(surfA) && renderer.surfaceState(surfA).error().code == sdk::ErrorCode::stale_surface,
            "파괴된 Surface A stale_surface 거부 실패");
    require(!renderer.surfaceState(surfB) && renderer.surfaceState(surfB).error().code == sdk::ErrorCode::stale_surface,
            "파괴된 Surface B stale_surface 거부 실패");

    const auto final_stats = renderer.resourceStatistics();
    require(final_stats.has_value(), "종료 후 resourceStatistics 조회 실패");
    require(final_stats->active_surfaces == 0, "종료 후 active_surfaces != 0");
    require(final_stats->pending_frames == 0 && final_stats->pending_surface_frames == 0,
            "종료 후 pending frames != 0");
    require(final_stats->native_pending_submissions == 0, "종료 후 native_pending_submissions != 0");
    require(final_stats->native_resources == baseline_stats->native_resources,
            "종료 후 native_resources 누수 감지: " + std::to_string(final_stats->native_resources) +
            " != " + std::to_string(baseline_stats->native_resources));

    std::cout << "sdk_multi_surface_tests PASS"
              << " adapter=\"" << (sel.adapter ? sel.adapter->name : std::string("unknown")) << "\""
              << " validation=" << (validation ? "true" : "false")
              << " compared_pixels=" << compared_pixels
              << " active_surfaces=" << final_stats->active_surfaces
              << " native_resources=" << final_stats->native_resources
              << " (baseline=" << baseline_stats->native_resources << ")\n";
}

} // namespace

int main(int argc, char** argv) {
    try {
        sdk::AdapterClass adapter_class = sdk::AdapterClass::software;
        bool validation = true;
        for (int i = 1; i < argc; ++i) {
            const std::string_view arg = argv[i];
            if (arg == "--hardware") adapter_class = sdk::AdapterClass::hardware;
            else if (arg == "--warp") adapter_class = sdk::AdapterClass::software;
            else if (arg == "--no-validation") validation = false;
            else if (arg == "--validation") validation = true;
            else throw std::runtime_error("알 수 없는 인자: " + std::string(arg));
        }
        runMultiSurfaceSuite(adapter_class, validation);
        return 0;
    } catch (const std::exception& ex) {
        std::cerr << "sdk_multi_surface_tests FAIL: " << ex.what() << "\n";
        return 1;
    }
}

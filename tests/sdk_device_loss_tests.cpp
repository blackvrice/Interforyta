// Windows D3D12 Device Lost / 재연결 · 외부 Host Context 교체 · 다중 Surface & Asset 재등록 검증 테스트 (P11-21 / P11-08 Win32 D3D12 범위)
#include <graphics-ui/sdk/external_context.hpp>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#undef DrawText

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace {

namespace core = graphics_ui::core;
namespace sdk = graphics_ui::sdk;
using Color = core::RenderColor;

void require(bool condition, std::string_view message) {
    if (!condition) throw std::runtime_error(std::string(message));
}

template<class T>
T take(gfx::Result<T> result) {
    if (!result) throw std::runtime_error(result.error().message);
    if constexpr (!std::is_void_v<T>) return std::move(*result);
}

template<class T>
T must(sdk::Result<T> result) {
    if (!result) throw std::runtime_error(result.error().message);
    if constexpr (!std::is_void_v<T>) return std::move(*result);
}

template<class T>
bool rejected(const sdk::Result<T>& result, sdk::ErrorCode code) {
    return !result && result.error().code == code;
}

class HiddenWindow {
public:
    HiddenWindow(std::uint32_t width, std::uint32_t height) {
        RECT rect{0, 0, static_cast<LONG>(width), static_cast<LONG>(height)};
        AdjustWindowRectEx(&rect, WS_OVERLAPPEDWINDOW, FALSE, 0);
        hwnd_ = CreateWindowExW(
            WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, L"STATIC", L"GraphicsUI Device Loss Test",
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
    HWND hwnd() const noexcept { return hwnd_; }

private:
    HWND hwnd_{};
};

core::DisplayList buildScene(double width, double height, std::span<const core::DrawCommand> draws) {
    auto tree = core::ComponentTree::create().value();
    require(tree->commit(std::array{core::ComponentSpec{std::nullopt, 1, 0}}) == 1, "ComponentTree commit 실패");
    const auto snapshot = tree->snapshot().value();
    const auto root = snapshot.components.front().handle;
    core::LayoutStyle layout{};
    layout.preferred_width = width;
    layout.preferred_height = height;
    const auto frame = core::arrangeLayout(
        core::measureLayout(snapshot, std::array{core::LayoutNode{root, layout, {}}}).value()).value();
    return core::buildDisplayList(frame, std::array{core::RenderNode{root, false, draws}}).value();
}

std::vector<std::byte> makeRgbaBytes(std::uint32_t w, std::uint32_t h, Color a, Color b) {
    std::vector<std::byte> out(static_cast<std::size_t>(w) * h * 4);
    for (std::uint32_t y = 0; y < h; ++y) {
        for (std::uint32_t x = 0; x < w; ++x) {
            const Color c = ((x / 4 + y / 4) % 2 == 0) ? a : b;
            const std::size_t idx = (static_cast<std::size_t>(y) * w + x) * 4;
            out[idx + 0] = static_cast<std::byte>(c.red);
            out[idx + 1] = static_cast<std::byte>(c.green);
            out[idx + 2] = static_cast<std::byte>(c.blue);
            out[idx + 3] = static_cast<std::byte>(c.alpha);
        }
    }
    return out;
}

gfx::Fence uploadHostTexture(gfx::Device& device, const gfx::TexturePtr& texture, std::span<const Color> colors) {
    const auto desc = texture->description();
    const auto footprint = texture->footprint();
    std::vector<std::byte> padded(footprint.size, std::byte{0});
    for (std::size_t row = 0; row < desc.height; ++row) {
        std::memcpy(padded.data() + row * footprint.rowPitch,
                    colors.data() + row * desc.width,
                    footprint.rowBytes);
    }
    auto buffer = take(device.createBuffer({footprint.size, gfx::Memory::Upload}));
    take(buffer->write(0, padded));
    auto commands = take(device.createCommandList());
    take(commands->begin());
    take(commands->transition(texture, gfx::ResourceState::CopyDestination));
    take(commands->copyBufferToTexture(buffer, texture));
    take(commands->end());
    return take(device.queue().submit(*commands));
}

std::vector<Color> readbackHostTexture(gfx::Device& device, gfx::TexturePtr texture) {
    const auto desc = texture->description();
    const auto footprint = texture->footprint();
    auto readback = take(device.createBuffer({footprint.size, gfx::Memory::Readback}));
    auto commands = take(device.createCommandList());
    take(commands->begin());
    take(commands->transition(texture, gfx::ResourceState::CopySource));
    take(commands->copyTextureToBuffer(texture, readback));
    take(commands->end());
    const auto fence = take(device.queue().submit(*commands));
    texture.reset();
    commands.reset();
    take(device.queue().wait(fence));
    const auto raw = take(readback->read(0, footprint.size));
    std::vector<Color> pixels(static_cast<std::size_t>(desc.width) * desc.height);
    for (std::size_t row = 0; row < desc.height; ++row) {
        std::memcpy(pixels.data() + row * desc.width,
                    raw.data() + row * footprint.rowPitch,
                    footprint.rowBytes);
    }
    return pixels;
}

struct HostSubmitState {
    std::size_t submissions{};
};

void hostSubmitCallback(void* user_data, sdk::HostSubmission& request) noexcept {
    auto& state = *static_cast<HostSubmitState*>(user_data);
    ++state.submissions;
    (void)request.submit();
}

// 시나리오 1: 내부 Owned Renderer — 다중 Surface(2창) + ViewportImage + Font + Fault Injection -> recoverDevice -> Asset 재등록 & 픽셀 일치
std::uint64_t verifyOwnedMultiSurfaceRecovery(bool validation) {
    sdk::Options options{};
    options.backend = sdk::Backend::d3d12;
    options.adapter_class = sdk::AdapterClass::software;
    options.validation = validation;
    options.enable_device_loss_testing = true;

    auto renderer = must(sdk::Renderer::create(options));
    require(renderer->selection().capabilities.device_recovery && renderer->selection().capabilities.device_loss_testing,
            "WARP owned renderer는 device recovery 및 fault injection을 지원해야 함");

    const auto baseline = must(renderer->resourceStatistics());
    require(baseline.device_generation == 1 && baseline.active_surfaces == 0, "초기 세대/표면 수 불일치");

    // Owned renderer에서는 replaceExternalContext가 invalid_state로 거부되어야 함
    require(rejected(renderer->replaceExternalContext(sdk::ExternalDeviceContext{}), sdk::ErrorCode::invalid_state),
            "Owned renderer의 replaceExternalContext 거부 실패");

    must(renderer->registerFont(1, "Segoe UI"));

    HiddenWindow winA(240, 160);
    HiddenWindow winB(300, 200);
    const auto surfA = must(renderer->createSurface(sdk::Win32Surface{winA.hwnd(), 240, 160}, 1.0));
    const auto surfB = must(renderer->createSurface(sdk::Win32Surface{winB.hwnd(), 300, 200}, 1.25));

    const auto vp_bytes = makeRgbaBytes(32, 32, Color{30, 170, 220, 255}, Color{220, 90, 40, 255});
    const sdk::TextureView vp_view{32, 32, sdk::Format::rgba8_unorm, 32 * 4, vp_bytes};
    const auto old_vp = must(renderer->uploadViewport(vp_view));

    const std::array<core::DrawCommand, 2> drawsA{
        core::FillRect{{12, 12, 80, 48}, Color{45, 190, 95, 255}},
        core::DrawText{{16, 72, 200, 40}, 1, 20, "Owned Recovery A", Color{240, 240, 250, 255}},
    };
    const std::array<core::DrawCommand, 2> drawsB{
        core::FillRect{{16, 16, 96, 56}, Color{210, 70, 140, 255}},
        core::DrawText{{16, 84, 200, 40}, 1, 20, "Owned Recovery B", Color{250, 245, 210, 255}},
    };
    const auto sceneA = buildScene(240, 160, drawsA);
    const auto sceneB = buildScene(240, 160, drawsB);

    const sdk::DisplayListOptions optA{1.0, sdk::ViewportLayer{old_vp, {130, 16, 64, 64}}};
    const sdk::DisplayListOptions optB{1.25, sdk::ViewportLayer{old_vp, {130, 16, 64, 64}}};

    // 복구 전 기준(reference) 픽셀 확보
    const auto refA = must(renderer->finishFrame(must(renderer->submitSurfaceFrame(surfA, sceneA, Color{15, 20, 25, 255}, optA))));
    const auto refB = must(renderer->finishFrame(must(renderer->submitSurfaceFrame(surfB, sceneB, Color{25, 20, 15, 255}, optB))));

    // In-flight 티켓 2개 제출 후 fault injection (removeDeviceForTesting)
    const auto staleTicketA = must(renderer->submitSurfaceFrame(surfA, sceneA, Color{15, 20, 25, 255}, optA));
    const auto staleTicketB = must(renderer->submitSurfaceFrame(surfB, sceneB, Color{25, 20, 15, 255}, optB));

    must(renderer->removeDeviceForTesting());

    // Fault injection 직후 제출 시 device_lost 반환 확인
    require(rejected(renderer->submitSurfaceFrame(surfA, sceneA, Color{15, 20, 25, 255}, optA), sdk::ErrorCode::device_lost),
            "Device removal 후 device_lost 보고 실패");

    // Owned 복구 실행
    must(renderer->recoverDevice());

    const auto post_stats = must(renderer->resourceStatistics());
    require(post_stats.device_generation == 2 && post_stats.active_surfaces == 2 && post_stats.pending_frames == 0,
            "복구 후 세대/표면/대기프레임 상태 불일치");
    require(must(renderer->surfaceState(surfA)).session_generation == 2 &&
            must(renderer->surfaceState(surfB)).session_generation == 2,
            "복구 후 다중 Surface session_generation 증가 누락");

    // 이전 세대 FrameTicket 및 ViewportImage 재사용 거부 확인
    require(rejected(renderer->finishFrame(staleTicketA), sdk::ErrorCode::stale_frame), "이전 세대 Ticket A 거부 실패");
    require(rejected(renderer->discardFrame(staleTicketB), sdk::ErrorCode::stale_frame), "이전 세대 Ticket B 거부 실패");
    require(rejected(renderer->submitSurfaceFrame(surfA, sceneA, Color{15, 20, 25, 255}, optA), sdk::ErrorCode::stale_viewport),
            "이전 세대 ViewportImage 거부 실패");

    // Asset 재등록 (ViewportImage 재업로드, 등록된 폰트는 자동 보존)
    std::uint64_t recovered_pixels = 0;
    {
        const auto new_vp = must(renderer->uploadViewport(vp_view));
        const sdk::DisplayListOptions newOptA{1.0, sdk::ViewportLayer{new_vp, {130, 16, 64, 64}}};
        const sdk::DisplayListOptions newOptB{1.25, sdk::ViewportLayer{new_vp, {130, 16, 64, 64}}};

        const auto recA = must(renderer->finishFrame(must(renderer->submitSurfaceFrame(surfA, sceneA, Color{15, 20, 25, 255}, newOptA))));
        const auto recB = must(renderer->finishFrame(must(renderer->submitSurfaceFrame(surfB, sceneB, Color{25, 20, 15, 255}, newOptB))));

        require(recA.width == refA.width && recA.height == refA.height && recA.pixels == refA.pixels,
                "Owned 복구 후 Surface A 픽셀 불일치");
        require(recB.width == refB.width && recB.height == refB.height && recB.pixels == refB.pixels,
                "Owned 복구 후 Surface B 픽셀 불일치");
        recovered_pixels = static_cast<std::uint64_t>(recA.pixels.size() + recB.pixels.size());
    }

    // 자원 정리 및 종료 후 baseline 복귀 확인
    must(renderer->destroySurface(surfA));
    must(renderer->destroySurface(surfB));
    must(renderer->resetGlyphAtlas());
    const auto cleaned = must(renderer->resourceStatistics());
    require(cleaned.active_surfaces == 0 && cleaned.pending_frames == 0 && cleaned.native_pending_submissions == 0,
            "Owned 복구 종료 후 잔여 표면/제출 존재");
    require(cleaned.native_resources == baseline.native_resources,
            "Owned 복구 종료 후 native_resources 누수 감지: " + std::to_string(cleaned.native_resources) +
            " != " + std::to_string(baseline.native_resources));

    return recovered_pixels;
}

// 시나리오 2: External Host Renderer — Host Fault Injection -> UI recover 거부 -> replaceExternalContext -> Host 비파괴 & Asset 재등록 & 픽셀 일치
std::uint64_t verifyExternalHostContextReplacement(bool validation) {
    const auto adapters = take(gfx::enumerateAdapters(gfx::Backend::D3D12));
    const auto warp_it = std::ranges::find_if(adapters, [](const gfx::AdapterInfo& a) { return a.softwareAdapter; });
    require(warp_it != adapters.end(), "D3D12 WARP 어댑터를 찾을 수 없음");

    gfx::DeviceDesc dev_desc{};
    dev_desc.backend = gfx::Backend::D3D12;
    dev_desc.softwareAdapter = true;
    dev_desc.validation = validation;
    dev_desc.adapter = warp_it->id;
    dev_desc.enableDeviceLossTesting = true;

    std::shared_ptr<gfx::Device> host_dev1(take(gfx::createDevice(dev_desc)));
    auto submit_state = std::make_shared<HostSubmitState>();

    sdk::ExternalDeviceContext ctx1{};
    ctx1.device = host_dev1;
    ctx1.queue = &host_dev1->queue();
    ctx1.submission_owner = sdk::SubmissionOwner::host;
    ctx1.submit = &hostSubmitCallback;
    ctx1.user_data = submit_state;

    sdk::Options options{};
    options.backend = sdk::Backend::d3d12;
    options.adapter_class = sdk::AdapterClass::software;
    options.validation = validation;

    auto renderer = must(sdk::Renderer::createExternal(ctx1, options));
    require(renderer->selection().device_ownership == sdk::DeviceOwnership::host, "device_ownership이 host가 아님");
    require(!renderer->selection().capabilities.device_recovery, "Host-owned renderer는 자체 device_recovery를 비활성화해야 함");
    require(host_dev1.use_count() >= 2, "Renderer가 host_dev1 strong ref를 유지해야 함");

    // 외부 이미지(체커보드 16x16) 등록 + 외부 렌더 타깃(64x64) 생성
    constexpr std::uint32_t kTexW = 16, kTexH = 16, kTargetW = 64, kTargetH = 64;
    std::vector<Color> checker(kTexW * kTexH);
    for (std::uint32_t y = 0; y < kTexH; ++y) {
        for (std::uint32_t x = 0; x < kTexW; ++x) {
            checker[y * kTexW + x] = ((x / 4 + y / 4) % 2 == 0) ? Color{240, 180, 30, 255} : Color{35, 95, 210, 255};
        }
    }

    auto makeExternalImageAndTarget = [&](gfx::Device& dev) {
        auto img = take(dev.createTexture({kTexW, kTexH, gfx::Format::RGBA8UNorm, false}));
        const auto up_fence = uploadHostTexture(dev, img, checker);
        take(dev.queue().wait(up_fence));

        auto tgt = take(dev.createTexture({kTargetW, kTargetH, gfx::Format::RGBA8UNorm, true}));
        return std::pair{std::move(img), std::move(tgt)};
    };

    auto [ext_img1, ext_tgt1] = makeExternalImageAndTarget(*host_dev1);
    const auto old_img_handle = must(renderer->registerExternalImage(ext_img1));

    const auto vp_bytes = makeRgbaBytes(16, 16, Color{80, 220, 110, 255}, Color{190, 60, 180, 255});
    const sdk::TextureView vp_view{16, 16, sdk::Format::rgba8_unorm, 16 * 4, vp_bytes};
    const auto old_vp = must(renderer->uploadViewport(vp_view));

    const std::array<core::DrawCommand, 2> draws1{
        core::DrawImage{{4, 4, 24, 24}, old_img_handle, {0, 0, 1, 1}, Color{255, 255, 255, 255}},
        core::FillRect{{36, 36, 20, 20}, Color{220, 50, 60, 255}},
    };
    const auto list1 = buildScene(kTargetW, kTargetH, draws1);
    const sdk::DisplayListOptions dopt1{1.0, sdk::ViewportLayer{old_vp, {36, 4, 24, 24}}};

    const auto receipt1 = must(renderer->submitExternalFrame(
        list1, sdk::ExternalRenderTarget{ext_tgt1, gfx::ResourceState::CopySource}, Color{10, 15, 20, 255}, dopt1));
    take(host_dev1->queue().wait(receipt1.fence));
    const auto ref_pixels = readbackHostTexture(*host_dev1, ext_tgt1);

    // 호스트 측 Fault Injection (device removal)
    take(host_dev1->removeForTesting());

    // UI가 device_lost를 보고하고, 자체 recoverDevice는 거부해야 함 (호스트 장치 임의 파괴 금지)
    require(rejected(renderer->submitExternalFrame(
                list1, sdk::ExternalRenderTarget{ext_tgt1, gfx::ResourceState::CopySource}, Color{10, 15, 20, 255}, dopt1),
            sdk::ErrorCode::device_lost),
            "External device loss 감지 실패");
    require(rejected(renderer->recoverDevice(), sdk::ErrorCode::unsupported_capability),
            "Host-owned renderer의 자체 recoverDevice 거부 실패");

    // 여전히 lost 상태인 context로 교체 시도 시 실패 + 기존 lost 상태 유지(세대 증가 없음) 확인
    require(rejected(renderer->replaceExternalContext(ctx1), sdk::ErrorCode::device_lost),
            "Lost 상태 context 교체 거부 실패");
    require(rejected(renderer->resourceStatistics(), sdk::ErrorCode::device_lost),
            "실패한 replaceExternalContext 후 기존 lost 상태 보존 위반");

    // 호스트가 새 장치로 복구 후 UI에 context 교체 통지
    std::shared_ptr<gfx::Device> host_dev2(take(host_dev1->recover()));
    sdk::ExternalDeviceContext ctx2{};
    ctx2.device = host_dev2;
    ctx2.queue = &host_dev2->queue();
    ctx2.submission_owner = sdk::SubmissionOwner::host;
    ctx2.submit = &hostSubmitCallback;
    ctx2.user_data = submit_state;

    // 기존 host_dev1의 외부 텍스처 참조는 호스트가 정리하되, host_dev1 자체는 호스트가 보유 중
    ext_img1.reset();
    ext_tgt1.reset();
    ctx1.device.reset();

    must(renderer->replaceExternalContext(ctx2));

    // 호스트 장치 비파괴(UI가 참조만 해제하여 host_dev1.use_count() == 1) 및 세대 증가 확인
    require(host_dev1.use_count() == 1, "UI가 이전 host_dev1 참조를 해제하지 않음 (누수 또는 잔류 참조)");
    require(host_dev2.use_count() >= 2, "UI가 새 host_dev2 strong ref를 유지해야 함");
    require(must(renderer->resourceStatistics()).device_generation == 2, "replaceExternalContext 후 device_generation != 2");

    // 이전 세대 ImageHandle 및 ViewportImage 재사용 거부 확인
    auto [ext_img2, ext_tgt2] = makeExternalImageAndTarget(*host_dev2);
    require(rejected(renderer->unregisterExternalImage(old_img_handle), sdk::ErrorCode::stale_image),
            "이전 세대 ImageHandle unregister stale_image 거부 실패");
    require(rejected(renderer->submitExternalFrame(
                list1, sdk::ExternalRenderTarget{ext_tgt2, gfx::ResourceState::CopySource}, Color{10, 15, 20, 255}, {1.0, {}}),
            sdk::ErrorCode::stale_image),
            "이전 세대 ImageHandle submit stale_image 거부 실패");

    // 새 장치에서 Asset 재등록 (ExternalImage + ViewportImage)
    const auto new_img_handle = must(renderer->registerExternalImage(ext_img2));
    const std::array<core::DrawCommand, 2> draws2{
        core::DrawImage{{4, 4, 24, 24}, new_img_handle, {0, 0, 1, 1}, Color{255, 255, 255, 255}},
        core::FillRect{{36, 36, 20, 20}, Color{220, 50, 60, 255}},
    };
    const auto list2 = buildScene(kTargetW, kTargetH, draws2);

    // 이전 세대 ViewportImage는 stale_viewport 거부되어야 함
    require(rejected(renderer->submitExternalFrame(
                list2, sdk::ExternalRenderTarget{ext_tgt2, gfx::ResourceState::CopySource}, Color{10, 15, 20, 255}, dopt1),
            sdk::ErrorCode::stale_viewport),
            "이전 세대 ViewportImage stale_viewport 거부 실패");

    const auto new_vp = must(renderer->uploadViewport(vp_view));
    const sdk::DisplayListOptions dopt2{1.0, sdk::ViewportLayer{new_vp, {36, 4, 24, 24}}};

    const auto receipt2 = must(renderer->submitExternalFrame(
        list2, sdk::ExternalRenderTarget{ext_tgt2, gfx::ResourceState::CopySource}, Color{10, 15, 20, 255}, dopt2));
    take(host_dev2->queue().wait(receipt2.fence));
    const auto rec_pixels = readbackHostTexture(*host_dev2, ext_tgt2);

    require(rec_pixels == ref_pixels, "External context 교체 복구 후 픽셀 불일치 (max delta != 0)");
    must(renderer->unregisterExternalImage(new_img_handle));

    // Renderer 파괴 후 host_dev2의 strong ref가 호스트에게만 남는지 확인
    renderer.reset();
    ctx2.device.reset();
    ext_img2.reset();
    ext_tgt2.reset();
    require(host_dev2.use_count() == 1, "Renderer 파괴 후 host_dev2 잔류 참조 감지");

    return static_cast<std::uint64_t>(rec_pixels.size());
}

} // namespace

int main(int argc, char** argv) {
    try {
        bool validation = true;
        for (int i = 1; i < argc; ++i) {
            const std::string_view arg = argv[i];
            if (arg == "--no-validation") validation = false;
            else if (arg == "--validation") validation = true;
            else throw std::runtime_error("알 수 없는 인자: " + std::string(arg));
        }
        const auto owned_pixels = verifyOwnedMultiSurfaceRecovery(validation);
        const auto ext_pixels = verifyExternalHostContextReplacement(validation);
        std::cout << "sdk_device_loss_tests PASS"
                  << " validation=" << (validation ? "true" : "false")
                  << " owned_recovered_pixels=" << owned_pixels
                  << " external_recovered_pixels=" << ext_pixels
                  << " total_exact_pixels=" << (owned_pixels + ext_pixels) << "\n";
        return 0;
    } catch (const std::exception& ex) {
        std::cerr << "sdk_device_loss_tests FAIL: " << ex.what() << "\n";
        return 1;
    }
}

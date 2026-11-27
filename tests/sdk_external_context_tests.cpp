#include <graphics-ui/sdk/external_context.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

namespace {
namespace core = graphics_ui::core;
namespace sdk = graphics_ui::sdk;
using namespace std::chrono_literals;

constexpr core::RenderColor clear{13, 29, 47, 255}, red{201, 31, 67, 255}, green{27, 181, 81, 255};
constexpr sdk::OffscreenTarget target{8, 8, sdk::Format::rgba8_unorm, clear};
std::size_t checks{}, pixels{};

void check(bool condition, const char* message) {
    ++checks;
    if (!condition) throw std::runtime_error(message);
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

template<class T>
bool nativeRejected(const gfx::Result<T>& result, gfx::ErrorCode code) {
    return !result && result.error().code == code;
}

bool sameFence(gfx::Fence left, gfx::Fence right) {
    return left.value == right.value && left.device == right.device;
}

std::shared_ptr<gfx::Device> hostDevice(bool loss_testing = false) {
    gfx::DeviceDesc desc;
    desc.backend = gfx::Backend::D3D12;
    desc.softwareAdapter = true;
    desc.enableDeviceLossTesting = loss_testing;
    return std::shared_ptr<gfx::Device>(take(gfx::createDevice(desc)));
}

sdk::Options options() {
    sdk::Options result;
    result.adapter_class = sdk::AdapterClass::software;
    result.reuse_upload_buffers = true;
    result.reuse_command_lists = true;
    result.reuse_viewport_textures = true;
    result.reuse_prepared_geometry = true;
    return result;
}

sdk::ExternalDeviceContext direct(const std::shared_ptr<gfx::Device>& host) {
    return {host, &host->queue(), sdk::SubmissionOwner::renderer, {}, {}};
}

core::DisplayList scene(core::RenderColor color) {
    auto tree = core::ComponentTree::create().value();
    check(tree->commit(std::array{core::ComponentSpec{std::nullopt, 1, 0}}) == 1, "Scene mount");
    const auto snapshot = tree->snapshot().value();
    const auto root = snapshot.components.front().handle;
    core::LayoutStyle layout;
    layout.preferred_width = 8;
    layout.preferred_height = 8;
    const auto frame = core::arrangeLayout(core::measureLayout(snapshot,
        std::array{core::LayoutNode{root, layout, {}}}).value()).value();
    const std::array<core::DrawCommand, 1> draws{core::FillRect{{1, 1, 6, 5}, color}};
    return core::buildDisplayList(frame, std::array{core::RenderNode{root, false, draws}}).value();
}

void verifyPixels(const sdk::OffscreenImage& image, core::RenderColor color, bool whole = false) {
    check(image.width == target.width && image.height == target.height && image.pixels.size() == 64,
          "Unexpected frame dimensions");
    for (std::size_t y = 0; y != target.height; ++y)
        for (std::size_t x = 0; x != target.width; ++x) {
            const auto expected = whole || (x >= 1 && x < 7 && y >= 1 && y < 6) ? color : clear;
            check(image.pixels[y * target.width + x] == expected, "Borrowed rendering pixel mismatch");
            ++pixels;
        }
}

constexpr std::array<std::byte, 8> host_bytes{std::byte{1}, std::byte{7}, std::byte{31}, std::byte{211},
    std::byte{55}, std::byte{123}, std::byte{9}, std::byte{255}};

struct HostCopy {
    gfx::Fence fence;
    gfx::BufferPtr readback;
};

HostCopy hostCopy(gfx::Device& host, const gfx::BufferPtr& upload) {
    auto readback = take(host.createBuffer({host_bytes.size(), gfx::Memory::Readback}));
    auto command = take(host.createCommandList());
    take(command->begin());
    take(command->copyBuffer(upload, readback, host_bytes.size()));
    take(command->end());
    const auto fence = take(host.queue().submit(*command));
    return {fence, std::move(readback)};
}

void finishCopy(gfx::Device& host, HostCopy& copy) {
    take(host.queue().wait(copy.fence));
    check(take(copy.readback->read(0, host_bytes.size())) ==
          std::vector<std::byte>(host_bytes.begin(), host_bytes.end()), "Host copy data was changed");
    copy.readback.reset();
}

enum class CallbackMode { normal, decline, probe, lose };
struct Coordinator {
    CallbackMode mode = CallbackMode::normal;
    gfx::Device* device{};
    sdk::Renderer* renderer{};
    std::size_t calls{};
    std::optional<gfx::Fence> fence;
    std::optional<sdk::ErrorCode> error;
    bool duplicate_rejected{}, thread_rejected{}, reentry_rejected{}, removed{}, callback_failure{};
};

void coordinate(void* data, sdk::HostSubmission& request) noexcept {
    auto& host = *static_cast<Coordinator*>(data);
    ++host.calls;
    host.fence.reset();
    host.error.reset();
    try {
        if (host.mode == CallbackMode::decline) return;
        if (host.mode == CallbackMode::probe) {
            std::thread other([&] {
                host.thread_rejected = rejected(request.submit(), sdk::ErrorCode::wrong_thread);
            });
            other.join();
            host.reentry_rejected = rejected(host.renderer->submitFrame({}, target), sdk::ErrorCode::invalid_state) &&
                rejected(host.renderer->render({}, target), sdk::ErrorCode::invalid_state) &&
                rejected(host.renderer->resetGlyphAtlas(), sdk::ErrorCode::invalid_state);
        }
        if (host.mode == CallbackMode::lose) {
            host.removed = bool(host.device->removeForTesting());
            if (!host.removed) return;
        }
        auto result = request.submit();
        if (result) host.fence = *result;
        else host.error = result.error().code;
        if (host.mode == CallbackMode::probe)
            host.duplicate_rejected = rejected(request.submit(), sdk::ErrorCode::invalid_state);
    } catch (...) {
        host.callback_failure = true;
    }
}

sdk::ExternalDeviceContext coordinated(const std::shared_ptr<gfx::Device>& host,
                                       const std::shared_ptr<Coordinator>& state) {
    state->device = host.get();
    return {host, &host->queue(), sdk::SubmissionOwner::host, coordinate, state};
}

void rejectContexts(const std::shared_ptr<gfx::Device>& host, const std::shared_ptr<gfx::Device>& other,
                    const sdk::Options& valid) {
    const auto baseline = take(host->resourceStatistics());
    auto context = direct(host);
    context.device.reset();
    check(rejected(sdk::Renderer::createExternal(context, valid), sdk::ErrorCode::invalid_argument), "Null device accepted");
    context = direct(host);
    context.device = std::shared_ptr<gfx::Device>(std::shared_ptr<gfx::Device>{}, host.get());
    check(rejected(sdk::Renderer::createExternal(context, valid), sdk::ErrorCode::invalid_argument), "Non-owning device alias accepted");
    context = direct(host);
    context.queue = nullptr;
    check(rejected(sdk::Renderer::createExternal(context, valid), sdk::ErrorCode::invalid_argument), "Null queue accepted");
    context.queue = &other->queue();
    check(rejected(sdk::Renderer::createExternal(context, valid), sdk::ErrorCode::wrong_device), "Foreign queue accepted");
    context = direct(host);
    context.submission_owner = sdk::SubmissionOwner::host;
    check(rejected(sdk::Renderer::createExternal(context, valid), sdk::ErrorCode::invalid_argument), "Missing callback accepted");
    context = direct(host);
    context.submit = coordinate;
    check(rejected(sdk::Renderer::createExternal(context, valid), sdk::ErrorCode::invalid_argument), "Callback on direct path accepted");
    context = direct(host);
    context.user_data = std::make_shared<int>(1);
    check(rejected(sdk::Renderer::createExternal(context, valid), sdk::ErrorCode::invalid_argument), "Callback state on direct path accepted");
    context = direct(host);
    context.user_data = std::shared_ptr<void>(std::make_shared<int>(1), nullptr);
    check(rejected(sdk::Renderer::createExternal(context, valid), sdk::ErrorCode::invalid_argument), "Owned null callback state on direct path accepted");
    auto callback_state = std::make_shared<Coordinator>();
    context = coordinated(host, callback_state);
    context.user_data = std::shared_ptr<void>(std::shared_ptr<void>{}, callback_state.get());
    check(rejected(sdk::Renderer::createExternal(context, valid), sdk::ErrorCode::invalid_argument), "Non-owning callback state accepted");
    context = direct(host);
    context.submission_owner = static_cast<sdk::SubmissionOwner>(99);
    check(rejected(sdk::Renderer::createExternal(context, valid), sdk::ErrorCode::invalid_argument), "Unknown submit owner accepted");
    auto invalid = valid;
    invalid.backend = sdk::Backend::vulkan;
    invalid.exact_adapter.reset();
    check(rejected(sdk::Renderer::createExternal(direct(host), invalid), sdk::ErrorCode::unsupported_backend), "Unsupported backend accepted");
    invalid = valid;
    invalid.adapter_class = sdk::AdapterClass::hardware;
    check(rejected(sdk::Renderer::createExternal(direct(host), invalid), sdk::ErrorCode::wrong_device), "Wrong adapter class accepted");
    invalid = valid;
    invalid.exact_adapter = sdk::AdapterId{sdk::Backend::d3d12, host->caps().adapterId.value ^ 1};
    check(rejected(sdk::Renderer::createExternal(direct(host), invalid), sdk::ErrorCode::wrong_device), "Wrong exact adapter accepted");
    invalid = valid;
    invalid.validation = true;
    check(rejected(sdk::Renderer::createExternal(direct(host), invalid), sdk::ErrorCode::unsupported_capability), "Host validation impersonated");
    invalid = valid;
    invalid.surface = sdk::SurfaceKind::presentation;
    check(rejected(sdk::Renderer::createExternal(direct(host), invalid), sdk::ErrorCode::unsupported_target), "Presentation accepted");
    invalid = valid;
    invalid.fallback = sdk::Fallback::mock;
    check(rejected(sdk::Renderer::createExternal(direct(host), invalid), sdk::ErrorCode::invalid_argument), "External Mock accepted");
    invalid = valid;
    invalid.enable_device_loss_testing = true;
    check(rejected(sdk::Renderer::createExternal(direct(host), invalid), sdk::ErrorCode::invalid_argument), "Host loss testing exposed");
    bool thread_rejected{};
    context = direct(host);
    std::thread worker([&] {
        // SDK checkStatus uses InvalidState for its creating-thread violation.
        thread_rejected = rejected(sdk::Renderer::createExternal(context, valid), sdk::ErrorCode::invalid_state);
    });
    worker.join();
    check(thread_rejected, "External creation did not respect SDK thread affinity");
    const auto after = take(host->resourceStatistics());
    check(after.uniqueResources == baseline.uniqueResources && after.pendingSubmissions == baseline.pendingSubmissions,
          "Rejected contexts acquired native resources or submitted");
}

void sharedQueueContracts() {
    auto host = hostDevice();
    auto foreign = hostDevice();
    auto valid = options();
    valid.exact_adapter = sdk::AdapterId{sdk::Backend::d3d12, host->caps().adapterId.value};
    rejectContexts(host, foreign, valid);

    auto upload = take(host->createBuffer({host_bytes.size(), gfx::Memory::Upload}));
    take(upload->write(0, host_bytes));
    const auto baseline = take(host->resourceStatistics());
    auto foreign_upload = take(foreign->createBuffer({host_bytes.size(), gfx::Memory::Upload}));
    take(foreign_upload->write(0, host_bytes));
    auto foreign_copy = hostCopy(*foreign, foreign_upload);

    auto state = std::make_shared<Coordinator>();
    auto renderer = must(sdk::Renderer::createExternal(coordinated(host, state), valid));
    state->renderer = renderer.get();
    check(renderer->selection().device_ownership == sdk::DeviceOwnership::host &&
          renderer->selection().submission_owner == sdk::SubmissionOwner::host &&
          renderer->selection().adapter->id == *valid.exact_adapter &&
          renderer->selection().sdk_fingerprint == gfx::buildFingerprint(), "Borrowed selection identity changed");
    check(!renderer->selection().capabilities.device_recovery && !renderer->selection().capabilities.device_loss_testing &&
          !renderer->selection().capabilities.surface_frames && !renderer->selection().capabilities.gpu_pass_timing,
          "External renderer advertised host-owned operations");
    check(rejected(renderer->recoverDevice(), sdk::ErrorCode::unsupported_capability) &&
          rejected(renderer->removeDeviceForTesting(), sdk::ErrorCode::unsupported_capability) &&
          rejected(renderer->attachSurface({}), sdk::ErrorCode::unsupported_capability), "External host ownership was not enforced");
    take(host->checkStatus());
    check(rejected(renderer->frameFence({}), sdk::ErrorCode::invalid_argument), "Empty frame fence accepted");
    check(nativeRejected(host->queue().wait(foreign_copy.fence, 0ms), gfx::ErrorCode::WrongDevice),
          "Host accepted foreign native fence");
    finishCopy(*foreign, foreign_copy);

    const auto list = scene(red);
    const auto next = scene(green);
    auto before = hostCopy(*host, upload);
    state->mode = CallbackMode::decline;
    check(rejected(renderer->submitFrame(list, target), sdk::ErrorCode::submission_declined), "Decline was not a cancellation");
    check(must(renderer->resourceStatistics()).pending_frames == 0 && !state->fence,
          "Decline published a frame");
    auto after_decline = hostCopy(*host, upload);
    check(after_decline.fence.value == before.fence.value + 1 && after_decline.fence.device == before.fence.device,
          "Declined UI commands advanced host queue");
    finishCopy(*host, before);
    finishCopy(*host, after_decline);

    state->mode = CallbackMode::probe;
    const auto first = must(renderer->submitFrame(list, target));
    const auto first_fence = must(renderer->frameFence(first));
    check(state->fence && sameFence(first_fence, *state->fence) && state->thread_rejected &&
          state->duplicate_rejected && state->reentry_rejected && !state->callback_failure,
          "Host callback did not enforce single-use and thread/reentry boundaries");
    check(first_fence.value == after_decline.fence.value + 1 && first_fence.device == after_decline.fence.device,
          "UI did not submit on the host queue");
    auto interleaved = hostCopy(*host, upload);
    state->mode = CallbackMode::normal;
    const auto second = must(renderer->submitFrame(next, target));
    const auto second_fence = must(renderer->frameFence(second));
    check(interleaved.fence.value == first_fence.value + 1 && second_fence.value == interleaved.fence.value + 1 &&
          second_fence.device == first_fence.device, "Host and UI queue order differed");
    const auto third = must(renderer->submitFrame(list, target));
    const auto fourth = must(renderer->submitFrame(next, target));
    const auto calls = state->calls;
    check(rejected(renderer->submitFrame(list, target), sdk::ErrorCode::queue_full) && state->calls == calls,
          "Full queue called host or submitted");
    check(must(renderer->resourceStatistics()).pending_frames == 4, "Missing pending frames");
    check(rejected(renderer->finishFrame(second, -1ms), sdk::ErrorCode::invalid_argument) &&
          sameFence(must(renderer->frameFence(second)), second_fence), "Rejected wait consumed the live frame");

    auto direct_renderer = must(sdk::Renderer::createExternal(direct(host), valid));
    check(direct_renderer->selection().submission_owner == sdk::SubmissionOwner::renderer,
          "Direct external submission owner mismatch");
    check(rejected(direct_renderer->frameFence(first), sdk::ErrorCode::wrong_device) &&
          rejected(direct_renderer->finishFrame(first), sdk::ErrorCode::wrong_device),
          "Renderer sharing the same device accepted another renderer's ticket");
    bool thread_rejected{};
    std::thread worker([&] {
        thread_rejected = rejected(renderer->frameFence(first), sdk::ErrorCode::wrong_thread) &&
            rejected(renderer->submitFrame(list, target), sdk::ErrorCode::wrong_thread);
    });
    worker.join();
    check(thread_rejected && state->calls == calls, "Wrong-thread frame access reached host callback");

    verifyPixels(must(renderer->finishFrame(fourth)), green);
    must(renderer->discardFrame(second));
    verifyPixels(must(renderer->finishFrame(first)), red);
    must(renderer->discardFrame(third));
    check(rejected(renderer->frameFence(first), sdk::ErrorCode::stale_frame) &&
          rejected(renderer->discardFrame(third), sdk::ErrorCode::stale_frame), "Consumed/cancelled frame was accepted");
    check(must(renderer->resourceStatistics()).pending_frames == 0, "Frame slots did not retire");
    finishCopy(*host, interleaved);

    auto direct_marker = hostCopy(*host, upload);
    const auto direct_ticket = must(direct_renderer->submitFrame(list, target));
    const auto direct_fence = must(direct_renderer->frameFence(direct_ticket));
    check(direct_fence.device == direct_marker.fence.device &&
          direct_fence.value == direct_marker.fence.value + 1 && state->calls == calls,
          "Explicit UI-direct path did not use the same host queue");
    verifyPixels(must(direct_renderer->finishFrame(direct_ticket)), red);
    finishCopy(*host, direct_marker);
    direct_renderer.reset();

    // All independent geometry/viewport submission entrypoints use the same coordinator.
    const auto prior_calls = state->calls;
    constexpr std::array vertices{sdk::GeometryVertex{1, 1, 0, 0, red}, sdk::GeometryVertex{7, 1, 0, 0, red},
        sdk::GeometryVertex{7, 6, 0, 0, red}, sdk::GeometryVertex{1, 6, 0, 0, red}};
    constexpr std::array<std::uint32_t, 6> indices{0, 1, 2, 0, 2, 3};
    verifyPixels(must(renderer->renderGeometry({vertices, indices, {}}, target)), red);
    check(state->calls == prior_calls + 1, "Geometry bypassed host submission");
    {
        constexpr std::array<core::RenderColor, 4> texels{green, green, green, green};
        auto image = must(renderer->uploadViewport({2, 2, sdk::Format::rgba8_unorm, 8, std::as_bytes(std::span(texels))}));
        check(state->calls == prior_calls + 2, "Viewport upload bypassed host submission");
        auto output = must(renderer->render({}, target, {1.0, sdk::ViewportLayer{image, {0, 0, 8, 8}}}));
        verifyPixels(std::get<sdk::OffscreenImage>(output), green, true);
        constexpr std::array depth_vertices{sdk::ViewportVertex3D{-1, 1, 0.5f, 1, red},
            sdk::ViewportVertex3D{1, 1, 0.5f, 1, red}, sdk::ViewportVertex3D{1, -1, 0.5f, 1, red},
            sdk::ViewportVertex3D{-1, -1, 0.5f, 1, red}};
        auto depth = must(renderer->renderDepthViewport(depth_vertices, indices, target));
        check(state->calls == prior_calls + 4, "Depth viewport bypassed host submission");
        output = must(renderer->render({}, target, {1.0, sdk::ViewportLayer{depth, {0, 0, 8, 8}}}));
        verifyPixels(std::get<sdk::OffscreenImage>(output), red, true);
    }

    const auto pending = must(renderer->submitFrame(list, target));
    const auto pending_fence = must(renderer->frameFence(pending));
    // Destroy UI while this ticket is still published, then complete on the host.
    renderer.reset();
    state->renderer = nullptr;
    take(host->checkStatus());
    take(host->queue().wait(pending_fence));
    auto surviving = hostCopy(*host, upload);
    check(surviving.fence.value == pending_fence.value + 1, "UI destruction submitted or waited the whole host queue");
    finishCopy(*host, surviving);
    const auto final = take(host->resourceStatistics());
    check(final.pendingSubmissions == 0 && final.uniqueResources == baseline.uniqueResources &&
          final.resourceAllocationBytes == baseline.resourceAllocationBytes, "UI native resources did not retire to host baseline");
    check(!state->callback_failure, "Host callback failed unexpectedly");
}

void lossContracts() {
    auto host = hostDevice(true);
    check(host->caps().deviceLossInjection && host->caps().deviceRecovery, "WARP does not expose opted-in loss testing/recovery");
    auto state = std::make_shared<Coordinator>();
    auto renderer = must(sdk::Renderer::createExternal(coordinated(host, state), options()));
    const auto list = scene(red);
    const auto retired = must(renderer->submitFrame(list, target));
    const auto retired_fence = must(renderer->frameFence(retired));
    state->mode = CallbackMode::lose;
    const auto failed = renderer->submitFrame(list, target);
    check(state->removed && state->error == sdk::ErrorCode::device_lost &&
          rejected(failed, sdk::ErrorCode::device_lost) && !state->fence,
          "SDK submit failure after host device loss did not propagate");
    check(rejected(renderer->frameFence(retired), sdk::ErrorCode::device_lost) &&
          rejected(renderer->finishFrame(retired), sdk::ErrorCode::device_lost) &&
          rejected(renderer->recoverDevice(), sdk::ErrorCode::unsupported_capability) &&
          rejected(renderer->removeDeviceForTesting(), sdk::ErrorCode::unsupported_capability),
          "Lost borrowed renderer exposed host recovery or accepted stale native work");
    auto restored = std::shared_ptr<gfx::Device>(take(host->recover()));
    auto replacement = must(sdk::Renderer::createExternal(direct(restored), options()));
    check(rejected(replacement->frameFence(retired), sdk::ErrorCode::wrong_device) &&
          nativeRejected(restored->queue().wait(retired_fence, 0ms), gfx::ErrorCode::WrongDevice),
          "Recovered host accepted the previous frame/fence owner");
    const auto ticket = must(replacement->submitFrame(list, target));
    verifyPixels(must(replacement->finishFrame(ticket)), red);
    renderer.reset();
    take(restored->checkStatus());
    check(!state->callback_failure, "Loss callback threw");
}

void validationContracts() {
    gfx::DeviceDesc desc;
    desc.backend = gfx::Backend::D3D12;
    desc.softwareAdapter = true;
    desc.validation = true;
    auto host = std::shared_ptr<gfx::Device>(take(gfx::createDevice(desc)));
    auto requested = options();
    requested.validation = true;
    const auto before = take(host->validationErrorCount());
    auto renderer = must(sdk::Renderer::createExternal(direct(host), requested));
    const auto image = must(renderer->finishFrame(must(renderer->submitFrame(scene(red), target))));
    verifyPixels(image, red);
    check(image.validation_errors && *image.validation_errors == before &&
          take(host->validationErrorCount()) == before, "External validation diagnostics changed");
    renderer.reset();
    take(host->checkStatus());
}

void strongLifetime() {
    auto host = hostDevice();
    auto renderer = must(sdk::Renderer::createExternal(direct(host), options()));
    std::weak_ptr<gfx::Device> weak = host;
    host.reset();
    check(!weak.expired(), "Renderer did not retain host device lifetime");
    const auto ticket = must(renderer->submitFrame(scene(green), target));
    verifyPixels(must(renderer->finishFrame(ticket)), green);
    renderer.reset();
    check(weak.expired(), "Renderer leaked its host device reference");
}
} // namespace

int main() {
    try {
        sharedQueueContracts();
        lossContracts();
        validationContracts();
        strongLifetime();
        std::cout << "context_fingerprint=" << gfx::buildFingerprint() << " checks=" << checks
                  << " exact_pixels=" << pixels << " host_submit=pass direct_submit=pass loss=pass validation=pass lifetime=pass\n";
        return EXIT_SUCCESS;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return EXIT_FAILURE;
    }
}

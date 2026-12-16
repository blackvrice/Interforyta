#pragma once

#if defined(GRAPHICSUI_USE_GRAPHORYTA)
#include <graphoryta/graphoryta.hpp>
#else
#include <graphics/Graphics.hpp>
#endif
#include <graphics-ui/sdk/renderer.hpp>

#include <optional>
#include <thread>

namespace graphics_ui::sdk {

#if defined(GRAPHICSUI_USE_GRAPHORYTA)
namespace gpu = ::graphoryta;
#else
namespace gpu = ::gfx;
#endif

// A synchronous, single-use submission request. Only the validated graphics
// queue and renderer-owned closed list can be submitted. The request is valid
// inside the callback only; never retain it or call it after callback return.
class HostSubmission {
public:
    HostSubmission(const HostSubmission&) = delete;
    HostSubmission& operator=(const HostSubmission&) = delete;
    HostSubmission(HostSubmission&&) = delete;
    HostSubmission& operator=(HostSubmission&&) = delete;

    // Calling twice or on another thread is rejected before queue access.
    // Success is the real SDK fence. Errors expose the code/native code here;
    // the renderer's operation also reports the original diagnostic message.
    [[nodiscard]] Result<gpu::Fence> submit() noexcept;

private:
    friend class Renderer;
    HostSubmission(gpu::CommandQueue& queue, gpu::CommandList& commands, std::string_view operation) noexcept;

    gpu::CommandQueue& queue_;
    gpu::CommandList& commands_;
    std::string_view operation_;
    const std::thread::id owner_;
    std::optional<Result<gpu::Fence>> result_;
};

// Called synchronously on the creating thread. The host may decline by not
// invoking submit(), or interleave its own work on the same SDK queue.
// Never reenter or destroy this Renderer from the callback.
using HostSubmitCallback = void (*)(void* user_data, HostSubmission& request) noexcept;

struct ExternalDeviceContext {
    // The host supplies a strong reference to preserve the device while UI
    // resources/submissions exist. A host reference can outlive the renderer.
    std::shared_ptr<gpu::Device> device;
    gpu::CommandQueue* queue{}; // Must be exactly &device->queue().
    SubmissionOwner submission_owner = SubmissionOwner::host;
    HostSubmitCallback submit{};
    std::shared_ptr<void> user_data;
};

struct ExternalRenderTarget {
    gpu::TexturePtr texture;
    // A normal same-device RGBA8 render-target texture, not a swapchain buffer.
    // The UI initializes its entire contents; host uses the returned fence and state.
    gpu::ResourceState final_state = gpu::ResourceState::ShaderRead;
};

struct ExternalFrameReceipt {
    gpu::Fence fence;
    std::uint64_t tree_revision{};
    std::uint32_t width{}, height{};
    FrameStatistics statistics;
};

} // namespace graphics_ui::sdk

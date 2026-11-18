#pragma once

#include "draw_plan.hpp"
#include <graphics/Graphics.hpp>

namespace graphics_ui::sdk_study {

class SdkFailure final : public std::runtime_error {
public:
    gfx::ErrorCode code;
    SdkFailure(std::string_view operation, const gfx::Error& error)
        : std::runtime_error(std::string(operation) + ": " + error.message), code(error.code) {}
};

template<class T>
T require(gfx::Result<T> result, std::string_view operation) {
    if (!result) throw SdkFailure(operation, result.error());
    if constexpr (!std::is_void_v<T>) return std::move(*result);
}

struct Readback {
    gfx::Fence fence;
    gfx::BufferPtr buffer;
    gfx::TextureFootprint footprint;
    int width{}, height{};
    std::unique_ptr<gfx::CommandList> timestamp_source;
};

class Renderer {
    std::unique_ptr<gfx::Device> device_;
    gfx::GraphicsPipelineDesc pipeline_;
public:
    explicit Renderer(gfx::DeviceDesc desc);
    gfx::Device& device() { return *device_; }
    Readback submit(const DrawPlan& plan, bool measure_render_pass = false);
    Bitmap finish(const Readback& frame);
    void recover();
};

} // namespace graphics_ui::sdk_study

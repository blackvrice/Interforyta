#pragma once

#include <graphics-ui/core/core.hpp>
#include <graphics-ui/core/render.hpp>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace graphics_ui::sdk {

// Metal 렌더러 초기화 옵션이다 (macOS 전용, Core 공개 헤더와 완전 분리).
struct MetalRendererOptions {
    bool prefer_low_power{false};
    bool enable_gpu_validation{false};
    void* borrowed_mtl_device{nullptr};        // 비소유 외부 id<MTLDevice> (null이면 기본 시스템 장치 생성)
    void* borrowed_mtl_command_queue{nullptr}; // 비소유 외부 id<MTLCommandQueue>
};

// Metal 오프스크린 렌더링 캡처 결과다 (RGBA8 premultiplied/straight 바이트 버퍼).
struct MetalOffscreenCapture {
    std::uint32_t width{};
    std::uint32_t height{};
    std::vector<std::uint8_t> rgba8_pixels;
    std::uint64_t draw_calls{};
    double gpu_time_ms{};
};

// Metal 렌더러 런타임 진단 통계다.
struct MetalRendererDiagnostics {
    std::string device_name;
    bool using_borrowed_device{};
    std::size_t live_surfaces{};
    std::uint64_t total_frames_submitted{};
    std::uint64_t completed_fences{};
};

// P11-06: macOS Metal 제품 렌더러다.
// Core DisplayList를 Metal 파이프라인으로 렌더링하며, Offscreen Readback,
// CAMetalLayer Native Presentation, External Borrowed MTLTexture 제로카피 합성을 제공한다.
class MetalRenderer {
public:
    [[nodiscard]] static core::Result<std::unique_ptr<MetalRenderer>> create(
        const MetalRendererOptions& options = {});

    MetalRenderer(const MetalRenderer&) = delete;
    MetalRenderer& operator=(const MetalRenderer&) = delete;
    ~MetalRenderer() noexcept;

    // Offscreen RGBA8 텍스처로 DisplayList를 렌더링하고 GPU 완료 후 픽셀을 읽는다.
    [[nodiscard]] core::Result<MetalOffscreenCapture> renderOffscreen(
        const core::DisplayList& display_list,
        std::uint32_t width,
        std::uint32_t height,
        core::RenderColor clear_color);

    // 외부 호스트가 소유한 id<MTLTexture>(RGBA8Unorm/BGRA8Unorm)에 제로카피 합성한다.
    // GraphicsUI는 외부 텍스처를 소유하거나 해제하지 않는다.
    [[nodiscard]] core::Result<std::uint64_t> renderToExternalTexture(
        void* borrowed_mtl_texture,
        const core::DisplayList& display_list,
        core::RenderColor clear_color);

    // CAMetalLayer(불투명 void*) 기반 Native Surface 등록·리사이즈·프레젠트·파괴.
    [[nodiscard]] core::Result<std::uint64_t> attachMetalLayerSurface(
        void* ca_metal_layer,
        std::uint32_t width,
        std::uint32_t height,
        double dpi_scale = 1.0);
    [[nodiscard]] core::Result<void> resizeMetalLayerSurface(
        std::uint64_t surface_id,
        std::uint32_t width,
        std::uint32_t height,
        double dpi_scale = 1.0);
    [[nodiscard]] core::Result<std::uint64_t> presentMetalLayerSurface(
        std::uint64_t surface_id,
        const core::DisplayList& display_list,
        core::RenderColor clear_color);
    [[nodiscard]] core::Result<void> detachMetalLayerSurface(std::uint64_t surface_id);

    [[nodiscard]] MetalRendererDiagnostics diagnostics() const;

private:
    struct Impl;
    explicit MetalRenderer(std::unique_ptr<Impl> impl) noexcept;
    std::unique_ptr<Impl> impl_;
};

} // namespace graphics_ui::sdk

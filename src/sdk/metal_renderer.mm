// P11-06: macOS Metal 제품 렌더러 구현체다.
// Offscreen RGBA8 Readback, External Borrowed MTLDevice/MTLTexture 제로카피 합성,
// CAMetalLayer Native Swapchain Present 및 완료 Fence 수명 계약을 구현한다.

#include <graphics-ui/sdk/metal_renderer.hpp>
#include "metal_shaders.hpp"

#if defined(__APPLE__)

#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#import <QuartzCore/CAMetalLayer.h>

#include <algorithm>
#include <chrono>
#include <cstring>
#include <unordered_map>

namespace graphics_ui::sdk {
namespace {

struct MetalUiVertex {
    float px;
    float py;
    float u;
    float v;
    float r;
    float g;
    float b;
    float a;
};

struct MetalUiUniforms {
    float viewport_w;
    float viewport_h;
    float pad0;
    float pad1;
};

struct MetalSurfaceEntry {
    CAMetalLayer* layer{nil};
    std::uint32_t width{};
    std::uint32_t height{};
    double dpi_scale{1.0};
};

void appendQuad(
    std::vector<MetalUiVertex>& verts,
    float x, float y, float w, float h,
    core::RenderColor c0, core::RenderColor c1) {
    if (w <= 0.0f || h <= 0.0f) return;
    const float r0 = static_cast<float>(c0.red) / 255.0f;
    const float g0 = static_cast<float>(c0.green) / 255.0f;
    const float b0 = static_cast<float>(c0.blue) / 255.0f;
    const float a0 = static_cast<float>(c0.alpha) / 255.0f;

    const float r1 = static_cast<float>(c1.red) / 255.0f;
    const float g1 = static_cast<float>(c1.green) / 255.0f;
    const float b1 = static_cast<float>(c1.blue) / 255.0f;
    const float a1 = static_cast<float>(c1.alpha) / 255.0f;

    const MetalUiVertex tl{x, y, 0.0f, 0.0f, r0, g0, b0, a0};
    const MetalUiVertex tr{x + w, y, 1.0f, 0.0f, r0, g0, b0, a0};
    const MetalUiVertex bl{x, y + h, 0.0f, 1.0f, r1, g1, b1, a1};
    const MetalUiVertex br{x + w, y + h, 1.0f, 1.0f, r1, g1, b1, a1};

    verts.push_back(tl);
    verts.push_back(tr);
    verts.push_back(br);
    verts.push_back(tl);
    verts.push_back(br);
    verts.push_back(bl);
}

void buildVerticesFromDisplayList(
    const core::DisplayList& dl,
    std::vector<MetalUiVertex>& verts) {
    verts.clear();
    verts.reserve(dl.commands().size() * 6);
    for (const auto& cmd : dl.commands()) {
        if (const auto* fill = std::get_if<core::FillRect>(&cmd)) {
            appendQuad(
                verts,
                static_cast<float>(fill->bounds.x),
                static_cast<float>(fill->bounds.y),
                static_cast<float>(fill->bounds.width),
                static_cast<float>(fill->bounds.height),
                fill->color,
                fill->color);
        } else if (const auto* grad = std::get_if<core::LinearGradient>(&cmd)) {
            appendQuad(
                verts,
                static_cast<float>(grad->bounds.x),
                static_cast<float>(grad->bounds.y),
                static_cast<float>(grad->bounds.width),
                static_cast<float>(grad->bounds.height),
                grad->start_color,
                grad->end_color);
        }
    }
}

} // namespace

struct MetalRenderer::Impl {
    id<MTLDevice> device{nil};
    id<MTLCommandQueue> queue{nil};
    id<MTLRenderPipelineState> pipeline_rgba8{nil};
    id<MTLRenderPipelineState> pipeline_bgra8{nil};
    bool borrowed_device{false};
    bool borrowed_queue{false};
    std::string device_name;
    std::uint64_t next_surface_id{1};
    std::unordered_map<std::uint64_t, MetalSurfaceEntry> surfaces;
    std::uint64_t total_frames{0};
    std::uint64_t completed_fences{0};

    core::Result<void> encodeAndSubmit(
        id<MTLTexture> target_tex,
        const core::DisplayList& dl,
        core::RenderColor clear_color,
        std::uint64_t* out_draw_calls,
        double* out_gpu_ms,
        id<CAMetalDrawable> drawable_to_present) {
        @autoreleasepool {
            if (!target_tex) return std::unexpected(core::ErrorCode::invalid_argument);
            const NSUInteger w = target_tex.width;
            const NSUInteger h = target_tex.height;
            if (w == 0 || h == 0) return std::unexpected(core::ErrorCode::invalid_argument);

            std::vector<MetalUiVertex> verts;
            buildVerticesFromDisplayList(dl, verts);

            id<MTLCommandBuffer> cmd_buf = [queue commandBuffer];
            if (!cmd_buf) return std::unexpected(core::ErrorCode::unsupported);

            MTLRenderPassDescriptor* rpd = [MTLRenderPassDescriptor renderPassDescriptor];
            rpd.colorAttachments[0].texture = target_tex;
            rpd.colorAttachments[0].loadAction = MTLLoadActionClear;
            rpd.colorAttachments[0].storeAction = MTLStoreActionStore;
            rpd.colorAttachments[0].clearColor = MTLClearColorMake(
                static_cast<double>(clear_color.red) / 255.0,
                static_cast<double>(clear_color.green) / 255.0,
                static_cast<double>(clear_color.blue) / 255.0,
                static_cast<double>(clear_color.alpha) / 255.0);

            id<MTLRenderCommandEncoder> enc = [cmd_buf renderCommandEncoderWithDescriptor:rpd];
            if (!enc) return std::unexpected(core::ErrorCode::unsupported);

            id<MTLRenderPipelineState> pso =
                (target_tex.pixelFormat == MTLPixelFormatBGRA8Unorm) ? pipeline_bgra8 : pipeline_rgba8;
            [enc setRenderPipelineState:pso];

            MTLViewport vp{0.0, 0.0, static_cast<double>(w), static_cast<double>(h), 0.0, 1.0};
            [enc setViewport:vp];

            std::uint64_t draw_calls = 0;
            if (!verts.empty()) {
                id<MTLBuffer> vbuf = [device newBufferWithBytes:verts.data()
                                                         length:verts.size() * sizeof(MetalUiVertex)
                                                        options:MTLResourceStorageModeShared];
                MetalUiUniforms uniforms{static_cast<float>(w), static_cast<float>(h), 0.0f, 0.0f};
                [enc setVertexBuffer:vbuf offset:0 atIndex:0];
                [enc setVertexBytes:&uniforms length:sizeof(uniforms) atIndex:1];
                [enc drawPrimitives:MTLPrimitiveTypeTriangle
                        vertexStart:0
                        vertexCount:static_cast<NSUInteger>(verts.size())];
                draw_calls = 1;
            }
            [enc endEncoding];

            if (drawable_to_present) {
                [cmd_buf presentDrawable:drawable_to_present];
            }

            const auto t0 = std::chrono::steady_clock::now();
            [cmd_buf commit];
            [cmd_buf waitUntilCompleted];
            const double wall_ms =
                std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();

            if (cmd_buf.status != MTLCommandBufferStatusCompleted) {
                return std::unexpected(core::ErrorCode::unsupported);
            }

            ++total_frames;
            ++completed_fences;
            if (out_draw_calls) *out_draw_calls = draw_calls;
            if (out_gpu_ms) {
                const CFTimeInterval gpu_dt = cmd_buf.GPUEndTime - cmd_buf.GPUStartTime;
                *out_gpu_ms = (gpu_dt > 0.0) ? (gpu_dt * 1000.0) : wall_ms;
            }
            return {};
        }
    }
};

MetalRenderer::MetalRenderer(std::unique_ptr<Impl> impl) noexcept
    : impl_(std::move(impl)) {}

MetalRenderer::~MetalRenderer() noexcept = default;

core::Result<std::unique_ptr<MetalRenderer>> MetalRenderer::create(const MetalRendererOptions& options) {
    @autoreleasepool {
        auto impl = std::make_unique<Impl>();
        if (options.borrowed_mtl_device) {
            impl->device = (__bridge id<MTLDevice>)options.borrowed_mtl_device;
            impl->borrowed_device = true;
        } else {
            impl->device = MTLCreateSystemDefaultDevice();
            impl->borrowed_device = false;
        }
        if (!impl->device) {
            return std::unexpected(core::ErrorCode::unsupported);
        }
        impl->device_name = impl->device.name ? std::string([impl->device.name UTF8String]) : "Apple Metal Device";

        if (options.borrowed_mtl_command_queue) {
            impl->queue = (__bridge id<MTLCommandQueue>)options.borrowed_mtl_command_queue;
            impl->borrowed_queue = true;
        } else {
            impl->queue = [impl->device newCommandQueue];
            impl->borrowed_queue = false;
        }
        if (!impl->queue) {
            return std::unexpected(core::ErrorCode::unsupported);
        }

        NSError* err = nil;
        NSString* src = [NSString stringWithUTF8String:kMetalUiShaderSource];
        id<MTLLibrary> lib = [impl->device newLibraryWithSource:src options:nil error:&err];
        if (!lib || err) {
            return std::unexpected(core::ErrorCode::unsupported);
        }
        id<MTLFunction> vs = [lib newFunctionWithName:@"ui_vertex_main"];
        id<MTLFunction> fs = [lib newFunctionWithName:@"ui_fragment_solid"];
        if (!vs || !fs) {
            return std::unexpected(core::ErrorCode::unsupported);
        }

        auto makePipeline = [&](MTLPixelFormat fmt) -> id<MTLRenderPipelineState> {
            MTLRenderPipelineDescriptor* desc = [[MTLRenderPipelineDescriptor alloc] init];
            desc.vertexFunction = vs;
            desc.fragmentFunction = fs;
            desc.colorAttachments[0].pixelFormat = fmt;
            desc.colorAttachments[0].blendingEnabled = YES;
            desc.colorAttachments[0].rgbBlendOperation = MTLBlendOperationAdd;
            desc.colorAttachments[0].alphaBlendOperation = MTLBlendOperationAdd;
            desc.colorAttachments[0].sourceRGBBlendFactor = MTLBlendFactorSourceAlpha;
            desc.colorAttachments[0].destinationRGBBlendFactor = MTLBlendFactorOneMinusSourceAlpha;
            desc.colorAttachments[0].sourceAlphaBlendFactor = MTLBlendFactorOne;
            desc.colorAttachments[0].destinationAlphaBlendFactor = MTLBlendFactorOneMinusSourceAlpha;
            NSError* perr = nil;
            return [impl->device newRenderPipelineStateWithDescriptor:desc error:&perr];
        };

        impl->pipeline_rgba8 = makePipeline(MTLPixelFormatRGBA8Unorm);
        impl->pipeline_bgra8 = makePipeline(MTLPixelFormatBGRA8Unorm);
        if (!impl->pipeline_rgba8 || !impl->pipeline_bgra8) {
            return std::unexpected(core::ErrorCode::unsupported);
        }

        return std::unique_ptr<MetalRenderer>(new MetalRenderer(std::move(impl)));
    }
}

core::Result<MetalOffscreenCapture> MetalRenderer::renderOffscreen(
    const core::DisplayList& display_list,
    std::uint32_t width,
    std::uint32_t height,
    core::RenderColor clear_color) {
    if (width == 0 || height == 0) {
        return std::unexpected(core::ErrorCode::invalid_argument);
    }

    @autoreleasepool {
        MTLTextureDescriptor* tdesc = [MTLTextureDescriptor
            texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm
                                         width:width
                                        height:height
                                     mipmapped:NO];
        tdesc.usage = MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead;
        tdesc.storageMode = MTLStorageModeShared;

        id<MTLTexture> tex = [impl_->device newTextureWithDescriptor:tdesc];
        if (!tex) return std::unexpected(core::ErrorCode::out_of_memory);

        MetalOffscreenCapture cap{};
        cap.width = width;
        cap.height = height;
        auto res = impl_->encodeAndSubmit(
            tex, display_list, clear_color, &cap.draw_calls, &cap.gpu_time_ms, nil);
        if (!res.has_value()) return std::unexpected(res.error());

        const std::size_t row_bytes = static_cast<std::size_t>(width) * 4u;
        cap.rgba8_pixels.resize(row_bytes * static_cast<std::size_t>(height));
        [tex getBytes:cap.rgba8_pixels.data()
          bytesPerRow:row_bytes
           fromRegion:MTLRegionMake2D(0, 0, width, height)
          mipmapLevel:0];
        return cap;
    }
}

core::Result<std::uint64_t> MetalRenderer::renderToExternalTexture(
    void* borrowed_mtl_texture,
    const core::DisplayList& display_list,
    core::RenderColor clear_color) {
    if (!borrowed_mtl_texture) {
        return std::unexpected(core::ErrorCode::invalid_argument);
    }
    id<MTLTexture> ext_tex = (__bridge id<MTLTexture>)borrowed_mtl_texture;
    auto res = impl_->encodeAndSubmit(ext_tex, display_list, clear_color, nullptr, nullptr, nil);
    if (!res.has_value()) return std::unexpected(res.error());
    return impl_->completed_fences;
}

core::Result<std::uint64_t> MetalRenderer::attachMetalLayerSurface(
    void* ca_metal_layer,
    std::uint32_t width,
    std::uint32_t height,
    double dpi_scale) {
    if (!ca_metal_layer || width == 0 || height == 0 || dpi_scale <= 0.0) {
        return std::unexpected(core::ErrorCode::invalid_argument);
    }
    CAMetalLayer* layer = (__bridge CAMetalLayer*)ca_metal_layer;
    layer.device = impl_->device;
    layer.pixelFormat = MTLPixelFormatBGRA8Unorm;
    layer.framebufferOnly = YES;
    layer.contentsScale = static_cast<CGFloat>(dpi_scale);
    layer.drawableSize = CGSizeMake(
        static_cast<CGFloat>(width) * static_cast<CGFloat>(dpi_scale),
        static_cast<CGFloat>(height) * static_cast<CGFloat>(dpi_scale));

    const std::uint64_t sid = impl_->next_surface_id++;
    impl_->surfaces.emplace(sid, MetalSurfaceEntry{layer, width, height, dpi_scale});
    return sid;
}

core::Result<void> MetalRenderer::resizeMetalLayerSurface(
    std::uint64_t surface_id,
    std::uint32_t width,
    std::uint32_t height,
    double dpi_scale) {
    auto it = impl_->surfaces.find(surface_id);
    if (it == impl_->surfaces.end()) return std::unexpected(core::ErrorCode::stale_handle);
    if (width == 0 || height == 0 || dpi_scale <= 0.0) {
        return std::unexpected(core::ErrorCode::invalid_argument);
    }
    it->second.width = width;
    it->second.height = height;
    it->second.dpi_scale = dpi_scale;
    it->second.layer.contentsScale = static_cast<CGFloat>(dpi_scale);
    it->second.layer.drawableSize = CGSizeMake(
        static_cast<CGFloat>(width) * static_cast<CGFloat>(dpi_scale),
        static_cast<CGFloat>(height) * static_cast<CGFloat>(dpi_scale));
    return {};
}

core::Result<std::uint64_t> MetalRenderer::presentMetalLayerSurface(
    std::uint64_t surface_id,
    const core::DisplayList& display_list,
    core::RenderColor clear_color) {
    auto it = impl_->surfaces.find(surface_id);
    if (it == impl_->surfaces.end()) return std::unexpected(core::ErrorCode::stale_handle);

    @autoreleasepool {
        id<CAMetalDrawable> drawable = [it->second.layer nextDrawable];
        if (!drawable) return std::unexpected(core::ErrorCode::busy);
        auto res = impl_->encodeAndSubmit(
            drawable.texture, display_list, clear_color, nullptr, nullptr, drawable);
        if (!res.has_value()) return std::unexpected(res.error());
        return impl_->completed_fences;
    }
}

core::Result<void> MetalRenderer::detachMetalLayerSurface(std::uint64_t surface_id) {
    auto it = impl_->surfaces.find(surface_id);
    if (it == impl_->surfaces.end()) return std::unexpected(core::ErrorCode::stale_handle);
    impl_->surfaces.erase(it);
    return {};
}

MetalRendererDiagnostics MetalRenderer::diagnostics() const {
    MetalRendererDiagnostics d{};
    d.device_name = impl_->device_name;
    d.using_borrowed_device = impl_->borrowed_device;
    d.live_surfaces = impl_->surfaces.size();
    d.total_frames_submitted = impl_->total_frames;
    d.completed_fences = impl_->completed_fences;
    return d;
}

} // namespace graphics_ui::sdk

#endif // defined(__APPLE__)

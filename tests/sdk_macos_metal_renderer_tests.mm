// P11-06: macOS Metal 제품 렌더러 검증 테스트다.
// Offscreen RGBA8 픽셀 오라클, External Borrowed MTLDevice/MTLTexture 제로카피 합성,
// 숨김 NSWindow + CAMetalLayer Present/Resize/Detach 누수 0을 검증한다.

#include <graphics-ui/sdk/metal_renderer.hpp>

#import <AppKit/AppKit.h>
#import <Metal/Metal.h>
#import <QuartzCore/CAMetalLayer.h>

#include <cmath>
#include <iostream>
#include <stdexcept>

namespace {

namespace core = graphics_ui::core;
namespace sdk = graphics_ui::sdk;

void require(bool cond, const char* msg) {
    if (!cond) throw std::runtime_error(msg);
}

} // namespace

int main() {
    @autoreleasepool {
        try {
            // 1. Owned MetalRenderer 생성 및 Offscreen 픽셀 오라클 검증
            auto r_res = sdk::MetalRenderer::create();
            require(r_res.has_value(), "MetalRenderer::create failed");
            auto& renderer = **r_res;

            core::DisplayList dl;
            dl.push(core::FillRect{{16.0, 16.0, 64.0, 64.0}, {240, 80, 40, 255}});

            const core::RenderColor clear_col{16, 24, 32, 255};
            auto cap_res = renderer.renderOffscreen(dl, 128, 128, clear_col);
            require(cap_res.has_value(), "renderOffscreen failed");
            const auto& cap = *cap_res;
            require(cap.rgba8_pixels.size() == 128u * 128u * 4u, "pixel buffer size mismatch");

            // (4,4)는 clear color, (32,32)는 FillRect 색과 일치해야 함
            const std::size_t idx_bg = (4u * 128u + 4u) * 4u;
            require(std::abs(int(cap.rgba8_pixels[idx_bg + 0]) - 16) <= 1 &&
                    std::abs(int(cap.rgba8_pixels[idx_bg + 1]) - 24) <= 1 &&
                    std::abs(int(cap.rgba8_pixels[idx_bg + 2]) - 32) <= 1,
                    "Offscreen clear pixel mismatch");

            const std::size_t idx_fg = (32u * 128u + 32u) * 4u;
            require(std::abs(int(cap.rgba8_pixels[idx_fg + 0]) - 240) <= 1 &&
                    std::abs(int(cap.rgba8_pixels[idx_fg + 1]) - 80) <= 1 &&
                    std::abs(int(cap.rgba8_pixels[idx_fg + 2]) - 40) <= 1,
                    "Offscreen FillRect pixel mismatch");

            // 2. External Borrowed MTLDevice + MTLTexture 제로카피 합성 검증
            id<MTLDevice> host_dev = MTLCreateSystemDefaultDevice();
            require(host_dev != nil, "host MTLDevice creation failed");
            id<MTLCommandQueue> host_q = [host_dev newCommandQueue];
            sdk::MetalRendererOptions ext_opts{};
            ext_opts.borrowed_mtl_device = (__bridge void*)host_dev;
            ext_opts.borrowed_mtl_command_queue = (__bridge void*)host_q;
            auto ext_r_res = sdk::MetalRenderer::create(ext_opts);
            require(ext_r_res.has_value() && ext_r_res.value()->diagnostics().using_borrowed_device,
                    "External borrowed MetalRenderer::create failed");

            MTLTextureDescriptor* tdesc = [MTLTextureDescriptor
                texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm
                                             width:64
                                            height:64
                                         mipmapped:NO];
            tdesc.usage = MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead;
            tdesc.storageMode = MTLStorageModeShared;
            id<MTLTexture> ext_tex = [host_dev newTextureWithDescriptor:tdesc];
            auto fence_res = ext_r_res.value()->renderToExternalTexture(
                (__bridge void*)ext_tex, dl, clear_col);
            require(fence_res.has_value() && *fence_res == 1, "renderToExternalTexture failed");

            // 3. 숨김 NSWindow + CAMetalLayer Native Surface Attach/Resize/Present/Detach 검증
            [NSApplication sharedApplication];
            NSWindow* win = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 320, 240)
                                                        styleMask:NSWindowStyleMaskTitled
                                                          backing:NSBackingStoreBuffered
                                                            defer:YES];
            win.contentView.wantsLayer = YES;
            CAMetalLayer* layer = [CAMetalLayer layer];
            win.contentView.layer = layer;

            auto surf_res = renderer.attachMetalLayerSurface((__bridge void*)layer, 320, 240, 2.0);
            require(surf_res.has_value(), "attachMetalLayerSurface failed");
            require(renderer.resizeMetalLayerSurface(*surf_res, 400, 300, 2.0).has_value(),
                    "resizeMetalLayerSurface failed");
            auto pres_res = renderer.presentMetalLayerSurface(*surf_res, dl, clear_col);
            require(pres_res.has_value(), "presentMetalLayerSurface failed");
            require(renderer.detachMetalLayerSurface(*surf_res).has_value(),
                    "detachMetalLayerSurface failed");
            require(renderer.diagnostics().live_surfaces == 0, "leaked Metal surfaces");
            [win close];

            const auto diag = renderer.diagnostics();
            std::cout << "sdk_macos_metal_renderer_tests PASS"
                      << " (device=" << diag.device_name
                      << ", frames=" << diag.total_frames_submitted
                      << ", gpu_ms=" << cap.gpu_time_ms
                      << ", live_surfaces=" << diag.live_surfaces << ")\n";
            return 0;
        } catch (const std::exception& ex) {
            std::cerr << "sdk_macos_metal_renderer_tests FAIL: " << ex.what() << "\n";
            return 1;
        }
    }
}

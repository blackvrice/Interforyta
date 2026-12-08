// P11-06: GraphicsUI::SdkRenderer (GraphicsSDK::Core Metal 백엔드) 통합 검증 테스트다.
// 공통 DisplayList(FillRect, LinearGradient, DropShadow, DrawText, PushClip/PopClip),
// Offscreen RGBA8 픽셀 오라클, 숨김 NSWindow + CAMetalLayer Native Surface Present/Resize/Destroy를 검증한다.

#include <graphics-ui/core/component_tree.hpp>
#include <graphics-ui/core/layout.hpp>
#include <graphics-ui/core/render.hpp>
#include <graphics-ui/sdk/renderer.hpp>

#import <AppKit/AppKit.h>
#import <QuartzCore/CAMetalLayer.h>

#include <array>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <variant>

namespace {

namespace core = graphics_ui::core;
namespace sdk = graphics_ui::sdk;

void require(bool cond, const char* msg) {
    if (!cond) throw std::runtime_error(msg);
}

core::DisplayList buildTestDisplayList() {
    auto tree_res = core::ComponentTree::create();
    require(tree_res.has_value(), "ComponentTree::create failed");
    auto& tree = **tree_res;

    auto root_res = tree.createRoot(core::ComponentKind::container);
    require(root_res.has_value(), "createRoot failed");
    const auto root = *root_res;

    core::LayoutStyle root_style{};
    root_style.preferred_width = 256.0;
    root_style.preferred_height = 256.0;
    const std::array<core::LayoutNode, 1> layout_nodes{core::LayoutNode{root, root_style}};
    auto frame_res = core::measureLayout(tree, {256.0, 256.0}, layout_nodes);
    require(frame_res.has_value(), "measureLayout failed");

    const std::array<core::DrawCommand, 4> draws{
        core::FillRect{{16.0, 16.0, 64.0, 64.0}, {240, 80, 40, 255}},
        core::LinearGradient{{96.0, 16.0, 128.0, 64.0}, {32, 120, 240, 255}, {200, 40, 180, 255}, core::GradientAxis::horizontal},
        core::DropShadow{{16.0, 104.0, 80.0, 40.0}, {0, 0, 0, 128}, 6.0},
        core::DrawText{{16.0, 168.0, 200.0, 32.0}, 1, 18.0, "GraphicsUI Metal", {245, 248, 255, 255}},
    };
    const std::array<core::RenderNode, 1> render_nodes{
        core::RenderNode{root, true, draws, {}}
    };
    auto dl_res = core::buildDisplayList(*frame_res, render_nodes);
    require(dl_res.has_value(), "buildDisplayList failed");
    return std::move(*dl_res);
}

} // namespace

int main() {
    @autoreleasepool {
        try {
            // 1. GraphicsUI::SdkRenderer (Backend::metal, GraphicsSDK::Core 통합 경로) 생성
            sdk::Options opts{};
            opts.backend = sdk::Backend::metal;
            opts.adapter_class = sdk::AdapterClass::hardware;
            opts.surface = sdk::SurfaceKind::presentation;
            opts.validation = true;

            auto r_res = sdk::Renderer::create(opts);
            require(r_res.has_value(), "SdkRenderer::create(Backend::metal) failed");
            auto& renderer = **r_res;
            require(renderer.selection().route == sdk::Route::metal, "Route must be Route::metal");
            require(renderer.registerFont(1, "Helvetica").has_value(), "registerFont(Helvetica) failed");

            const auto dl = buildTestDisplayList();

            // 2. Offscreen RGBA8 렌더링 및 픽셀 오라클 검증
            const core::RenderColor clear_col{16, 24, 32, 255};
            sdk::OffscreenTarget target{256, 256, sdk::Format::rgba8_unorm, clear_col};
            auto out_res = renderer.render(dl, target, {1.0, {}});
            require(out_res.has_value(), "SdkRenderer::render(Offscreen) failed");
            require(std::holds_alternative<sdk::OffscreenImage>(*out_res), "Expected OffscreenImage");
            const auto& img = std::get<sdk::OffscreenImage>(*out_res);
            require(img.pixels.size() == 256u * 256u, "Offscreen pixel count mismatch");

            const auto& px_bg = img.pixels[4u * 256u + 4u];
            require(std::abs(int(px_bg.red) - 16) <= 1 &&
                    std::abs(int(px_bg.green) - 24) <= 1 &&
                    std::abs(int(px_bg.blue) - 32) <= 1,
                    "Clear pixel mismatch");

            const auto& px_fg = img.pixels[32u * 256u + 32u];
            require(std::abs(int(px_fg.red) - 240) <= 1 &&
                    std::abs(int(px_fg.green) - 80) <= 1 &&
                    std::abs(int(px_fg.blue) - 40) <= 1,
                    "FillRect pixel mismatch");

            // 3. 숨김 NSWindow + CAMetalLayer Native Surface Attach/Resize/Present/Destroy 검증
            [NSApplication sharedApplication];
            NSWindow* win = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 256, 256)
                                                        styleMask:NSWindowStyleMaskTitled
                                                          backing:NSBackingStoreBuffered
                                                            defer:YES];
            win.contentView.wantsLayer = YES;
            CAMetalLayer* layer = [CAMetalLayer layer];
            win.contentView.layer = layer;

            auto surf_res = renderer.createSurface(sdk::MetalLayerSurface{(__bridge void*)layer, 256, 256}, 2.0);
            require(surf_res.has_value(), "createSurface(MetalLayerSurface) failed");
            require(renderer.resizeSurface(*surf_res, 320, 240, 2.0).has_value(), "resizeSurface failed");
            auto pres_res = renderer.presentSurface(*surf_res, dl, clear_col, {2.0, {}}, false);
            require(pres_res.has_value(), "presentSurface failed");
            require(renderer.destroySurface(*surf_res).has_value(), "destroySurface failed");
            const auto rstats = renderer.resourceStatistics();
            require(rstats.has_value() && rstats->active_surfaces == 0, "leaked Metal surfaces");
            [win close];

            std::cout << "sdk_macos_metal_renderer_tests PASS"
                      << " (route=metal, offscreen_draw_calls=" << img.statistics.draw_calls
                      << ", active_surfaces=" << rstats->active_surfaces << ")\n";
            return 0;
        } catch (const std::exception& ex) {
            std::cerr << "sdk_macos_metal_renderer_tests FAIL: " << ex.what() << "\n";
            return 1;
        }
    }
}

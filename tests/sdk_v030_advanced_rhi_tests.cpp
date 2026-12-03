// v0.3.0 (P11-24): GraphicsSDK 0.2.0 Stencil 비사각 클리핑 + StoreOp::DontCare &
// GraphicsSDK 0.4.0 allowConcurrentResourceCreation 백그라운드 동시 텍스처 생성 검증 테스트.

#include <graphics-ui/sdk/renderer.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <span>
#include <string>
#include <vector>

using namespace graphics_ui;
using namespace graphics_ui::sdk;

namespace {

int maxChannelDelta(core::RenderColor a, core::RenderColor b) noexcept {
    return std::max({
        std::abs(int(a.red) - int(b.red)),
        std::abs(int(a.green) - int(b.green)),
        std::abs(int(a.blue) - int(b.blue)),
        std::abs(int(a.alpha) - int(b.alpha)),
    });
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

    // 1. opt-in 미활성화 시 concurrent upload 명시 거부 검증
    {
        Options default_opts;
        default_opts.backend = Backend::d3d12;
        default_opts.adapter_class = use_warp ? AdapterClass::software : AdapterClass::hardware;
        default_opts.validation = use_validation;
        auto r0 = Renderer::create(default_opts);
        if (!r0) return 1;
        if ((*r0)->selection().capabilities.concurrent_resource_creation) return 1;
        const std::array<core::RenderColor, 4> px{core::RenderColor{255, 0, 0, 255}, core::RenderColor{255, 0, 0, 255},
                                                  core::RenderColor{255, 0, 0, 255}, core::RenderColor{255, 0, 0, 255}};
        const std::array<TextureView, 1> tv{{{2, 2, Format::rgba8_unorm, 8, std::as_bytes(std::span{px})}}};
        const auto rej = (*r0)->uploadViewportBatchConcurrent(tv);
        if (rej.has_value() || rej.error().code != ErrorCode::unsupported_capability) {
            std::cerr << "FAIL: concurrent upload should be rejected when opt-in is false\n";
            return 1;
        }
    }

    // 2. allow_concurrent_resource_creation=true 렌더러 생성
    Options opts;
    opts.backend = Backend::d3d12;
    opts.adapter_class = use_warp ? AdapterClass::software : AdapterClass::hardware;
    opts.validation = use_validation;
    opts.reuse_upload_buffers = true;
    opts.reuse_command_lists = true;
    opts.allow_concurrent_resource_creation = true;

    auto renderer_res = Renderer::create(opts);
    if (!renderer_res) {
        std::cerr << "FAIL: Renderer::create failed: " << renderer_res.error().message << "\n";
        return 2;
    }
    auto& renderer = **renderer_res;
    const auto& sel = renderer.selection();
    if (!sel.capabilities.stencil_clipping || !sel.capabilities.concurrent_resource_creation) {
        std::cerr << "FAIL: v0.3.0 capabilities missing\n";
        return 2;
    }

    // 3. D24S8 Stencil 비사각(다이아몬드) 클리핑 검증
    const OffscreenTarget target{160, 160, Format::rgba8_unorm, core::RenderColor{12, 16, 24, 255}};
    const core::RenderColor fill_color{220, 90, 45, 255};
    // 다이아몬드 중심 (80, 80), 반지름 60: |x-80| + |y-80| <= 60
    const std::array<GeometryVertex, 4> diamond_verts{{
        {80.0f, 20.0f, 0.0f, 0.0f, {255, 255, 255, 255}},
        {140.0f, 80.0f, 0.0f, 0.0f, {255, 255, 255, 255}},
        {80.0f, 140.0f, 0.0f, 0.0f, {255, 255, 255, 255}},
        {20.0f, 80.0f, 0.0f, 0.0f, {255, 255, 255, 255}},
    }};
    const std::array<std::uint32_t, 6> diamond_idx{0, 1, 2, 0, 2, 3};
    const GeometryView mask_view{diamond_verts, diamond_idx};
    const std::array<ModernRhiBatchItem, 1> full_rect{{{core::LayoutRect{0, 0, 160, 160}, fill_color}}};

    const auto clipped = renderer.renderStencilClippedBatches(mask_view, full_rect, target);
    if (!clipped || clipped->pixels.size() != 160u * 160u) {
        std::cerr << "FAIL: renderStencilClippedBatches failed\n";
        return 3;
    }
    if (use_validation && clipped->validation_errors.value_or(1) != 0) {
        std::cerr << "FAIL: validation errors during stencil clipped render\n";
        return 3;
    }

    std::size_t inside_filled = 0;
    std::size_t outside_clear = 0;
    for (int y = 0; y < 160; ++y) {
        for (int x = 0; x < 160; ++x) {
            const auto px = clipped->pixels[std::size_t(y) * 160u + std::size_t(x)];
            const int manhattan = std::abs(x - 80) + std::abs(y - 80);
            if (manhattan <= 56) {
                if (maxChannelDelta(px, fill_color) != 0) {
                    std::cerr << "FAIL: interior pixel not filled at (" << x << "," << y << ")\n";
                    return 4;
                }
                ++inside_filled;
            } else if (manhattan >= 64) {
                if (maxChannelDelta(px, target.clear) != 0) {
                    std::cerr << "FAIL: exterior pixel leaked outside stencil at (" << x << "," << y << ")\n";
                    return 4;
                }
                ++outside_clear;
            }
        }
    }
    if (inside_filled < 6000 || outside_clear < 17000) {
        std::cerr << "FAIL: unexpected stencil fill coverage\n";
        return 4;
    }

    // 빈 마스크 부정 입력 거부
    const auto bad_mask = renderer.renderStencilClippedBatches(GeometryView{}, full_rect, target);
    if (bad_mask.has_value() || bad_mask.error().code != ErrorCode::invalid_argument) return 4;

    // 4. 4 워커 스레드 동시 텍스처 16개 생성 및 GPU 업로드 정확성 검증
    constexpr std::size_t batch_count = 16;
    constexpr std::uint32_t tex_w = 32, tex_h = 32;
    std::vector<std::vector<core::RenderColor>> buffers(batch_count, std::vector<core::RenderColor>(tex_w * tex_h));
    std::vector<TextureView> views;
    views.reserve(batch_count);
    for (std::size_t i = 0; i < batch_count; ++i) {
        const core::RenderColor c{
            static_cast<std::uint8_t>(20 + i * 14),
            static_cast<std::uint8_t>(240 - i * 11),
            static_cast<std::uint8_t>(60 + (i * 19) % 180),
            255,
        };
        std::fill(buffers[i].begin(), buffers[i].end(), c);
        views.push_back({tex_w, tex_h, Format::rgba8_unorm, tex_w * sizeof(core::RenderColor), std::as_bytes(std::span{buffers[i]})});
    }

    auto uploaded = renderer.uploadViewportBatchConcurrent(views);
    if (!uploaded || uploaded->size() != batch_count) {
        std::cerr << "FAIL: uploadViewportBatchConcurrent failed\n";
        return 5;
    }

    const OffscreenTarget verify_target{tex_w, tex_h, Format::rgba8_unorm, core::RenderColor{0, 0, 0, 255}};
    const TextureRegionCopy full_copy{0, 0, 0, 0, tex_w, tex_h};
    for (std::size_t i = 0; i < batch_count; ++i) {
        const auto copy = renderer.copyTextureRegionGpu((*uploaded)[i], verify_target, full_copy);
        if (!copy || copy->pixels.size() != tex_w * tex_h) return 6;
        if (use_validation && copy->validation_errors.value_or(1) != 0) return 6;
        const auto expected = buffers[i][0];
        if (maxChannelDelta(copy->pixels[0], expected) != 0 || maxChannelDelta(copy->pixels.back(), expected) != 0) {
            std::cerr << "FAIL: concurrent uploaded texture " << i << " pixel mismatch\n";
            return 6;
        }
    }

    uploaded->clear();
    const auto stats = renderer.resourceStatistics();
    if (!stats || stats->pending_frames != 0) return 7;

    std::cout << "sdk_v030_advanced_rhi_tests PASS adapter=\"" << (sel.adapter ? sel.adapter->name : "unknown")
              << "\" validation=" << (use_validation ? "true" : "false")
              << " stencil_interior=" << inside_filled << " stencil_exterior=" << outside_clear
              << " concurrent_textures=" << batch_count << "/16\n";
    return 0;
}

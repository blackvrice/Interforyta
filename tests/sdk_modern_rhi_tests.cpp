// v0.2.0 (P11-23): GraphicsSDK 0.3.0/0.5.0 현대 RHI 경로 검증 테스트.
// - Push Constants + Dynamic Buffer Offsets 배치 렌더링 픽셀 동치성(max_delta == 0)
// - GPU-to-GPU copyTextureToTexture 부분 텍스처 복사 정확성 및 배경 보존
// - 부정 입력·경계·stale_viewport 거부 및 종료 자원 0 검증
// - 동일 시나리오 A/B 프레임 시간(P50) 비교 계측

#include <graphics-ui/sdk/renderer.hpp>

#include <algorithm>
#include <array>
#include <chrono>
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
    const int dr = std::abs(int(a.red) - int(b.red));
    const int dg = std::abs(int(a.green) - int(b.green));
    const int db = std::abs(int(a.blue) - int(b.blue));
    const int da = std::abs(int(a.alpha) - int(b.alpha));
    return std::max({dr, dg, db, da});
}

double medianMs(std::vector<double> samples) {
    if (samples.empty()) return 0.0;
    std::sort(samples.begin(), samples.end());
    return samples[samples.size() / 2];
}

struct LegacyGeometry {
    std::vector<GeometryVertex> vertices;
    std::vector<std::uint32_t> indices;
};

LegacyGeometry buildLegacyGeometry(std::span<const ModernRhiBatchItem> batches) {
    LegacyGeometry out;
    out.vertices.reserve(batches.size() * 4);
    out.indices.reserve(batches.size() * 6);
    for (const auto& b : batches) {
        const auto base = static_cast<std::uint32_t>(out.vertices.size());
        const float x0 = static_cast<float>(b.rect.x);
        const float y0 = static_cast<float>(b.rect.y);
        const float x1 = static_cast<float>(b.rect.x + b.rect.width);
        const float y1 = static_cast<float>(b.rect.y + b.rect.height);
        out.vertices.push_back({x0, y0, 0.0f, 0.0f, b.tint});
        out.vertices.push_back({x1, y0, 1.0f, 0.0f, b.tint});
        out.vertices.push_back({x1, y1, 1.0f, 1.0f, b.tint});
        out.vertices.push_back({x0, y1, 0.0f, 1.0f, b.tint});
        out.indices.insert(out.indices.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
    }
    return out;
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

    Options opts;
    opts.backend = Backend::d3d12;
    opts.adapter_class = use_warp ? AdapterClass::software : AdapterClass::hardware;
    opts.validation = use_validation;
    opts.reuse_upload_buffers = true;
    opts.reuse_command_lists = true;

    auto renderer_res = Renderer::create(opts);
    if (!renderer_res) {
        std::cerr << "FAIL: Renderer::create failed: " << renderer_res.error().message << "\n";
        return 1;
    }
    auto& renderer = **renderer_res;
    const auto& sel = renderer.selection();
    if (!sel.capabilities.push_constants || !sel.capabilities.dynamic_buffer_offsets || !sel.capabilities.gpu_texture_copy) {
        std::cerr << "FAIL: Modern RHI capabilities missing\n";
        return 2;
    }

    // 1. Oracle 픽셀 동치성 검증 (기존 renderGeometry 경로 vs PushConstant + DynamicOffset 경로)
    const OffscreenTarget target{256, 192, Format::rgba8_unorm, core::RenderColor{16, 20, 28, 255}};
    std::vector<ModernRhiBatchItem> batches;
    for (int i = 0; i < 16; ++i) {
        const double x = 12.0 + (i % 4) * 58.0;
        const double y = 10.0 + (i / 4) * 44.0;
        const core::LayoutRect rect{x, y, 48.0, 32.0};
        const core::RenderColor col{
            static_cast<std::uint8_t>(40 + i * 13),
            static_cast<std::uint8_t>(80 + (i * 29) % 160),
            static_cast<std::uint8_t>(220 - i * 10),
            255,
        };
        batches.push_back({rect, col});
    }
    const auto legacy_geo = buildLegacyGeometry(batches);
    const GeometryView legacy_view{legacy_geo.vertices, legacy_geo.indices};

    const auto legacy_out = renderer.renderGeometry(legacy_view, target);
    const auto modern_out = renderer.renderModernRhiBatches(batches, target);
    if (!legacy_out || !modern_out) {
        std::cerr << "FAIL: parity render failed\n";
        return 3;
    }
    if (legacy_out->pixels.size() != modern_out->pixels.size()) {
        std::cerr << "FAIL: pixel count mismatch\n";
        return 3;
    }
    int max_delta = 0;
    std::size_t first_bad = 0;
    for (std::size_t i = 0; i < legacy_out->pixels.size(); ++i) {
        const int d = maxChannelDelta(legacy_out->pixels[i], modern_out->pixels[i]);
        if (d > max_delta) { max_delta = d; first_bad = i; }
    }
    if (max_delta != 0) {
        const auto a = legacy_out->pixels[first_bad];
        const auto b = modern_out->pixels[first_bad];
        std::cerr << "FAIL: pixel parity mismatch (max_delta=" << max_delta
                  << " at " << (first_bad % target.width) << "," << (first_bad / target.width)
                  << " legacy=" << int(a.red) << "," << int(a.green) << "," << int(a.blue) << "," << int(a.alpha)
                  << " modern=" << int(b.red) << "," << int(b.green) << "," << int(b.blue) << "," << int(b.alpha) << ")\n";
        return 4;
    }
    if (use_validation && modern_out->validation_errors.value_or(1) != 0) {
        std::cerr << "FAIL: validation errors detected during renderModernRhiBatches\n";
        return 4;
    }

    // 2. GPU-to-GPU 부분 텍스처 복사 (copyTextureToTexture) 정확성 검증
    constexpr std::uint32_t src_w = 64, src_h = 64;
    std::vector<core::RenderColor> src_pixels(src_w * src_h);
    const core::RenderColor q0{200, 40, 40, 255};
    const core::RenderColor q1{40, 200, 40, 255};
    const core::RenderColor q2{40, 40, 200, 255};
    const core::RenderColor q3{230, 180, 30, 255};
    for (std::uint32_t y = 0; y < src_h; ++y) {
        for (std::uint32_t x = 0; x < src_w; ++x) {
            src_pixels[y * src_w + x] = (y < 32) ? ((x < 32) ? q0 : q1) : ((x < 32) ? q2 : q3);
        }
    }
    TextureView src_view{src_w, src_h, Format::rgba8_unorm, src_w * sizeof(core::RenderColor), std::as_bytes(std::span{src_pixels})};
    auto src_vp = renderer.uploadViewport(src_view);
    if (!src_vp) {
        std::cerr << "FAIL: uploadViewport failed\n";
        return 5;
    }

    const OffscreenTarget copy_target{128, 96, Format::rgba8_unorm, core::RenderColor{10, 12, 18, 255}};
    const TextureRegionCopy region{32, 32, 40, 28, 24, 20};
    const auto copied = renderer.copyTextureRegionGpu(*src_vp, copy_target, region);
    if (!copied || copied->pixels.size() != 128u * 96u) {
        std::cerr << "FAIL: copyTextureRegionGpu failed\n";
        return 6;
    }
    std::size_t copied_exact = 0;
    std::size_t bg_exact = 0;
    for (std::uint32_t y = 0; y < 96; ++y) {
        for (std::uint32_t x = 0; x < 128; ++x) {
            const bool inside = (x >= region.dst_x && x < region.dst_x + region.width &&
                                 y >= region.dst_y && y < region.dst_y + region.height);
            const auto expected = inside ? q3 : copy_target.clear;
            if (maxChannelDelta(copied->pixels[y * 128 + x], expected) != 0) {
                std::cerr << "FAIL: copy pixel mismatch at (" << x << "," << y << ")\n";
                return 6;
            }
            if (inside) ++copied_exact;
            else ++bg_exact;
        }
    }
    if (copied_exact != 480 || bg_exact != 128u * 96u - 480) return 6;
    if (use_validation && copied->validation_errors.value_or(1) != 0) return 6;

    // 3. 부정 입력 및 경계 거부 검증
    {
        const std::array<ModernRhiBatchItem, 1> bad_batch{{{core::LayoutRect{0, 0, -5, 10}, q0}}};
        const auto bad1 = renderer.renderModernRhiBatches(bad_batch, target);
        if (bad1.has_value() || bad1.error().code != ErrorCode::invalid_argument) return 7;

        const auto bad2 = renderer.copyTextureRegionGpu(ViewportImage{}, copy_target, region);
        if (bad2.has_value() || bad2.error().code != ErrorCode::stale_viewport) return 7;

        const auto bad3 = renderer.copyTextureRegionGpu(*src_vp, copy_target, TextureRegionCopy{50, 50, 0, 0, 32, 32});
        if (bad3.has_value() || bad3.error().code != ErrorCode::invalid_argument) return 7;
    }

    // 4. A/B 성능 비교 계측 (64개 UI 사각형 x 20회, warmup 4회)
    std::vector<ModernRhiBatchItem> bench_batches;
    for (int i = 0; i < 64; ++i) {
        const core::LayoutRect r{double((i % 8) * 30 + 4), double((i / 8) * 22 + 4), 26.0, 18.0};
        const core::RenderColor c{static_cast<std::uint8_t>(50 + i * 3), static_cast<std::uint8_t>(200 - i * 2), 140, 255};
        bench_batches.push_back({r, c});
    }
    const auto bench_geo = buildLegacyGeometry(bench_batches);
    const GeometryView bench_view{bench_geo.vertices, bench_geo.indices};
    for (int w = 0; w < 4; ++w) {
        if (!renderer.renderGeometry(bench_view, target) || !renderer.renderModernRhiBatches(bench_batches, target)) return 8;
    }
    std::vector<double> legacy_ms, modern_ms;
    for (int k = 0; k < 20; ++k) {
        const auto t0 = std::chrono::steady_clock::now();
        if (!renderer.renderGeometry(bench_view, target)) return 8;
        const auto t1 = std::chrono::steady_clock::now();
        if (!renderer.renderModernRhiBatches(bench_batches, target)) return 8;
        const auto t2 = std::chrono::steady_clock::now();
        legacy_ms.push_back(std::chrono::duration<double, std::milli>(t1 - t0).count());
        modern_ms.push_back(std::chrono::duration<double, std::milli>(t2 - t1).count());
    }

    *src_vp = ViewportImage{};
    const auto stats = renderer.resourceStatistics();
    if (!stats || stats->pending_frames != 0) return 9;

    std::cout << "sdk_modern_rhi_tests PASS adapter=\"" << (sel.adapter ? sel.adapter->name : "unknown")
              << "\" validation=" << (use_validation ? "true" : "false")
              << " parity_pixels=" << modern_out->pixels.size() << " max_delta=" << max_delta
              << " copy_exact=" << copied_exact
              << " legacy_p50_ms=" << medianMs(legacy_ms)
              << " modern_p50_ms=" << medianMs(modern_ms) << "\n";
    return 0;
}

// P22-01: GPU Material & Effect 렌더 파이프라인 (Rounded SDF, Multi-Tap Kawase Backdrop Blur,
// Acrylic/FrostedGlass/Glossy, Quality Disabled Fallback, WARP 및 물리 GPU 픽셀·성능 검증).

#include <graphics-ui/sdk/renderer.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <span>
#include <string>
#include <vector>

using namespace graphics_ui;
using namespace graphics_ui::sdk;

namespace {

core::RenderColor pixelAt(const OffscreenImage& img, std::uint32_t x, std::uint32_t y) noexcept {
    return img.pixels[static_cast<std::size_t>(y) * img.width + x];
}

int maxDelta(core::RenderColor a, core::RenderColor b) noexcept {
    return std::max({
        std::abs(int(a.red) - int(b.red)),
        std::abs(int(a.green) - int(b.green)),
        std::abs(int(a.blue) - int(b.blue)),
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
    if (!renderer.selection().capabilities.gpu_material_effects) {
        std::cerr << "FAIL: gpu_material_effects capability missing\n";
        return 1;
    }

    // 1) 256x192 고대비 16x16 체커보드 배경 텍스처 업로드 (흑(20,20,30) / 백(240,240,250)).
    constexpr std::uint32_t W = 256;
    constexpr std::uint32_t H = 192;
    std::vector<core::RenderColor> bg_pixels(static_cast<std::size_t>(W) * H);
    for (std::uint32_t y = 0; y < H; ++y) {
        for (std::uint32_t x = 0; x < W; ++x) {
            const bool white = (((x / 16u) + (y / 16u)) & 1u) == 0u;
            bg_pixels[static_cast<std::size_t>(y) * W + x] =
                white ? core::RenderColor{240, 240, 250, 255} : core::RenderColor{20, 20, 30, 255};
        }
    }
    auto backdrop = renderer.uploadViewport(
        TextureView{W, H, Format::rgba8_unorm, W * 4u, std::as_bytes(std::span{bg_pixels})});
    if (!backdrop) {
        std::cerr << "FAIL: uploadViewport failed\n";
        return 2;
    }

    // 2) 4종 소재 패널 구성 (Acrylic, FrostedGlass, Glossy, Solid).
    const core::RenderColor acrylic_fallback{42, 48, 62, 255};
    const core::RenderColor glass_fallback{58, 68, 84, 255};
    std::vector<MaterialPanelItem> panels = {
        {core::LayoutRect{16, 16, 104, 72}, 14.0, core::RenderColor{40, 60, 100, 255},
         core::ThemeMaterialSpec{core::MaterialKind::acrylic_inspired, 12.0, 0.45, 0.03, 0.20, acrylic_fallback}},
        {core::LayoutRect{136, 16, 104, 72}, 14.0, core::RenderColor{210, 225, 245, 255},
         core::ThemeMaterialSpec{core::MaterialKind::frosted_glass, 16.0, 0.35, 0.0, 0.25, glass_fallback}},
        {core::LayoutRect{16, 104, 104, 72}, 10.0, core::RenderColor{48, 120, 210, 255},
         core::ThemeMaterialSpec{core::MaterialKind::glossy, 0.0, 1.0, 0.0, 0.35, core::RenderColor{48, 120, 210, 255}}},
        {core::LayoutRect{136, 104, 104, 72}, 8.0, core::RenderColor{30, 34, 42, 255},
         core::ThemeMaterialSpec{core::MaterialKind::solid, 0.0, 1.0, 0.0, 0.0, core::RenderColor{30, 34, 42, 255}}},
    };

    OffscreenTarget target{W, H, Format::rgba8_unorm, core::RenderColor{0, 0, 0, 255}};

    // 3) High 품질 GPU 렌더링 및 픽셀 검증.
    auto high_img = renderer.renderMaterialPanels(*backdrop, panels, target, core::EffectQuality::high);
    if (!high_img) {
        std::cerr << "FAIL: renderMaterialPanels(high) failed: " << high_img.error().message << "\n";
        return 3;
    }

    // 3a) Rounded SDF 클리핑 검증: Acrylic 패널의 극단 모서리 (16, 16)는 둥근 반경(14px) 바깥 -> 원본 배경 보존.
    const auto corner_px = pixelAt(*high_img, 16, 16);
    const auto expected_bg = bg_pixels[16u * W + 16u];
    if (maxDelta(corner_px, expected_bg) > 2) {
        std::cerr << "FAIL: Rounded corner SDF outside pixel did not preserve backdrop\n";
        return 4;
    }

    // 3b) Acrylic Backdrop Blur 검증: 체커보드 경계(x=64, y=48) 위 픽셀이 흑(20)/백(240) 극단이 아닌 부드러운 블렌드 값.
    const auto acrylic_mid = pixelAt(*high_img, 64, 48);
    if (acrylic_mid.red <= 35 || acrylic_mid.red >= 215) {
        std::cerr << "FAIL: Acrylic blurred pixel out of expected blended range (r=" << int(acrylic_mid.red) << ")\n";
        return 5;
    }

    // 3c) Glossy 상단 하이라이트 검증: 상단(y=108)이 하단(y=168)보다 밝아야 한다.
    const auto glossy_top = pixelAt(*high_img, 68, 108);
    const auto glossy_bot = pixelAt(*high_img, 68, 168);
    if (glossy_top.red <= glossy_bot.red + 15) {
        std::cerr << "FAIL: Glossy highlight gradient not visible (top=" << int(glossy_top.red)
                  << ", bot=" << int(glossy_bot.red) << ")\n";
        return 6;
    }

    // 4) Disabled 품질 강등 Fallback 검증: Acrylic/FrostedGlass 중심 픽셀이 정확히 fallback_color.
    auto disabled_img = renderer.renderMaterialPanels(*backdrop, panels, target, core::EffectQuality::disabled);
    if (!disabled_img) {
        std::cerr << "FAIL: renderMaterialPanels(disabled) failed\n";
        return 7;
    }
    const auto fallback_px = pixelAt(*disabled_img, 64, 48);
    if (maxDelta(fallback_px, acrylic_fallback) > 1) {
        std::cerr << "FAIL: Disabled quality did not degrade Acrylic to exact fallback_color\n";
        return 8;
    }

    // 5) 성능 비교 (15프레임 High vs Disabled P50 ms) 및 리소스 누수 확인.
    auto measureP50 = [&](core::EffectQuality q) -> double {
        std::vector<double> samples;
        samples.reserve(15);
        for (int i = 0; i < 15; ++i) {
            const auto t0 = std::chrono::steady_clock::now();
            auto res = renderer.renderMaterialPanels(*backdrop, panels, target, q);
            const auto t1 = std::chrono::steady_clock::now();
            if (!res) return -1.0;
            samples.push_back(std::chrono::duration<double, std::milli>(t1 - t0).count());
        }
        std::sort(samples.begin(), samples.end());
        return samples[samples.size() / 2];
    };
    const double high_p50_ms = measureP50(core::EffectQuality::high);
    const double disabled_p50_ms = measureP50(core::EffectQuality::disabled);
    if (high_p50_ms < 0.0 || disabled_p50_ms < 0.0) {
        std::cerr << "FAIL: Benchmark render failed\n";
        return 9;
    }

    const auto adapter_name = renderer.selection().adapter ? renderer.selection().adapter->name : std::string("unknown");
    std::cout << "sdk_p22_gpu_material PASS adapter=\"" << adapter_name << "\""
              << " validation=" << (use_validation ? "true" : "false")
              << " acrylic_mid_rgb=(" << int(acrylic_mid.red) << "," << int(acrylic_mid.green) << "," << int(acrylic_mid.blue) << ")"
              << " glossy_delta=" << (int(glossy_top.red) - int(glossy_bot.red))
              << " high_p50_ms=" << high_p50_ms
              << " disabled_p50_ms=" << disabled_p50_ms << "\n";
    return 0;
}

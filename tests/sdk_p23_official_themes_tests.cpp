// P23-01: 2단계 핵심 디자인 시스템 테마 10종 + Material 3 Dynamic Color WCAG 대비 감사,
// SystemAdaptiveTheme 4-OS 매핑, OS 무관 런타임 전환 및 WARP/물리 GPU 픽셀 지문 회귀 검증.

#include <graphics-ui/core/control_templates.hpp>
#include <graphics-ui/core/official_themes.hpp>
#include <graphics-ui/sdk/renderer.hpp>

#include <cstdint>
#include <iostream>
#include <span>
#include <string>
#include <unordered_set>
#include <vector>

using namespace graphics_ui;
using namespace graphics_ui::core;
using namespace graphics_ui::sdk;

namespace {

std::uint64_t hashImage(const OffscreenImage& img) noexcept {
    std::uint64_t h = 14695981039346656037ull;
    for (const auto& px : img.pixels) {
        h ^= px.red;   h *= 1099511628211ull;
        h ^= px.green; h *= 1099511628211ull;
        h ^= px.blue;  h *= 1099511628211ull;
        h ^= px.alpha; h *= 1099511628211ull;
    }
    return h;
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

    // 1) ThemeManager에 2~4단계 공식 테마 전체(1단계 6 + 2단계 10 + 3단계 10 + 4단계 24 = 50종) 등록 및 WCAG AA 대비 감사.
    auto mgr_res = ThemeManager::create();
    if (!mgr_res) return 1;
    auto& mgr = **mgr_res;
    if (!registerAllOfficialThemes(mgr)) {
        std::cerr << "FAIL: registerAllOfficialThemes failed\n";
        return 1;
    }

    const auto all_ids = mgr.registeredThemeIds();
    if (all_ids.size() != 50) {
        std::cerr << "FAIL: Expected 50 registered official themes, got " << all_ids.size() << "\n";
        return 1;
    }
    for (const auto& id : all_ids) {
        auto prof = mgr.getTheme(id);
        if (!prof) return 2;
        const auto audit = auditThemeComposition(prof.value());
        if (!audit.meets_wcag_aa || !audit.compatible) {
            std::cerr << "FAIL: Theme " << id << " failed WCAG AA contrast audit\n";
            return 2;
        }
    }

    // 2) Material 3 Dynamic Color (2종 seed x Light/Dark = 4종) WCAG AA 검증.
    const RenderColor seeds[] = {{0, 145, 110, 255}, {210, 80, 45, 255}};
    for (const auto& seed : seeds) {
        for (bool dark : {false, true}) {
            const auto dyn = makeMaterial3DynamicTheme(seed, dark);
            const auto audit = auditThemeComposition(dyn);
            if (!audit.meets_wcag_aa) {
                std::cerr << "FAIL: Dynamic Material 3 theme failed WCAG AA contrast\n";
                return 3;
            }
        }
    }

    // 3) SystemAdaptiveTheme 4-OS 자동 매핑 검증 (Windows/macOS/Linux GNOME/Linux KDE).
    auto checkAdaptive = [&](HostOsKind os, bool dark, const char* expected_id) -> bool {
        auto m = ThemeManager::create();
        if (!m || !registerStage2OfficialThemes(**m)) return false;
        SystemThemeSnapshot snap{os, dark, false, false, 1.0, std::nullopt};
        auto picked = (*m)->applySystemAdaptiveTheme(snap, true);
        return picked && picked.value() == expected_id;
    };
    if (!checkAdaptive(HostOsKind::windows, true, "fluent2.dark") ||
        !checkAdaptive(HostOsKind::macos, false, "macos.modern.light") ||
        !checkAdaptive(HostOsKind::linux_gnome, true, "adwaita.dark") ||
        !checkAdaptive(HostOsKind::linux_kde, false, "breeze.light")) {
        std::cerr << "FAIL: SystemAdaptiveTheme OS mapping mismatch\n";
        return 4;
    }

    // 4) 실제 GPU 렌더링 (WARP validation-on 또는 물리 GPU): 5대 디자인 시스템 고유 픽셀 지문 검증.
    Options opts;
    opts.backend = Backend::d3d12;
    opts.adapter_class = use_warp ? AdapterClass::software : AdapterClass::hardware;
    opts.validation = use_validation;
    opts.reuse_upload_buffers = true;
    opts.reuse_command_lists = true;

    auto renderer_res = Renderer::create(opts);
    if (!renderer_res) {
        std::cerr << "FAIL: Renderer::create failed\n";
        return 5;
    }
    auto& renderer = **renderer_res;

    constexpr std::uint32_t W = 192;
    constexpr std::uint32_t H = 128;
    std::vector<RenderColor> bg(static_cast<std::size_t>(W) * H);
    for (std::uint32_t y = 0; y < H; ++y) {
        for (std::uint32_t x = 0; x < W; ++x) {
            bg[static_cast<std::size_t>(y) * W + x] =
                RenderColor{static_cast<std::uint8_t>((x * 255u) / W),
                            static_cast<std::uint8_t>((y * 255u) / H), 160u, 255u};
        }
    }
    auto backdrop = renderer.uploadViewport(
        TextureView{W, H, Format::rgba8_unorm, W * 4u, std::as_bytes(std::span{bg})});
    if (!backdrop) return 6;

    const char* showcase_ids[] = {
        "material3.dark",
        "fluent2.dark",
        "macos.modern.light",
        "adwaita.dark",
        "breeze.light",
        "aero.glass",
        "aqua.classic",
        "macos.glass.dark",
        "nord.dark",
        "game_editor.dark",
        "industrial.control",
    };
    std::unordered_set<std::uint64_t> unique_hashes;
    OffscreenTarget target{W, H, Format::rgba8_unorm, RenderColor{0, 0, 0, 255}};

    for (const char* id : showcase_ids) {
        if (!mgr.setTheme(id)) return 7;
        const auto active = mgr.activeTheme();
        MaterialPanelItem panel{
            LayoutRect{24, 20, 144, 88},
            active.shape.radius_medium,
            active.colors.surface,
            active.surface_material,
        };
        auto img = renderer.renderMaterialPanels(*backdrop, std::span<const MaterialPanelItem>(&panel, 1), target, EffectQuality::high);
        if (!img) {
            std::cerr << "FAIL: GPU render failed for theme " << id << "\n";
            return 8;
        }
        unique_hashes.insert(hashImage(*img));
    }

    if (unique_hashes.size() != 11) {
        std::cerr << "FAIL: Expected 11 distinct GPU visual fingerprints across 11 design systems, got "
                  << unique_hashes.size() << "\n";
        return 9;
    }

    const auto adapter_name = renderer.selection().adapter ? renderer.selection().adapter->name : std::string("unknown");
    std::cout << "sdk_p23_official_themes PASS adapter=\"" << adapter_name << "\""
              << " validation=" << (use_validation ? "true" : "false")
              << " themes_audited=54 adaptive_os=4/4 distinct_gpu_fingerprints=" << unique_hashes.size() << "/11\n";
    return 0;
}

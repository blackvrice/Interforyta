#include <graphics-ui/core/control_templates.hpp>
#include <graphics-ui/core/theme_package.hpp>

#include <chrono>
#include <iostream>
#include <string>

namespace {

int g_failures = 0;

void expect(bool cond, const char* msg) {
    if (!cond) {
        std::cerr << "[FAIL] " << msg << "\n";
        ++g_failures;
    }
}

} // namespace

int main() {
    using namespace graphics_ui::core;

    auto mgr_res = ThemeManager::create();
    expect(static_cast<bool>(mgr_res), "ThemeManager::create succeeds");
    if (!mgr_res) return 1;
    auto& mgr = **mgr_res;

    // 1) 정상 외부 테마 패키지(manifest + tokens.gcss + LICENSE) 로드 및 상속 검증.
    ThemePackageBundle bundle{};
    bundle.manifest = ThemePackageManifest{
        "community.ocean.dark",
        "1.0.0",
        "1.0.0",
        "MIT",
        "graphics.modern.dark",
        {"tokens.gcss", "colors/dark.gcss", "LICENSE"},
        2048,
        false,
    };
    bundle.display_name = "Community Ocean Dark";
    bundle.design_language = "OceanGlass";
    bundle.variant = ThemeVariant::dark;
    bundle.license_text = "MIT License - Community Ocean Theme";
    bundle.tokens_gcss = R"(
:root {
    --color-background: #0F172A;
    --color-surface: #1E293B;
    --color-primary: #38BDF8;
    --color-on-primary: #0F172A;
    --color-accent: #38BDF8;
    --color-text-primary: #F8FAFC;
    --color-border: #334155;
    --radius-medium: 10px;
    --font-body-size: 15pt;
    --material-kind: acrylic;
    --material-blur: 14;
    --material-tint-opacity: 0.72;
    --shape-style: translucent;
}
)";

    auto loaded_res = loadThemeFromPackageBundle(bundle, mgr);
    expect(static_cast<bool>(loaded_res), "External theme package loads cleanly");
    if (!loaded_res) return 1;
    const auto& runtime_theme = loaded_res.value();

    expect(runtime_theme.id == "community.ocean.dark", "Theme ID matches manifest");
    expect(runtime_theme.colors.background == RenderColor{15, 23, 42, 255}, "Background color parsed from tokens.gcss");
    expect(runtime_theme.surface_material.kind == MaterialKind::acrylic_inspired, "Material kind parsed");
    expect(runtime_theme.shape.control_style == ControlShapeStyle::translucent, "Shape style parsed");
    expect(auditThemeComposition(runtime_theme).meets_wcag_aa, "External theme passes WCAG AA audit");

    // ThemeManager 등록 -> 활성화 -> 다른 테마로 전환 후 언로드.
    expect(static_cast<bool>(mgr.registerTheme(runtime_theme)), "External theme registered");
    expect(static_cast<bool>(mgr.setTheme("community.ocean.dark")), "External theme activated at runtime");
    expect(static_cast<bool>(mgr.setTheme("graphics.modern.dark")), "Switched back to built-in theme");
    expect(static_cast<bool>(mgr.unregisterTheme("community.ocean.dark")), "External theme cleanly unloaded");

    // 2) 보안 부정 테스트: 경로 탈출, 커스텀 셰이더 요청, 누락된 라이선스, 잘못된 GCSS 색상.
    ThemePackageBundle bad_path = bundle;
    bad_path.manifest.resource_files.push_back("../../etc/passwd");
    expect(!loadThemeFromPackageBundle(bad_path, mgr), "Path traversal package rejected");

    ThemePackageBundle bad_shader = bundle;
    bad_shader.manifest.requests_custom_shader = true;
    expect(!loadThemeFromPackageBundle(bad_shader, mgr), "Custom shader execution request rejected");

    ThemePackageBundle bad_license = bundle;
    bad_license.license_text.clear();
    expect(!loadThemeFromPackageBundle(bad_license, mgr), "Missing license text rejected");

    ThemePackageBundle bad_gcss = bundle;
    bad_gcss.tokens_gcss = ":root { --color-background: #ZZZZZZ; }";
    expect(!loadThemeFromPackageBundle(bad_gcss, mgr), "Invalid GCSS hex color rejected");

    // 3) 바이너리 AOT(.guit) 컴파일, Runtime <-> AOT exact parity, 체크섬 변조 검출.
    auto aot_res = compileThemeToBinaryAot(runtime_theme);
    expect(static_cast<bool>(aot_res) && aot_res.value().size() > 64, "compileThemeToBinaryAot succeeds");
    if (!aot_res) return 1;

    auto restored_res = loadThemeFromBinaryAot(aot_res.value());
    expect(static_cast<bool>(restored_res), "loadThemeFromBinaryAot succeeds");
    if (restored_res) {
        expect(restored_res.value() == runtime_theme, "Runtime GCSS theme == Binary AOT theme (exact parity)");
    }

    auto tampered = aot_res.value();
    tampered.back() ^= 0xFFu;
    expect(!loadThemeFromBinaryAot(tampered), "Tampered AOT binary rejected by FNV-1a checksum");

    auto bad_magic = aot_res.value();
    bad_magic[0] = 'X';
    expect(!loadThemeFromBinaryAot(bad_magic), "Corrupt AOT magic header rejected");

    // 4) Runtime GCSS 파싱 vs Binary AOT 로드 속도 비교 (500회 반복).
    const auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < 500; ++i) {
        auto r = loadThemeFromPackageBundle(bundle, mgr);
        if (!r) return 2;
    }
    const auto t1 = std::chrono::steady_clock::now();
    for (int i = 0; i < 500; ++i) {
        auto r = loadThemeFromBinaryAot(aot_res.value());
        if (!r) return 2;
    }
    const auto t2 = std::chrono::steady_clock::now();
    const double gcss_ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
    const double aot_ms = std::chrono::duration<double, std::milli>(t2 - t1).count();

    if (g_failures == 0) {
        std::cout << "core_theme_package_contracts PASS (security=4/4, aot_bytes=" << aot_res.value().size()
                  << ", exact_parity=true, 500x_gcss_ms=" << gcss_ms << ", 500x_aot_ms=" << aot_ms << ")\n";
        return 0;
    }
    std::cerr << "core_theme_package_contracts FAILED (" << g_failures << " failures)\n";
    return 1;
}

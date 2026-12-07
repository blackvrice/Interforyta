#include <graphics-ui/core/control_templates.hpp>
#include <graphics-ui/core/theme_package.hpp>

#include <chrono>
#include <iostream>
#include <limits>
#include <string>
#include <string_view>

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

    // 5) P30-03: 명시적 Little-Endian TLV 헤더, 알 수 없는 미래 필드 forward-skip, 절단/오버플로/NaN/버전 경계 검증.
    {
        auto fnv1a64 = [](std::span<const std::uint8_t> bytes) -> std::uint64_t {
            std::uint64_t h = 14695981039346656037ull;
            for (const std::uint8_t b : bytes) {
                h ^= b;
                h *= 1099511628211ull;
            }
            return h;
        };
        auto writeChecksum = [&](std::vector<std::uint8_t>& buf) {
            const std::uint64_t cs = fnv1a64(std::span<const std::uint8_t>(buf.data() + 16, buf.size() - 16));
            for (int i = 0; i < 8; ++i) {
                buf[8 + i] = static_cast<std::uint8_t>((cs >> (i * 8)) & 0xFFu);
            }
        };

        const auto& aot = aot_res.value();
        // 명시적 Little-Endian 매직/버전(2)/필드수(12) 검증.
        expect(aot.size() > 20 &&
               aot[0] == 'G' && aot[1] == 'U' && aot[2] == 'I' && aot[3] == 'T' &&
               aot[4] == 2u && aot[5] == 0u && aot[6] == 0u && aot[7] == 0u &&
               aot[16] == 12u && aot[17] == 0u && aot[18] == 0u && aot[19] == 0u,
               "Portable Little-Endian GUIT v2 header & 12 TLV fields verified");

        // 알 수 없는 미래 확장 필드(tag 0x0999, 5 bytes "EXTRA") forward-compatible skip 검증.
        auto with_unknown = aot;
        with_unknown[16] = 13u; // field_count = 13
        with_unknown.push_back(0x99u); // tag LE low
        with_unknown.push_back(0x09u); // tag LE high
        with_unknown.push_back(5u);    // len LE = 5
        with_unknown.push_back(0u);
        with_unknown.push_back(0u);
        with_unknown.push_back(0u);
        for (char c : std::string_view("EXTRA")) with_unknown.push_back(static_cast<std::uint8_t>(c));
        writeChecksum(with_unknown);
        auto fwd_res = loadThemeFromBinaryAot(with_unknown);
        expect(static_cast<bool>(fwd_res) && *fwd_res == runtime_theme,
               "Unknown future TLV field safely skipped with exact ThemeProfile parity");

        // 절단(Truncation) 경계 전수 검증.
        std::size_t trunc_rejected = 0;
        const std::size_t trunc_points[] = {0, 4, 8, 15, 16, 19, 25, 64, aot.size() - 1};
        for (std::size_t cut : trunc_points) {
            if (!loadThemeFromBinaryAot(std::span<const std::uint8_t>(aot.data(), cut))) {
                ++trunc_rejected;
            }
        }
        expect(trunc_rejected == 9u, "All 9 truncation boundaries rejected");

        // 정수 오버플로(field_len = 0xFFFFFFFF) 거부 검증.
        auto overflow_tlv = aot;
        overflow_tlv[16] = 13u;
        overflow_tlv.push_back(0x99u);
        overflow_tlv.push_back(0x09u);
        overflow_tlv.push_back(0xFFu);
        overflow_tlv.push_back(0xFFu);
        overflow_tlv.push_back(0xFFu);
        overflow_tlv.push_back(0xFFu);
        writeChecksum(overflow_tlv);
        expect(!loadThemeFromBinaryAot(overflow_tlv), "Integer overflow field_len=0xFFFFFFFF rejected");

        // 미지원 버전(v1 / v99) 거부 검증.
        auto old_ver = aot;
        old_ver[4] = 1u;
        expect(!loadThemeFromBinaryAot(old_ver), "Unsupported GUIT version 1 rejected");
        auto future_ver = aot;
        future_ver[4] = 99u;
        expect(!loadThemeFromBinaryAot(future_ver), "Unsupported GUIT version 99 rejected");

        // Trailing garbage 거부 검증.
        auto trailing = aot;
        trailing.push_back(0xAAu);
        writeChecksum(trailing);
        expect(!loadThemeFromBinaryAot(trailing), "Trailing garbage bytes rejected");

        // NaN / Inf 포함 ThemeProfile 직렬화 거부 검증.
        ThemeProfile nan_profile = runtime_theme;
        nan_profile.spacing.unit = std::numeric_limits<double>::quiet_NaN();
        expect(!compileThemeToBinaryAot(nan_profile), "NaN ThemeProfile rejected during AOT compile");
        ThemeProfile inf_profile = runtime_theme;
        inf_profile.surface_material.blur_radius = std::numeric_limits<double>::infinity();
        expect(!compileThemeToBinaryAot(inf_profile), "Inf ThemeProfile rejected during AOT compile");
    }

    if (g_failures == 0) {
        std::cout << "core_theme_package_contracts PASS (security=4/4, aot_bytes=" << aot_res.value().size()
                  << ", exact_parity=true, portable_le_tlv_v2=true, 500x_gcss_ms=" << gcss_ms << ", 500x_aot_ms=" << aot_ms << ")\n";
        return 0;
    }
    std::cerr << "core_theme_package_contracts FAILED (" << g_failures << " failures)\n";
    return 1;
}

// GraphicsUI Typography 및 Text Rendering Core 계약 단위 테스트.

#include <graphics-ui/core/control_templates.hpp>
#include <graphics-ui/core/gxml_advanced.hpp>
#include <graphics-ui/core/official_themes.hpp>
#include <graphics-ui/core/render.hpp>
#include <graphics-ui/core/theme_engine.hpp>
#include <graphics-ui/core/typography.hpp>
#include <graphics-ui/core/ui_control_runtime.hpp>

#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <memory>
#include <span>
#include <string>
#include <thread>
#include <variant>
#include <vector>

using namespace graphics_ui::core;

namespace {

int g_failures = 0;

void check(bool cond, const char* expr, int line) {
    if (!cond) {
        std::cerr << "[FAIL] line " << line << ": " << expr << "\n";
        ++g_failures;
    }
}

#define CHECK(expr) check((expr), #expr, __LINE__)

void testTypographyTokens() {
    const TypographyScale scale = defaultTypographyScale();

    // 19종 토큰 기본 크기/굵기 및 TabularNumbers 검증.
    CHECK(scale.token(TypographyTokenRole::display_large).font_size == 48.0 && scale.token(TypographyTokenRole::display_large).font_weight == font_weight::semi_bold);
    CHECK(scale.token(TypographyTokenRole::display_medium).font_size == 36.0 && scale.token(TypographyTokenRole::display_medium).font_weight == font_weight::semi_bold);
    CHECK(scale.token(TypographyTokenRole::display_small).font_size == 32.0 && scale.token(TypographyTokenRole::display_small).font_weight == font_weight::semi_bold);
    CHECK(scale.token(TypographyTokenRole::headline_large).font_size == 28.0 && scale.token(TypographyTokenRole::headline_large).font_weight == font_weight::semi_bold);
    CHECK(scale.token(TypographyTokenRole::headline_medium).font_size == 24.0 && scale.token(TypographyTokenRole::headline_medium).font_weight == font_weight::semi_bold);
    CHECK(scale.token(TypographyTokenRole::headline_small).font_size == 20.0 && scale.token(TypographyTokenRole::headline_small).font_weight == font_weight::semi_bold);
    CHECK(scale.token(TypographyTokenRole::title_large).font_size == 18.0 && scale.token(TypographyTokenRole::title_large).font_weight == font_weight::semi_bold);
    CHECK(scale.token(TypographyTokenRole::title_medium).font_size == 16.0 && scale.token(TypographyTokenRole::title_medium).font_weight == font_weight::semi_bold);
    CHECK(scale.token(TypographyTokenRole::title_small).font_size == 14.0 && scale.token(TypographyTokenRole::title_small).font_weight == font_weight::semi_bold);
    CHECK(scale.token(TypographyTokenRole::body_large).font_size == 16.0 && scale.token(TypographyTokenRole::body_large).font_weight == font_weight::regular);
    CHECK(scale.token(TypographyTokenRole::body_medium).font_size == 14.0 && scale.token(TypographyTokenRole::body_medium).font_weight == font_weight::regular);
    CHECK(scale.token(TypographyTokenRole::body_small).font_size == 12.0 && scale.token(TypographyTokenRole::body_small).font_weight == font_weight::regular);
    CHECK(scale.token(TypographyTokenRole::label_large).font_size == 14.0 && scale.token(TypographyTokenRole::label_large).font_weight == font_weight::medium);
    CHECK(scale.token(TypographyTokenRole::label_medium).font_size == 12.0 && scale.token(TypographyTokenRole::label_medium).font_weight == font_weight::medium);
    CHECK(scale.token(TypographyTokenRole::label_small).font_size == 11.0 && scale.token(TypographyTokenRole::label_small).font_weight == font_weight::medium);
    CHECK(scale.token(TypographyTokenRole::caption).font_size == 12.0 && scale.token(TypographyTokenRole::caption).font_weight == font_weight::regular);
    CHECK(scale.token(TypographyTokenRole::code).font_size == 14.0 && scale.token(TypographyTokenRole::code).font_weight == font_weight::regular && scale.token(TypographyTokenRole::code).tabular_numbers);
    CHECK(scale.token(TypographyTokenRole::metric_large).font_size == 32.0 && scale.token(TypographyTokenRole::metric_large).font_weight == font_weight::semi_bold && scale.token(TypographyTokenRole::metric_large).tabular_numbers);
    CHECK(scale.token(TypographyTokenRole::metric_medium).font_size == 24.0 && scale.token(TypographyTokenRole::metric_medium).font_weight == font_weight::semi_bold && scale.token(TypographyTokenRole::metric_medium).tabular_numbers);

    // 토큰 이름 파싱 왕복.
    const TypographyTokenRole all_roles[] = {
        TypographyTokenRole::display_large, TypographyTokenRole::display_medium, TypographyTokenRole::display_small,
        TypographyTokenRole::headline_large, TypographyTokenRole::headline_medium, TypographyTokenRole::headline_small,
        TypographyTokenRole::title_large, TypographyTokenRole::title_medium, TypographyTokenRole::title_small,
        TypographyTokenRole::body_large, TypographyTokenRole::body_medium, TypographyTokenRole::body_small,
        TypographyTokenRole::label_large, TypographyTokenRole::label_medium, TypographyTokenRole::label_small,
        TypographyTokenRole::caption, TypographyTokenRole::code,
        TypographyTokenRole::metric_large, TypographyTokenRole::metric_medium,
    };
    for (const auto r : all_roles) {
        const auto name = typographyTokenRoleName(r);
        CHECK(!name.empty());
        const auto parsed = parseTypographyTokenRole(name);
        CHECK(parsed.has_value() && *parsed == r);
    }
    CHECK(parseTypographyTokenRole("MetricLarge") == TypographyTokenRole::metric_large);
    CHECK(parseTypographyTokenRole("metric_large") == TypographyTokenRole::metric_large);
    CHECK(parseTypographyTokenRole("metric-large") == TypographyTokenRole::metric_large);
    CHECK(!parseTypographyTokenRole("NonExistentToken").has_value());

    // ThemeTypography::resolveToken 및 textStyleFromToken 검증.
    ThemeTypography typo{};
    CHECK(typo.ui_family == "Segoe UI Variable");
    CHECK(!typo.fallback_families.empty());
    const auto metric_tok = typo.resolveToken(TypographyTokenRole::metric_large);
    const TextStyle metric_style = textStyleFromToken(metric_tok, typo.fallback_families);
    CHECK(metric_style.font_family == "Segoe UI Variable");
    CHECK(metric_style.weight == font_weight::semi_bold);
    CHECK(metric_style.tabular_numbers);
    CHECK(metric_style.smoothing == FontSmoothing::default_grayscale);
}

void testFontManager() {
    auto fm_res = FontManager::create();
    CHECK(fm_res.has_value());
    auto& fm = **fm_res;

    // 유효한 글꼴 페이스 등록 및 중복 방지.
    FontFaceDescriptor inter{};
    inter.family = "Inter";
    inter.weight = font_weight::semi_bold;
    inter.style = FontStyle::normal;
    CHECK(fm.registerFontFace(inter).has_value());
    CHECK(fm.registerFontFace(inter).has_value());
    CHECK(fm.statistics().registered_families == 1);
    CHECK(fm.hasFamily("Inter"));

    // 잘못된 입력 거부.
    FontFaceDescriptor bad_face{};
    bad_face.family = "";
    CHECK(!fm.registerFontFace(bad_face).has_value());
    bad_face.family = "BadWeight";
    bad_face.weight = 0;
    CHECK(!fm.registerFontFace(bad_face).has_value());

    // 메모리 폰트 바이너리 헤더 검증 (TTF / OTF / TTC / 손상).
    const std::vector<std::byte> ttf_bytes = {
        std::byte{0x00}, std::byte{0x01}, std::byte{0x00}, std::byte{0x00},
        std::byte{0x00}, std::byte{0x0C}, std::byte{0x00}, std::byte{0x80},
        std::byte{0x00}, std::byte{0x03}, std::byte{0x00}, std::byte{0x40},
    };
    const std::vector<std::byte> otf_bytes = {
        std::byte{'O'}, std::byte{'T'}, std::byte{'T'}, std::byte{'O'},
        std::byte{0x00}, std::byte{0x0A}, std::byte{0x00}, std::byte{0x80},
        std::byte{0x00}, std::byte{0x03}, std::byte{0x00}, std::byte{0x20},
    };
    const std::vector<std::byte> ttc_bytes = {
        std::byte{'t'}, std::byte{'t'}, std::byte{'c'}, std::byte{'f'},
        std::byte{0x00}, std::byte{0x01}, std::byte{0x00}, std::byte{0x00},
        std::byte{0x00}, std::byte{0x00}, std::byte{0x00}, std::byte{0x02},
    };
    const std::vector<std::byte> invalid_bytes = {
        std::byte{'N'}, std::byte{'O'}, std::byte{'P'}, std::byte{'E'},
        std::byte{0x00}, std::byte{0x00}, std::byte{0x00}, std::byte{0x00},
        std::byte{0x00}, std::byte{0x00}, std::byte{0x00}, std::byte{0x00},
    };
    CHECK(detectFontBinaryFormat(ttf_bytes) == FontResourceFormat::truetype_ttf);
    CHECK(detectFontBinaryFormat(otf_bytes) == FontResourceFormat::opentype_otf);
    CHECK(detectFontBinaryFormat(ttc_bytes) == FontResourceFormat::truetype_collection_ttc);
    CHECK(detectFontBinaryFormat(invalid_bytes) == FontResourceFormat::unknown);

    CHECK(fm.registerMemoryFont("Pretendard", ttf_bytes, font_weight::regular).has_value());
    CHECK(fm.registerMemoryFont("JetBrains Mono", otf_bytes, font_weight::regular).has_value());
    CHECK(fm.registerMemoryFont("Noto Sans CJK", ttc_bytes, font_weight::regular).has_value());
    CHECK(!fm.registerMemoryFont("CorruptFont", invalid_bytes, font_weight::regular).has_value());
    CHECK(fm.statistics().memory_font_faces == 3);

    // Fallback 체인 및 Unicode 범위 규칙(한글 -> Pretendard).
    CHECK(fm.setFallbackChain({"Inter", "Pretendard", "Noto Sans CJK"}).has_value());
    CHECK(fm.addUnicodeRangeRule(FontUnicodeRangeRule{0xAC00, 0xD7AF, "Pretendard"}).has_value());
    CHECK(!fm.addUnicodeRangeRule(FontUnicodeRangeRule{0xD7AF, 0xAC00, "Pretendard"}).has_value());

    // 요청한 글꼴 존재 시 직접 해결.
    const std::vector<std::string> req_inter = {"Inter"};
    CHECK(fm.resolveFontFamily(req_inter, U'A') == "Inter");
    // 존재하지 않는 글꼴 요청 시 한글 코드포인트는 Unicode 범위 규칙으로 Pretendard 선택 + 누락 진단 기록.
    const std::vector<std::string> req_missing = {"MissingFont"};
    const std::string resolved_kr = fm.resolveFontFamily(req_missing, U'한');
    CHECK(resolved_kr == "Pretendard");
    CHECK(!fm.missingFontDiagnostics().empty());
    CHECK(fm.statistics().lookup_misses >= 1);

    // 멀티스레드 안전성 검증.
    std::atomic<int> ok_threads{0};
    std::vector<std::thread> workers;
    for (int t = 0; t < 4; ++t) {
        workers.emplace_back([&, t]() {
            const std::vector<std::string> req = {t % 2 == 0 ? "Inter" : "Unknown"};
            for (int i = 0; i < 100; ++i) {
                const auto f = fm.resolveFontFamily(req, U'가');
                if (f.empty()) return;
            }
            ++ok_threads;
        });
    }
    for (auto& w : workers) w.join();
    CHECK(ok_threads.load() == 4);

    fm.clearCacheAndDiagnostics();
    CHECK(fm.missingFontDiagnostics().empty());
}

void testDrawTextBackwardCompatAndControls() {
    // 기존 5-필드 aggregate 초기화 하위 호환성 확인.
    const DrawText legacy_cmd{
        LayoutRect{0.0, 0.0, 100.0, 24.0},
        FontId{1},
        14.0,
        "Legacy",
        RenderColor{255, 255, 255, 255},
    };
    CHECK(legacy_cmd.style.weight == font_weight::regular);
    CHECK(legacy_cmd.style.style == FontStyle::normal);
    CHECK(legacy_cmd.style.smoothing == FontSmoothing::default_grayscale);

    // UiControlHost + ControlTemplateRegistry에 Typography Token / TextStyle 반영 확인.
    auto mgr_u = ThemeManager::create();
    auto tpl_u = ControlTemplateRegistry::create();
    CHECK(mgr_u.has_value() && tpl_u.has_value());
    std::shared_ptr<ThemeManager> mgr = std::move(*mgr_u);
    std::shared_ptr<ControlTemplateRegistry> tpl = std::move(*tpl_u);
    CHECK(registerAllOfficialThemes(*mgr).has_value());
    CHECK(mgr->setTheme("fluent2.dark").has_value());

    auto host_u = UiControlHost::create(mgr, tpl);
    CHECK(host_u.has_value());
    auto& host = **host_u;

    UiElementSpec root{};
    root.id = "root";
    root.control_kind = UiControlKind::panel;
    root.focusable = false;
    CHECK(host.createElement(root).has_value());

    UiElementSpec metric{};
    metric.id = "cpu_metric";
    metric.parent_id = "root";
    metric.kind = TemplateControlKind::card_panel;
    metric.text = "29.9%";
    metric.typography_token = TypographyTokenRole::metric_large;
    metric.layout_style.preferred_width = 200.0;
    metric.layout_style.preferred_height = 48.0;
    CHECK(host.createElement(metric).has_value());

    UiElementSpec btn{};
    btn.id = "apply_btn";
    btn.parent_id = "root";
    btn.control_kind = UiControlKind::button;
    btn.text = "Apply";
    btn.layout_style.preferred_width = 120.0;
    btn.layout_style.preferred_height = 36.0;
    CHECK(host.createElement(btn).has_value());

    // 동적 setProperty로 weight/style 변경 확인.
    CHECK(host.setProperty("apply_btn", "font_weight", StateValue{std::int64_t{700}}).has_value());
    CHECK(host.setProperty("apply_btn", "font_style", StateValue{std::string{"italic"}}).has_value());

    auto frame = host.buildDisplayListForViewport(LayoutSize{800.0, 600.0}, FontId{1});
    CHECK(frame.has_value());

    bool found_metric = false;
    bool found_btn = false;
    for (const auto& cmd : frame->commands()) {
        if (const auto* dt = std::get_if<DrawText>(&cmd)) {
            if (dt->utf8 == "29.9%") {
                found_metric = true;
                CHECK(std::abs(dt->em_size - 32.0) < 0.01);
                CHECK(dt->style.weight == font_weight::semi_bold);
                CHECK(dt->style.tabular_numbers);
                CHECK(!dt->style.font_family.empty());
            } else if (dt->utf8 == "Apply") {
                found_btn = true;
                CHECK(dt->style.weight == font_weight::bold);
                CHECK(dt->style.style == FontStyle::italic);
            }
        }
    }
    CHECK(found_metric);
    CHECK(found_btn);
}

void testGxmlGcssTypographyAndAotRoundTrip() {
    const std::string gxml = R"(
        <Panel id="root">
            <Label id="title" class="hdr" typography="HeadlineSmall">System Monitor</Label>
            <Label id="val" class="metric">42.5%</Label>
        </Panel>
    )";
    const std::string gcss = R"(
        .hdr {
            font-family: "Segoe UI Variable";
            font-weight: 600;
            font-style: italic;
            font-stretch: semi-condensed;
            line-height: 1.35;
            letter-spacing: -0.2px;
            text-align: center;
            text-decoration: underline;
        }
        .metric {
            typography: MetricLarge;
            font-variant-numeric: tabular-nums;
            color: #ffffff;
        }
    )";

    auto aot = compileGxmlGcssToAot(gxml, gcss);
    CHECK(aot.has_value());
    auto loaded = loadGxmlGcssFromAot(*aot);
    CHECK(loaded.has_value());

    const ThemeProfile theme{};
    const GcssResolvedStyle hdr_style = resolveGcssStyle(*loaded, "Label", "title", "hdr", GcssPseudoState::none, theme);
    CHECK(hdr_style.extended.font_family == "Segoe UI Variable");
    CHECK(hdr_style.extended.font_weight == 600);
    CHECK(hdr_style.extended.font_style == FontStyle::italic);
    CHECK(hdr_style.extended.font_stretch == FontStretch::semi_condensed);
    CHECK(hdr_style.extended.line_height.has_value() && std::abs(*hdr_style.extended.line_height - 1.35) < 1e-6);
    CHECK(hdr_style.extended.letter_spacing.has_value() && std::abs(*hdr_style.extended.letter_spacing - (-0.2)) < 1e-6);
    CHECK(hdr_style.extended.text_align == TextAlignment::center);
    CHECK(hdr_style.extended.text_decoration == TextDecoration::underline);

    const GcssResolvedStyle metric_style = resolveGcssStyle(*loaded, "Label", "val", "metric", GcssPseudoState::none, theme);
    CHECK(metric_style.extended.typography_token == TypographyTokenRole::metric_large);
    CHECK(metric_style.extended.tabular_numbers == true);

    // 실제 UiControlHost::mountGxmlPackage -> DisplayList DrawText 전달 검증.
    auto mgr_u = ThemeManager::create();
    auto tpl_u = ControlTemplateRegistry::create();
    std::shared_ptr<ThemeManager> mgr = std::move(*mgr_u);
    std::shared_ptr<ControlTemplateRegistry> tpl = std::move(*tpl_u);
    CHECK(registerAllOfficialThemes(*mgr).has_value());
    auto host_u = UiControlHost::create(mgr, tpl);
    CHECK(host_u.has_value());
    auto mounted = (*host_u)->mountGxmlPackage(*loaded, {}, {});
    CHECK(mounted.has_value() && *mounted >= 3);

    auto frame = (*host_u)->buildDisplayListForViewport(LayoutSize{640.0, 480.0}, FontId{1});
    CHECK(frame.has_value());
    bool found_gcss_metric = false;
    bool found_gcss_hdr = false;
    for (const auto& cmd : frame->commands()) {
        if (const auto* dt = std::get_if<DrawText>(&cmd)) {
            if (dt->utf8 == "42.5%") {
                found_gcss_metric = true;
                CHECK(std::abs(dt->em_size - 32.0) < 0.01);
                CHECK(dt->style.weight == font_weight::semi_bold);
                CHECK(dt->style.tabular_numbers);
            } else if (dt->utf8 == "System Monitor") {
                found_gcss_hdr = true;
                CHECK(dt->style.style == FontStyle::italic);
                CHECK(dt->style.decoration == TextDecoration::underline);
                CHECK(dt->style.alignment == TextAlignment::center);
            }
        }
    }
    CHECK(found_gcss_metric);
    CHECK(found_gcss_hdr);
}

} // namespace

int main() {
    testTypographyTokens();
    testFontManager();
    testDrawTextBackwardCompatAndControls();
    testGxmlGcssTypographyAndAotRoundTrip();

    if (g_failures > 0) {
        std::cerr << "core_typography_contracts FAILED (" << g_failures << " failures)\n";
        return 1;
    }
    std::cout << "core_typography_contracts PASS (tokens=19, font_manager, controls, gxml/gcss_aot)\n";
    return 0;
}

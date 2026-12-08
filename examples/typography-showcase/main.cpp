// GraphicsUI Typography Showcase & GPU Verification App (Windows Win32 + GraphicsUI::SdkRenderer D3D12).
// - 대화형 모드: 실제 Win32 창에서 FontWeight(100~900), Style, Size, 19종 Typography Token,
//   System Monitor 권장 계층, 다국어(한/영/일/중), 장식, Light/Dark 테마 및 실시간 GlyphAtlas 통계를 렌더링한다.
// - --verify 모드: 숨김/Offscreen GPU 경로로 픽셀 수준 정확성(Weight 400 vs 700, Normal vs Italic,
//   8-bit Grayscale AA vs Aliased, Underline/Strikethrough, Missing Font Fallback, DPI 1.0/1.5/2.0) 및
//   성능(P50/P95)을 자동 검증하고 선택적으로 JSON 리시트를 기록한다.

#include <graphics-ui/core/control_templates.hpp>
#include <graphics-ui/core/official_themes.hpp>
#include <graphics-ui/core/render.hpp>
#include <graphics-ui/core/theme_engine.hpp>
#include <graphics-ui/core/typography.hpp>
#include <graphics-ui/core/ui_control_runtime.hpp>
#include <graphics-ui/sdk/renderer.hpp>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#ifdef DrawText
#undef DrawText
#endif
#endif

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

using namespace graphics_ui;
using namespace graphics_ui::core;
using namespace graphics_ui::sdk;
using GuiFillRect = graphics_ui::core::FillRect;
using GuiDrawText = graphics_ui::core::DrawText;

namespace {

std::uint64_t hashImage(const OffscreenImage& img) noexcept {
    std::uint64_t h = 14695981039346656037ULL;
    for (const auto& px : img.pixels) {
        h ^= px.red;   h *= 1099511628211ULL;
        h ^= px.green; h *= 1099511628211ULL;
        h ^= px.blue;  h *= 1099511628211ULL;
        h ^= px.alpha; h *= 1099511628211ULL;
    }
    return h;
}

struct PixelMetrics {
    std::uint64_t hash{0};
    std::size_t non_bg_pixels{0};
    std::size_t intermediate_aa_pixels{0};
};

PixelMetrics analyzeTextPixels(const OffscreenImage& img, RenderColor bg, RenderColor fg) noexcept {
    PixelMetrics m{};
    m.hash = hashImage(img);
    for (const auto& px : img.pixels) {
        const bool is_bg = (px.red == bg.red && px.green == bg.green && px.blue == bg.blue);
        if (!is_bg) {
            ++m.non_bg_pixels;
            const bool is_exact_fg = (px.red == fg.red && px.green == fg.green && px.blue == fg.blue);
            if (!is_exact_fg) {
                ++m.intermediate_aa_pixels;
            }
        }
    }
    return m;
}

core::Result<DisplayList> makeDisplayListFromDraws(double w, double h, const std::vector<DrawCommand>& draws) {
    auto mgr_u = ThemeManager::create();
    auto tpl_u = ControlTemplateRegistry::create();
    if (!mgr_u || !tpl_u) return std::unexpected(core::ErrorCode::out_of_memory);
    std::shared_ptr<ThemeManager> mgr = std::move(*mgr_u);
    std::shared_ptr<ControlTemplateRegistry> tpl = std::move(*tpl_u);
    auto host_u = UiControlHost::create(mgr, tpl);
    if (!host_u) return std::unexpected(host_u.error());
    UiElementSpec root{};
    root.id = "canvas";
    root.control_kind = UiControlKind::panel;
    root.focusable = false;
    root.layout_style.preferred_width = w;
    root.layout_style.preferred_height = h;
    if (auto r = (*host_u)->createElement(root); !r) return std::unexpected(r.error());
    (*host_u)->setCustomDrawCallback("canvas", [&draws](const UiCustomDrawContext&, std::vector<DrawCommand>& out) {
        out.insert(out.end(), draws.begin(), draws.end());
    });
    return (*host_u)->buildDisplayListForViewport(LayoutSize{w, h}, FontId{1});
}

core::Result<DisplayList> buildSingleTextList(double w, double h, RenderColor bg, RenderColor fg,
                                              double font_size, std::string text, TextStyle style) {
    std::vector<DrawCommand> draws;
    draws.push_back(GuiFillRect{LayoutRect{0.0, 0.0, w, h}, bg});
    draws.push_back(GuiDrawText{LayoutRect{16.0, 12.0, w - 32.0, h - 24.0}, FontId{1}, font_size, std::move(text), fg, std::move(style)});
    return makeDisplayListFromDraws(w, h, draws);
}

core::Result<DisplayList> buildShowcaseDisplayList(const ThemeProfile& theme, double width, double height,
                                                   double dpi_scale, const GlyphAtlasStatistics& atlas_stats,
                                                   double last_frame_ms) {
    std::vector<DrawCommand> list;
    const RenderColor bg = theme.colors.background;
    const RenderColor card = theme.colors.surface;
    const RenderColor border = theme.colors.border;
    const RenderColor fg = theme.colors.text_primary;
    const RenderColor muted = theme.colors.text_secondary;
    const RenderColor accent = theme.colors.primary;

    list.push_back(GuiFillRect{LayoutRect{0.0, 0.0, width, height}, bg});

    auto makeStyle = [&](TypographyTokenRole role) {
        const auto tok = theme.typography.resolveToken(role);
        return textStyleFromToken(tok, theme.typography.fallback_families);
    };

    // 1) 상단 헤더 (System Monitor 타이틀 계층: HeadlineSmall 20px / 600).
    list.push_back(GuiFillRect{LayoutRect{0.0, 0.0, width, 56.0}, card});
    list.push_back(GuiFillRect{LayoutRect{0.0, 55.0, width, 1.0}, border});
    {
        auto ts = makeStyle(TypographyTokenRole::headline_small);
        list.push_back(GuiDrawText{LayoutRect{20.0, 14.0, 560.0, 32.0}, FontId{1}, 20.0,
                           "GraphicsUI Typography Showcase & System Monitor Preview", fg, std::move(ts)});
    }
    {
        auto ts = makeStyle(TypographyTokenRole::caption);
        ts.tabular_numbers = true;
        ts.alignment = TextAlignment::right;
        std::ostringstream oss;
        oss << std::fixed << std::setprecision(2)
            << "Theme: " << theme.id << " | DPI: " << dpi_scale << "x | Frame: " << last_frame_ms
            << " ms | Atlas: " << atlas_stats.cached_glyphs << " glyphs / " << atlas_stats.pages << "p";
        list.push_back(GuiDrawText{LayoutRect{width - 560.0, 18.0, 540.0, 24.0}, FontId{1}, 12.0, oss.str(), muted, std::move(ts)});
    }

    // 2) 좌측 패널: FontWeight 100~900 & Style 비교.
    list.push_back(GuiFillRect{LayoutRect{20.0, 74.0, 420.0, 340.0}, card});
    {
        auto ts = makeStyle(TypographyTokenRole::title_medium);
        list.push_back(GuiDrawText{LayoutRect{36.0, 86.0, 380.0, 28.0}, FontId{1}, 16.0,
                           "Font Weight (100 - 900) & Styles", accent, std::move(ts)});
    }
    const std::pair<std::uint16_t, const char*> weights[] = {
        {100, "100 Thin       - The quick brown fox 0123456789"},
        {200, "200 ExtraLight - The quick brown fox 0123456789"},
        {300, "300 Light      - The quick brown fox 0123456789"},
        {400, "400 Regular    - The quick brown fox 0123456789"},
        {500, "500 Medium     - The quick brown fox 0123456789"},
        {600, "600 SemiBold   - The quick brown fox 0123456789"},
        {700, "700 Bold       - The quick brown fox 0123456789"},
        {800, "800 ExtraBold  - The quick brown fox 0123456789"},
        {900, "900 Black      - The quick brown fox 0123456789"},
    };
    double wy = 120.0;
    for (const auto& [w, label] : weights) {
        TextStyle ts = makeStyle(TypographyTokenRole::body_medium);
        ts.weight = w;
        list.push_back(GuiDrawText{LayoutRect{36.0, wy, 390.0, 24.0}, FontId{1}, 14.0, label, fg, std::move(ts)});
        wy += 24.0;
    }
    {
        TextStyle ts_it = makeStyle(TypographyTokenRole::body_medium);
        ts_it.style = FontStyle::italic;
        list.push_back(GuiDrawText{LayoutRect{36.0, wy + 8.0, 190.0, 24.0}, FontId{1}, 14.0, "Italic Style Sample", fg, std::move(ts_it)});

        TextStyle ts_ul = makeStyle(TypographyTokenRole::body_medium);
        ts_ul.decoration = TextDecoration::underline;
        list.push_back(GuiDrawText{LayoutRect{230.0, wy + 8.0, 190.0, 24.0}, FontId{1}, 14.0, "Underline Decoration", accent, std::move(ts_ul)});

        TextStyle ts_st = makeStyle(TypographyTokenRole::body_medium);
        ts_st.decoration = TextDecoration::strikethrough;
        list.push_back(GuiDrawText{LayoutRect{36.0, wy + 34.0, 220.0, 24.0}, FontId{1}, 14.0, "Strikethrough Sample", muted, std::move(ts_st)});
    }

    // 3) 우측 상단 패널: System Monitor 권장 타이포그래피 계층 카드 3종.
    struct MetricCard { const char* title; const char* value; const char* sub; };
    const MetricCard cards[] = {
        {"CPU Utilization", "29.9%", "12 Cores / 3.85 GHz"},
        {"Memory Usage", "14.2 GB", "44.3% of 32.0 GB DDR4"},
        {"GPU GTX 1660S", "18.4%", "42 C / 1.4 GB VRAM"},
    };
    double cx = 460.0;
    for (const auto& c : cards) {
        list.push_back(GuiFillRect{LayoutRect{cx, 74.0, 256.0, 134.0}, card});
        auto ts_hdr = makeStyle(TypographyTokenRole::title_medium);
        list.push_back(GuiDrawText{LayoutRect{cx + 16.0, 88.0, 224.0, 26.0}, FontId{1}, 16.0, c.title, muted, std::move(ts_hdr)});

        auto ts_val = makeStyle(TypographyTokenRole::metric_large);
        list.push_back(GuiDrawText{LayoutRect{cx + 16.0, 118.0, 224.0, 44.0}, FontId{1}, 32.0, c.value, fg, std::move(ts_val)});

        auto ts_sub = makeStyle(TypographyTokenRole::caption);
        ts_sub.tabular_numbers = true;
        list.push_back(GuiDrawText{LayoutRect{cx + 16.0, 174.0, 224.0, 22.0}, FontId{1}, 12.0, c.sub, accent, std::move(ts_sub)});
        cx += 270.0;
    }

    // 4) 우측 중단 패널: 다국어(한글/영문/일본어/중국어) 및 Typography Scale 샘플.
    list.push_back(GuiFillRect{LayoutRect{460.0, 224.0, 796.0, 190.0}, card});
    {
        auto ts = makeStyle(TypographyTokenRole::title_medium);
        list.push_back(GuiDrawText{LayoutRect{476.0, 236.0, 760.0, 26.0}, FontId{1}, 16.0,
                           "Multilingual & Fallback Verification (KR / EN / JP / CN)", accent, std::move(ts)});
    }
    {
        auto ts = makeStyle(TypographyTokenRole::headline_medium);
        list.push_back(GuiDrawText{LayoutRect{476.0, 268.0, 760.0, 34.0}, FontId{1}, 24.0,
                           "가독성 높은 한글 타이포그래피 123.45% — ClearType Grayscale AA", fg, std::move(ts)});
    }
    {
        auto ts = makeStyle(TypographyTokenRole::body_large);
        list.push_back(GuiDrawText{LayoutRect{476.0, 310.0, 760.0, 28.0}, FontId{1}, 16.0,
                           "日本語テスト: システムモニター | 中文测试: 图形界面字体渲染", fg, std::move(ts)});
    }
    {
        auto ts = makeStyle(TypographyTokenRole::code);
        ts.font_family = theme.typography.mono_family;
        list.push_back(GuiDrawText{LayoutRect{476.0, 346.0, 760.0, 26.0}, FontId{1}, 14.0,
                           "Code Token (14px Mono): const TextStyle ts{.weight = 600, .tabular_numbers = true};", muted, std::move(ts)});
    }
    {
        auto ts = makeStyle(TypographyTokenRole::label_large);
        ts.letter_spacing = 1.2;
        list.push_back(GuiDrawText{LayoutRect{476.0, 378.0, 760.0, 24.0}, FontId{1}, 14.0,
                           "LETTER SPACING +1.2px | TABULAR NUMBERS: 00:12:34.567", fg, std::move(ts)});
    }

    // 5) 하단 패널: Size Ladder (10px ~ 48px DisplayLarge).
    list.push_back(GuiFillRect{LayoutRect{20.0, 430.0, 1236.0, 260.0}, card});
    {
        auto ts = makeStyle(TypographyTokenRole::display_large);
        list.push_back(GuiDrawText{LayoutRect{36.0, 444.0, 1200.0, 62.0}, FontId{1}, 48.0,
                           "DisplayLarge 48px SemiBold — GraphicsUI", fg, std::move(ts)});
    }
    {
        auto ts = makeStyle(TypographyTokenRole::display_small);
        list.push_back(GuiDrawText{LayoutRect{36.0, 514.0, 1200.0, 44.0}, FontId{1}, 32.0,
                           "DisplaySmall 32px SemiBold — 실시간 GPU 텍스트 렌더링", fg, std::move(ts)});
    }
    {
        auto ts = makeStyle(TypographyTokenRole::title_large);
        list.push_back(GuiDrawText{LayoutRect{36.0, 566.0, 1200.0, 30.0}, FontId{1}, 18.0,
                           "TitleLarge 18px | TitleMedium 16px | BodyMedium 14px | Caption 12px", muted, std::move(ts)});
    }
    {
        auto ts = makeStyle(TypographyTokenRole::caption);
        list.push_back(GuiDrawText{LayoutRect{36.0, 650.0, 1200.0, 24.0}, FontId{1}, 12.0,
                           "[Interactive Keys] T: Toggle Light/Dark Theme | 1/2/3: Preview DPI 1.0x/1.5x/2.0x | ESC: Exit",
                           muted, std::move(ts)});
    }

    return makeDisplayListFromDraws(width, height, list);
}

int runVerification(bool use_warp, bool use_validation, const std::string& json_out_path) {
    Options opts;
    opts.backend = Backend::d3d12;
    opts.adapter_class = use_warp ? AdapterClass::software : AdapterClass::hardware;
    opts.validation = use_validation;
    opts.reuse_upload_buffers = true;

    auto renderer_res = Renderer::create(opts);
    if (!renderer_res) {
        std::cerr << "FAIL: Renderer::create failed: " << renderer_res.error().message << "\n";
        return 1;
    }
    auto& renderer = **renderer_res;
    if (!renderer.registerFont(FontId{1}, "Segoe UI Variable")) {
        if (!renderer.registerFont(FontId{1}, "Segoe UI")) {
            std::cerr << "FAIL: registerFont failed (Segoe UI Variable / Segoe UI)\n";
            return 2;
        }
    }

    const RenderColor bg{20, 24, 30, 255};
    const RenderColor fg{245, 248, 252, 255};
    const OffscreenTarget small_target{420, 72, Format::rgba8_unorm, bg};

    auto renderText = [&](const std::string& text, double size, TextStyle style,
                          OffscreenTarget target, double dpi = 1.0) -> std::optional<OffscreenImage> {
        auto list = buildSingleTextList(
            static_cast<double>(target.width) / dpi,
            static_cast<double>(target.height) / dpi,
            bg, fg, size, text, std::move(style));
        if (!list) return std::nullopt;
        DisplayListOptions dlo{};
        dlo.dpi_scale = dpi;
        auto out = renderer.render(*list, target, dlo);
        if (!out || !std::holds_alternative<OffscreenImage>(*out)) return std::nullopt;
        return std::get<OffscreenImage>(std::move(*out));
    };

    // 1) Weight 400 vs 700 픽셀 차이 검증.
    TextStyle st400{}; st400.font_family = "Segoe UI"; st400.weight = font_weight::regular;
    TextStyle st700{}; st700.font_family = "Segoe UI"; st700.weight = font_weight::bold;
    auto img400 = renderText("GraphicsUI 29.9%", 24.0, st400, small_target);
    auto img700 = renderText("GraphicsUI 29.9%", 24.0, st700, small_target);
    if (!img400 || !img700) { std::cerr << "FAIL: weight render failed\n"; return 3; }
    const auto m400 = analyzeTextPixels(*img400, bg, fg);
    const auto m700 = analyzeTextPixels(*img700, bg, fg);
    if (m400.non_bg_pixels == 0 || m700.non_bg_pixels == 0 || m400.hash == m700.hash) {
        std::cerr << "FAIL: Weight 400 vs 700 did not produce distinct rendered pixels\n";
        return 4;
    }

    // 2) Normal vs Italic 픽셀 차이 검증.
    TextStyle st_it = st400; st_it.style = FontStyle::italic;
    auto img_it = renderText("GraphicsUI 29.9%", 24.0, st_it, small_target);
    if (!img_it) { std::cerr << "FAIL: italic render failed\n"; return 5; }
    const auto m_it = analyzeTextPixels(*img_it, bg, fg);
    if (m_it.non_bg_pixels == 0 || m_it.hash == m400.hash) {
        std::cerr << "FAIL: Normal vs Italic did not produce distinct rendered pixels\n";
        return 6;
    }

    // 3) 8-bit Grayscale AA vs 1-bit Aliased 픽셀 검증.
    TextStyle st_aliased = st400; st_aliased.smoothing = FontSmoothing::aliased;
    auto img_aliased = renderText("GraphicsUI 29.9%", 24.0, st_aliased, small_target);
    if (!img_aliased) { std::cerr << "FAIL: aliased render failed\n"; return 7; }
    const auto m_aliased = analyzeTextPixels(*img_aliased, bg, fg);
    if (m400.intermediate_aa_pixels == 0 || m400.hash == m_aliased.hash) {
        std::cerr << "FAIL: Grayscale AA intermediate pixels missing (aa=" << m400.intermediate_aa_pixels << ")\n";
        return 8;
    }

    // 4) Underline / Strikethrough 픽셀 검증.
    TextStyle st_ul = st400; st_ul.decoration = TextDecoration::underline;
    TextStyle st_st = st400; st_st.decoration = TextDecoration::strikethrough;
    auto img_ul = renderText("GraphicsUI 29.9%", 24.0, st_ul, small_target);
    auto img_st = renderText("GraphicsUI 29.9%", 24.0, st_st, small_target);
    if (!img_ul || !img_st) { std::cerr << "FAIL: decoration render failed\n"; return 9; }
    const auto m_ul = analyzeTextPixels(*img_ul, bg, fg);
    const auto m_st = analyzeTextPixels(*img_st, bg, fg);
    if (m_ul.non_bg_pixels < m400.non_bg_pixels + 50 || m_st.non_bg_pixels < m400.non_bg_pixels + 50) {
        std::cerr << "FAIL: Underline/Strikethrough did not render full line (base=" << m400.non_bg_pixels
                  << ", ul=" << m_ul.non_bg_pixels << ", st=" << m_st.non_bg_pixels << ")\n";
        return 10;
    }

    // 5) 누락 글꼴 Fallback + 다국어(한글/영문/일문/중문) 렌더링 검증.
    TextStyle st_fb{};
    st_fb.font_family = "__NonExistentFont_XYZ_999__";
    st_fb.fallback_families = {"Segoe UI", "Malgun Gothic"};
    st_fb.weight = font_weight::semi_bold;
    auto img_fb = renderText("한글 System 日本語 中文 100%", 20.0, st_fb, small_target);
    if (!img_fb) { std::cerr << "FAIL: fallback/multilingual render failed\n"; return 11; }
    const auto m_fb = analyzeTextPixels(*img_fb, bg, fg);
    if (m_fb.non_bg_pixels == 0) {
        std::cerr << "FAIL: fallback/multilingual produced empty pixels\n";
        return 12;
    }

    // 6) DPI 1.0x / 1.5x / 2.0x 스케일링 검증.
    auto img_dpi1 = renderText("DPI Scale Test", 16.0, st400, OffscreenTarget{240, 48, Format::rgba8_unorm, bg}, 1.0);
    auto img_dpi15 = renderText("DPI Scale Test", 16.0, st400, OffscreenTarget{360, 72, Format::rgba8_unorm, bg}, 1.5);
    auto img_dpi2 = renderText("DPI Scale Test", 16.0, st400, OffscreenTarget{480, 96, Format::rgba8_unorm, bg}, 2.0);
    if (!img_dpi1 || !img_dpi15 || !img_dpi2) { std::cerr << "FAIL: DPI scaling render failed\n"; return 13; }
    const auto m_d1 = analyzeTextPixels(*img_dpi1, bg, fg);
    const auto m_d15 = analyzeTextPixels(*img_dpi15, bg, fg);
    const auto m_d2 = analyzeTextPixels(*img_dpi2, bg, fg);
    if (!(m_d1.non_bg_pixels > 0 && m_d15.non_bg_pixels > m_d1.non_bg_pixels && m_d2.non_bg_pixels > m_d15.non_bg_pixels)) {
        std::cerr << "FAIL: DPI pixel growth invalid (" << m_d1.non_bg_pixels << ", "
                  << m_d15.non_bg_pixels << ", " << m_d2.non_bg_pixels << ")\n";
        return 14;
    }

    // 7) 전체 1280x720 쇼케이스 대시보드 워밍업 + 20프레임 성능 측정.
    auto mgr_u = ThemeManager::create();
    if (!mgr_u || !registerAllOfficialThemes(**mgr_u) || !(*mgr_u)->setTheme("fluent2.dark")) {
        std::cerr << "FAIL: theme init failed\n";
        return 15;
    }
    const ThemeProfile active_theme = (*mgr_u)->activeTheme();
    const OffscreenTarget dash_target{1280, 720, Format::rgba8_unorm, active_theme.colors.background};

    GlyphAtlasStatistics stats{};
    for (int i = 0; i < 3; ++i) {
        if (auto s = renderer.glyphAtlasStatistics()) stats = *s;
        auto dl = buildShowcaseDisplayList(active_theme, 1280.0, 720.0, 1.0, stats, 0.0);
        if (!dl || !renderer.render(*dl, dash_target)) { std::cerr << "FAIL: warmup render failed\n"; return 16; }
    }

    std::vector<double> frame_ms;
    frame_ms.reserve(20);
    std::uint64_t dash_hash = 0;
    for (int i = 0; i < 20; ++i) {
        if (auto s = renderer.glyphAtlasStatistics()) stats = *s;
        const double prev_ms = frame_ms.empty() ? 0.0 : frame_ms.back();
        auto dl = buildShowcaseDisplayList(active_theme, 1280.0, 720.0, 1.0, stats, prev_ms);
        if (!dl) { std::cerr << "FAIL: buildShowcaseDisplayList failed\n"; return 17; }
        const auto t0 = std::chrono::steady_clock::now();
        auto out = renderer.render(*dl, dash_target);
        const auto t1 = std::chrono::steady_clock::now();
        if (!out || !std::holds_alternative<OffscreenImage>(*out)) {
            std::cerr << "FAIL: dashboard render failed at frame " << i << "\n";
            return 17;
        }
        if (i == 0) dash_hash = hashImage(std::get<OffscreenImage>(*out));
        frame_ms.push_back(std::chrono::duration<double, std::milli>(t1 - t0).count());
    }
    std::sort(frame_ms.begin(), frame_ms.end());
    const double p50_ms = frame_ms[frame_ms.size() / 2];
    const double p95_ms = frame_ms[static_cast<std::size_t>(frame_ms.size() * 0.95)];
    if (auto s = renderer.glyphAtlasStatistics()) stats = *s;
    const auto rstats_res = renderer.resourceStatistics();
    const std::size_t active_surfaces = rstats_res ? rstats_res->active_surfaces : 0;

    const std::string adapter_name = renderer.selection().adapter ? renderer.selection().adapter->name : "unknown";
    std::cout << "sdk_typography_showcase_verify PASS\n"
              << "  adapter=" << adapter_name << " warp=" << (use_warp ? "true" : "false")
              << " validation=" << (use_validation ? "true" : "false") << "\n"
              << "  weight400_px=" << m400.non_bg_pixels << " weight700_px=" << m700.non_bg_pixels
              << " aa_intermediate_px=" << m400.intermediate_aa_pixels << "\n"
              << "  italic_distinct=true underline_px=" << m_ul.non_bg_pixels
              << " strikethrough_px=" << m_st.non_bg_pixels << "\n"
              << "  fallback_multilingual_px=" << m_fb.non_bg_pixels
              << " dpi_px=[" << m_d1.non_bg_pixels << "," << m_d15.non_bg_pixels << "," << m_d2.non_bg_pixels << "]\n"
              << "  dashboard_1280x720 p50_ms=" << std::fixed << std::setprecision(3) << p50_ms
              << " p95_ms=" << p95_ms << " atlas_pages=" << stats.pages
              << " cached_glyphs=" << stats.cached_glyphs << " cache_hits=" << stats.cache_hits
              << " rasterizations=" << stats.rasterizations << " active_surfaces=" << active_surfaces << "\n";

    if (!json_out_path.empty()) {
        std::filesystem::path p(json_out_path);
        if (p.has_parent_path()) std::filesystem::create_directories(p.parent_path());
        std::ofstream ofs(p, std::ios::binary);
        ofs << "{\n"
            << "  \"status\": \"PASS\",\n"
            << "  \"adapter\": \"" << adapter_name << "\",\n"
            << "  \"warp\": " << (use_warp ? "true" : "false") << ",\n"
            << "  \"validation\": " << (use_validation ? "true" : "false") << ",\n"
            << "  \"weight_400_pixels\": " << m400.non_bg_pixels << ",\n"
            << "  \"weight_700_pixels\": " << m700.non_bg_pixels << ",\n"
            << "  \"grayscale_aa_intermediate_pixels\": " << m400.intermediate_aa_pixels << ",\n"
            << "  \"italic_distinct\": true,\n"
            << "  \"underline_pixels\": " << m_ul.non_bg_pixels << ",\n"
            << "  \"strikethrough_pixels\": " << m_st.non_bg_pixels << ",\n"
            << "  \"fallback_multilingual_pixels\": " << m_fb.non_bg_pixels << ",\n"
            << "  \"dpi_pixels\": [" << m_d1.non_bg_pixels << ", " << m_d15.non_bg_pixels << ", " << m_d2.non_bg_pixels << "],\n"
            << "  \"dashboard_hash\": \"" << std::hex << dash_hash << std::dec << "\",\n"
            << "  \"dashboard_p50_ms\": " << std::fixed << std::setprecision(3) << p50_ms << ",\n"
            << "  \"dashboard_p95_ms\": " << p95_ms << ",\n"
            << "  \"atlas_pages\": " << stats.pages << ",\n"
            << "  \"atlas_cached_glyphs\": " << stats.cached_glyphs << ",\n"
            << "  \"atlas_cache_hits\": " << stats.cache_hits << ",\n"
            << "  \"atlas_rasterizations\": " << stats.rasterizations << ",\n"
            << "  \"active_surfaces\": " << active_surfaces << "\n"
            << "}\n";
    }
    return 0;
}

#ifdef _WIN32
struct InteractiveState {
    bool dark_theme{true};
    double dpi_preview{1.0};
    bool dirty{true};
    bool should_close{false};
};

LRESULT CALLBACK showcaseWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* st = reinterpret_cast<InteractiveState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (msg == WM_CLOSE || msg == WM_DESTROY) {
        if (st) st->should_close = true;
        PostQuitMessage(0);
        return 0;
    }
    if (msg == WM_KEYDOWN && st) {
        if (wp == VK_ESCAPE) { st->should_close = true; PostQuitMessage(0); return 0; }
        if (wp == 'T') { st->dark_theme = !st->dark_theme; st->dirty = true; return 0; }
        if (wp == '1') { st->dpi_preview = 1.0; st->dirty = true; return 0; }
        if (wp == '2') { st->dpi_preview = 1.5; st->dirty = true; return 0; }
        if (wp == '3') { st->dpi_preview = 2.0; st->dirty = true; return 0; }
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

int runInteractive() {
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = showcaseWndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"GraphicsUITypographyShowcaseWnd";
    wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
    RegisterClassExW(&wc);

    InteractiveState state{};
    RECT rc{0, 0, 1280, 720};
    AdjustWindowRect(&rc, WS_OVERLAPPEDWINDOW, FALSE);
    HWND hwnd = CreateWindowExW(
        0, wc.lpszClassName, L"GraphicsUI Typography Showcase (D3D12)",
        WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
        rc.right - rc.left, rc.bottom - rc.top,
        nullptr, nullptr, wc.hInstance, nullptr);
    if (!hwnd) return 1;
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(&state));
    ShowWindow(hwnd, SW_SHOW);

    Options opts;
    opts.backend = Backend::d3d12;
    opts.adapter_class = AdapterClass::hardware;
    opts.reuse_upload_buffers = true;
    auto renderer_res = Renderer::create(opts);
    if (!renderer_res) {
        opts.adapter_class = AdapterClass::software;
        renderer_res = Renderer::create(opts);
    }
    if (!renderer_res) return 2;
    auto& renderer = **renderer_res;
    if (!renderer.registerFont(FontId{1}, "Segoe UI Variable")) {
        (void)renderer.registerFont(FontId{1}, "Segoe UI");
    }

    Win32Surface surf{};
    surf.window = hwnd;
    surf.width = 1280;
    surf.height = 720;
    if (!renderer.attachSurface(surf)) return 3;

    auto mgr_u = ThemeManager::create();
    if (!mgr_u || !registerAllOfficialThemes(**mgr_u)) return 4;

    double last_ms = 0.0;
    MSG msg{};
    while (!state.should_close) {
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) state.should_close = true;
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (state.should_close) break;

        if (state.dirty) {
            (void)(*mgr_u)->setTheme(state.dark_theme ? "fluent2.dark" : "fluent2.light");
            const ThemeProfile active = (*mgr_u)->activeTheme();
            GlyphAtlasStatistics stats{};
            if (auto s = renderer.glyphAtlasStatistics()) stats = *s;
            const auto dl = buildShowcaseDisplayList(active, 1280.0, 720.0, state.dpi_preview, stats, last_ms);
            const auto t0 = std::chrono::steady_clock::now();
            DisplayListOptions dlo{};
            dlo.dpi_scale = 1.0;
            if (dl) {
                if (auto tk = renderer.submitSurfaceFrame(*dl, active.colors.background, dlo)) {
                    (void)renderer.finishFrame(*tk);
                }
            }
            const auto t1 = std::chrono::steady_clock::now();
            last_ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
            state.dirty = false;
        }
        Sleep(16);
    }

    (void)renderer.detachSurface();
    DestroyWindow(hwnd);
    return 0;
}
#endif

} // namespace

int main(int argc, char** argv) {
    bool verify = false;
    bool use_warp = false;
    bool use_validation = false;
    std::string json_out;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--verify") verify = true;
        else if (arg == "--warp") use_warp = true;
        else if (arg == "--validation") use_validation = true;
        else if (arg == "--json" && i + 1 < argc) json_out = argv[++i];
    }

    if (verify) {
        return runVerification(use_warp, use_validation, json_out);
    }
#ifdef _WIN32
    return runInteractive();
#else
    return runVerification(use_warp, use_validation, json_out);
#endif
}

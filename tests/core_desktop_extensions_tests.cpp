#include <graphics-ui/core/charts.hpp>
#include <graphics-ui/core/complex_text.hpp>
#include <graphics-ui/core/component_tree.hpp>
#include <graphics-ui/core/layout.hpp>
#include <graphics-ui/core/native_file_dialog.hpp>
#include <graphics-ui/core/pdf_export.hpp>
#include <graphics-ui/core/render.hpp>
#include <graphics-ui/core/rich_text.hpp>
#include <graphics-ui/core/webview_host.hpp>

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <string>

namespace {

int g_failures = 0;

void expect(bool cond, const char* msg) {
    if (!cond) {
        std::cerr << "[FAIL] " << msg << "\n";
        ++g_failures;
    }
}

void testComplexTextAndColorEmoji() {
    using namespace graphics_ui::core;

    // 1) 아랍어(RTL) + 숫자(EN) + 라틴어 혼합 BiDi 및 연결형(joining) 검증.
    const std::string mixed_arabic = "مرحبا 2026 GraphicsUI";
    auto base_dir = detectBaseDirection(mixed_arabic);
    expect(base_dir && base_dir.value() == TextDirection::rtl, "Arabic-leading paragraph detects RTL");

    auto shaped = shapeComplexText(mixed_arabic, 16.0, TextDirection::auto_detect);
    expect(static_cast<bool>(shaped), "shapeComplexText succeeds for mixed Arabic/digits/Latin");
    if (shaped) {
        const auto& line = shaped.value();
        expect(line.base_direction == TextDirection::rtl, "Resolved base_direction is RTL");
        expect(line.has_rtl, "Mixed line has RTL clusters");
        expect(!line.clusters.empty() && line.total_advance > 0.0, "Shaped clusters have positive advance");

        // 아랍어 연결형(initial/medial/final)이 계산되었는지 확인한다.
        bool saw_joining = false;
        for (const auto& c : line.clusters) {
            if (c.script == ScriptKind::arabic &&
                (c.joining == JoiningForm::initial || c.joining == JoiningForm::medial ||
                 c.joining == JoiningForm::final_form)) {
                saw_joining = true;
            }
        }
        expect(saw_joining, "Arabic contextual joining forms computed");

        // 시각적 히트 테스트 및 논리 오프셋 -> 캐럿 X 역매핑 검증.
        auto caret0 = caretXForOffset(line, 0);
        auto caret_end = caretXForOffset(line, line.utf8.size());
        expect(static_cast<bool>(caret0) && static_cast<bool>(caret_end), "Caret X succeeds for start and end");
        auto mid_hit = hitTestComplexText(line, line.total_advance * 0.5);
        expect(mid_hit.inside && mid_hit.byte_offset <= line.utf8.size(), "Mid hit maps to valid byte offset");
    }

    // 2) 히브리어 + 괄호 미러링 검증.
    const std::string hebrew_parens = "שלום (עולם)";
    auto heb_shaped = shapeComplexText(hebrew_parens, 16.0);
    expect(static_cast<bool>(heb_shaped), "Hebrew shaping succeeds");
    if (heb_shaped) {
        bool saw_mirrored = false;
        for (const auto& c : heb_shaped.value().clusters) {
            if (c.mirrored) saw_mirrored = true;
        }
        expect(saw_mirrored, "RTL parentheses flagged for mirroring");
    }

    // 3) 컬러 이모지(기본 + 국기 + ZWJ) 감지 및 포터블 RGBA8 폴백 래스터화 검증.
    const std::string emoji_line = "안녕 😀🇰🇷👨‍👩‍👧‍👦!";
    auto emoji_shaped = shapeComplexText(emoji_line, 20.0);
    expect(static_cast<bool>(emoji_shaped), "Emoji + Hangul shaping succeeds");
    if (emoji_shaped) {
        expect(emoji_shaped.value().has_color_emoji, "Color emoji clusters detected");
        int emoji_clusters = 0;
        for (const auto& c : emoji_shaped.value().clusters) {
            if (c.is_color_emoji) ++emoji_clusters;
        }
        expect(emoji_clusters >= 3, "At least 3 color emoji grapheme clusters shaped");
    }

    auto bmp = rasterizeFallbackColorEmoji("😀", 32);
    expect(static_cast<bool>(bmp), "Fallback color emoji rasterization succeeds");
    if (bmp) {
        expect(bmp.value().width == 32 && bmp.value().height == 32, "Color emoji bitmap is 32x32");
        expect(bmp.value().rgba_pixels.size() == 32u * 32u * 4u, "Color emoji RGBA buffer size matches");
        // 다색(2색 이상) 비투명 픽셀 확인.
        bool has_core = false;
        bool has_outer = false;
        for (std::size_t i = 0; i < bmp.value().rgba_pixels.size(); i += 4) {
            if (bmp.value().rgba_pixels[i + 3] == 255u) {
                if (bmp.value().rgba_pixels[i + 0] == 255u && bmp.value().rgba_pixels[i + 1] == 244u) {
                    has_core = true;
                } else {
                    has_outer = true;
                }
            }
        }
        expect(has_core && has_outer, "Fallback color emoji has multicolor RGBA pixels");
    }

    // 부정 입력 거부: 비-이모지 래스터화, 잘못된 UTF-8, 비양수 em_size.
    expect(!rasterizeFallbackColorEmoji("A", 32), "Non-emoji rejected by emoji rasterizer");
    expect(!shapeComplexText("hello", 0.0), "Zero em_size rejected");
    const std::string bad_utf8("\xFF\xFE", 2);
    expect(!shapeComplexText(bad_utf8, 14.0), "Invalid UTF-8 rejected");
}

void testNativeFileDialogCore() {
    using namespace graphics_ui::core;

    auto mock = std::make_shared<MockNativeFileDialogHost>();
    NativeFileDialogService svc(mock);

    // 1) SaveFile: 기본 확장자 자동 보정.
    NativeFileDialogResult save_res{};
    save_res.status = NativeFileDialogStatus::selected;
    save_res.paths = {"C:/Projects/demo_scene"};
    mock->enqueueResult(save_res);

    auto saved = svc.saveFile(
        "Save UI Markup",
        "demo_scene",
        "gxml",
        {FileDialogFilter{"GraphicsUI Markup", {"*.gxml", "*.gcss"}}},
        "C:/Projects");
    expect(static_cast<bool>(saved), "saveFile succeeds");
    if (saved) {
        expect(saved.value().status == NativeFileDialogStatus::selected, "saveFile status selected");
        expect(saved.value().paths.size() == 1 && saved.value().paths[0] == "C:/Projects/demo_scene.gxml",
               "saveFile appends default_extension when missing");
    }

    // 2) Cancel 동작.
    NativeFileDialogResult cancel_res{};
    cancel_res.status = NativeFileDialogStatus::cancelled;
    mock->enqueueResult(cancel_res);
    auto opened = svc.openFile("Open Project");
    expect(static_cast<bool>(opened) && opened.value().status == NativeFileDialogStatus::cancelled &&
               opened.value().paths.empty(),
           "Cancelled openFile returns empty paths");

    // 3) 부정 스펙 거부 (폴더 선택기에 파일 필터 지정, 확장자에 점 포함, 빈 패턴).
    NativeFileDialogSpec bad_folder{};
    bad_folder.kind = FileDialogKind::select_folder;
    bad_folder.filters = {FileDialogFilter{"All", {"*.*"}}};
    expect(!svc.show(bad_folder), "Folder picker rejects file filters");

    NativeFileDialogSpec bad_ext{};
    bad_ext.default_extension = ".gxml";
    expect(!svc.show(bad_ext), "Dot-prefixed default_extension rejected");
}

void testRichTextMarkdown() {
    using namespace graphics_ui::core;

    const std::string md =
        "# GraphicsUI 1.0\n\n"
        "Visit [Docs](https://graphicsui.dev/docs) with **bold** and `inline()` code.\n\n"
        "- Item one\n"
        "1. Ordered item\n"
        "> Quoted text\n"
        "---\n"
        "```cpp\n"
        "int x = 42;\n"
        "```\n";

    auto parsed = parseMarkdown(md);
    expect(static_cast<bool>(parsed), "parseMarkdown succeeds");
    if (!parsed) return;
    expect(parsed.value().blocks.size() == 7, "Parsed all 7 Markdown blocks");

    auto laid = layoutRichText(parsed.value());
    expect(static_cast<bool>(laid), "layoutRichText succeeds");
    if (!laid) return;
    expect(laid.value().content_height > 100.0 && !laid.value().draws.empty(), "RichText generated draws");
    expect(laid.value().links.size() == 1, "One clickable link region recorded");
    if (!laid.value().links.empty()) {
        const auto& r = laid.value().links[0].bounds;
        auto hit = hitTestRichTextLink(laid.value(), LayoutPoint{r.x + r.width * 0.5, r.y + r.height * 0.5});
        expect(hit.has_value() && hit->url == "https://graphicsui.dev/docs", "Link hitTest returns exact URL");
    }
}

void testCharts() {
    using namespace graphics_ui::core;

    ChartSpec bar{};
    bar.kind = ChartKind::bar;
    bar.title = "Frame Time (ms)";
    bar.series = {ChartSeries{"GTX", RenderColor{88, 166, 255, 255}, {{"IDE", 1.2}, {"HUD", 0.9}, {"Gallery", 1.3}}}};
    auto layout = buildChartLayout(bar, LayoutRect{0, 0, 400, 240});
    expect(static_cast<bool>(layout), "Bar chart layout succeeds");
    if (layout) {
        expect(layout.value().hit_entries.size() == 3, "Bar chart has 3 hit entries");
        const auto& b0 = layout.value().hit_entries[0].hit_bounds;
        auto hit = hitTestChart(layout.value(), LayoutPoint{b0.x + b0.width * 0.5, b0.y + b0.height * 0.5});
        expect(hit.has_value() && hit->label == "IDE", "Bar chart hitTest returns IDE entry");
    }

    ChartSpec pie{};
    pie.kind = ChartKind::pie;
    pie.series = {ChartSeries{"Mem", RenderColor{100, 180, 90, 255}, {{"Core", 25.0}, {"GPU", 75.0}}}};
    auto pie_layout = buildChartLayout(pie, LayoutRect{0, 0, 300, 160});
    expect(static_cast<bool>(pie_layout) && pie_layout.value().hit_entries.size() == 2 &&
               std::fabs(pie_layout.value().hit_entries[1].percentage - 75.0) < 0.01,
           "Pie chart computes exact percentages");

    ChartSpec bad_nan = bar;
    bad_nan.series[0].points[0].value = std::numeric_limits<double>::quiet_NaN();
    expect(!buildChartLayout(bad_nan, LayoutRect{0, 0, 400, 240}), "NaN value rejected in chart");
}

void testPdfExport() {
    using namespace graphics_ui::core;

    PdfDocumentBuilder pdf;
    auto p0 = pdf.addPage();
    expect(static_cast<bool>(p0), "PDF addPage succeeds");
    expect(static_cast<bool>(pdf.drawFilledRect(0, LayoutRect{20, 20, 200, 40}, RenderColor{30, 80, 160, 255})),
           "PDF drawFilledRect succeeds");
    expect(static_cast<bool>(pdf.drawLine(0, LayoutPoint{20, 70}, LayoutPoint{220, 70}, 1.5, RenderColor{0, 0, 0, 255})),
           "PDF drawLine succeeds");
    expect(static_cast<bool>(pdf.drawText(0, LayoutPoint{24, 30}, 14.0, "GraphicsUI 1.0 (PDF)", RenderColor{255, 255, 255, 255})),
           "PDF drawText succeeds");

    // DisplayList -> PDF 변환 검증.
    auto tree = ComponentTree::create();
    expect(static_cast<bool>(tree), "ComponentTree created");
    if (tree) {
        ComponentSpec spec{};
        spec.type = 1;
        spec.key = 1;
        auto rev = tree.value()->commit(std::span<const ComponentSpec>(&spec, 1));
        auto snap = tree.value()->snapshot();
        expect(static_cast<bool>(rev) && static_cast<bool>(snap) && !snap.value().components.empty(),
               "Root component committed");
        if (rev && snap && !snap.value().components.empty()) {
            const ComponentHandle root = snap.value().components[0].handle;
            LayoutNode layout_node{};
            layout_node.component = root;
            layout_node.style.preferred_width = 320.0;
            layout_node.style.preferred_height = 200.0;
            auto measured = measureLayout(snap.value(), std::span<const LayoutNode>(&layout_node, 1));
            expect(static_cast<bool>(measured), "measureLayout succeeds");
            if (measured) {
                auto frame = arrangeLayout(measured.value());
                expect(static_cast<bool>(frame), "arrangeLayout succeeds");
                if (frame) {
                    DrawCommand draws[] = {
                        FillRect{LayoutRect{0, 0, 320, 200}, RenderColor{240, 244, 248, 255}},
                        DrawText{LayoutRect{12, 12, 200, 24}, 1, 14.0, "Exported Page", RenderColor{20, 20, 20, 255}},
                    };
                    RenderNode node{root, false, draws, {}};
                    auto dl = buildDisplayList(frame.value(), std::span<const RenderNode>(&node, 1));
                    expect(static_cast<bool>(dl), "DisplayList built");
                    if (dl) {
                        expect(static_cast<bool>(pdf.addDisplayListPage(dl.value())), "addDisplayListPage succeeds");
                    }
                }
            }
        }
    }

    auto bytes = pdf.finalize();
    expect(static_cast<bool>(bytes), "PDF finalize succeeds");
    if (bytes) {
        expect(static_cast<bool>(validatePdfBytes(bytes.value())), "Generated PDF 1.4 bytes pass validation");
    }
    const std::uint8_t corrupt[] = {'N', 'O', 'T', 'P', 'D', 'F'};
    expect(!validatePdfBytes(corrupt), "Corrupt bytes rejected by validatePdfBytes");
}

void testWebViewHost() {
    using namespace graphics_ui::core;

    auto backend = std::make_shared<MockWebViewBackend>();
    WebViewSecurityPolicy policy{};
    policy.allowed_schemes = {"https"};
    policy.allowed_hosts = {"docs.graphicsui.dev"};

    auto session_res = WebViewSession::create(backend, policy);
    expect(static_cast<bool>(session_res), "WebViewSession created");
    if (!session_res) return;
    auto& session = *session_res.value();

    // 보안 정책: javascript: / file: / 미허용 호스트 차단.
    expect(!session.navigate("javascript:alert(1)"), "javascript: scheme blocked");
    expect(!session.navigate("file:///C:/Windows/win.ini"), "file: scheme blocked");
    expect(!session.navigate("https://evil.example/"), "Unlisted host blocked");

    // 정상 네비게이션 및 히스토리 Back/Forward.
    expect(static_cast<bool>(session.navigate("https://docs.graphicsui.dev/start")), "First navigate succeeds");
    expect(static_cast<bool>(session.navigate("https://docs.graphicsui.dev/api")), "Second navigate succeeds");
    expect(session.canGoBack() && !session.canGoForward(), "History state after 2 navigations");
    expect(static_cast<bool>(session.goBack()) && session.currentUrl() == "https://docs.graphicsui.dev/start",
           "goBack restores previous URL");
    expect(session.canGoForward() && static_cast<bool>(session.goForward()) &&
               session.currentUrl() == "https://docs.graphicsui.dev/api",
           "goForward restores next URL");

    // 양방향 JS 브릿지 검증.
    std::string received_payload;
    expect(static_cast<bool>(session.setMessageHandler([&](const WebViewMessage& msg) {
               if (msg.channel == "theme") received_payload = msg.payload_json;
           })),
           "setMessageHandler succeeds");
    auto seq = session.postMessageToWeb("init", R"({"version":"1.0.0"})");
    expect(static_cast<bool>(seq) && backend->postedMessages().size() == 1, "postMessageToWeb delivered");
    expect(static_cast<bool>(session.dispatchMessageFromWeb("theme", R"({"mode":"dark"})")) &&
               received_payload == R"({"mode":"dark"})",
           "dispatchMessageFromWeb invokes handler");

    // 종료 후 stale_handle 거부.
    session.close();
    expect(session.isClosed(), "Session marked closed");
    auto after_close = session.navigate("https://docs.graphicsui.dev/start");
    expect(!after_close && after_close.error() == ErrorCode::stale_handle, "Closed session rejects navigate with stale_handle");
}

} // namespace

int main() {
    testComplexTextAndColorEmoji();
    testNativeFileDialogCore();
    testRichTextMarkdown();
    testCharts();
    testPdfExport();
    testWebViewHost();

    if (g_failures == 0) {
        std::cout << "core_desktop_extensions_contracts PASS (complex_text+emoji, file_dialog, markdown, charts, pdf_1_4, webview_host)\n";
        return 0;
    }
    std::cerr << "core_desktop_extensions_contracts FAILED (" << g_failures << " failures)\n";
    return 1;
}

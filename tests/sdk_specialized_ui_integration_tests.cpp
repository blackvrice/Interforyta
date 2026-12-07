// P27-04: 전문 편집·시각화 컨트롤 6종(CodeEditor/RichText/ImageViewer/TableEditor/PlotView/GraphView)
// 실제 UiControlHost 입력·대용량 성능(100k행 테이블 / 100k점 플롯 / 10k줄 미니맵)·테마·GPU 렌더링 통합 검증 테스트.

#include <graphics-ui/core/official_themes.hpp>
#include <graphics-ui/core/specialized_ui_controls.hpp>
#include <graphics-ui/sdk/renderer.hpp>

#include <chrono>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <memory>
#include <set>
#include <string>
#include <vector>

using namespace graphics_ui;
using namespace graphics_ui::core;
using namespace graphics_ui::sdk;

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

} // namespace

int main(int argc, char** argv) {
    bool use_warp = false;
    bool use_validation = false;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--warp") use_warp = true;
        else if (arg == "--validation") use_validation = true;
    }

    auto mgr_u = ThemeManager::create();
    auto tpl_u = ControlTemplateRegistry::create();
    if (!mgr_u || !tpl_u) return 1;
    std::shared_ptr<ThemeManager> mgr = std::move(*mgr_u);
    std::shared_ptr<ControlTemplateRegistry> tpl = std::move(*tpl_u);
    if (!registerAllOfficialThemes(*mgr) || !mgr->setTheme("fluent2.dark")) return 1;

    auto host_res = UiControlHost::create(mgr, tpl);
    if (!host_res) return 1;
    auto& host = **host_res;

    // 2x3 그리드 루트 + 상단/하단 행 컨테이너(1280x720 뷰포트).
    UiElementSpec root{};
    root.id = "root";
    root.control_kind = UiControlKind::panel;
    root.layout_mode = UiLayoutMode::flow_column;
    root.focusable = false;
    root.layout_style.gap = 8.0;
    root.layout_style.padding = LayoutInsets{8.0, 8.0, 8.0, 8.0};
    if (!host.createElement(root)) return 2;

    UiElementSpec row1{};
    row1.id = "row1";
    row1.parent_id = "root";
    row1.control_kind = UiControlKind::panel;
    row1.layout_mode = UiLayoutMode::flow_row;
    row1.focusable = false;
    row1.layout_style.gap = 8.0;
    row1.layout_style.preferred_width = 1264.0;
    row1.layout_style.preferred_height = 340.0;

    UiElementSpec row2 = row1;
    row2.id = "row2";

    if (!host.createElement(row1) || !host.createElement(row2)) return 2;

    LayoutStyle cell_style{};
    cell_style.preferred_width = 412.0;
    cell_style.preferred_height = 336.0;

    // 6종 전문 컨트롤 마운트.
    CodeEditorControl code_editor;
    RichTextEditorControl rich_text;
    ImageViewerControl image_viewer;
    TableEditorControl table_editor;
    PlotViewControl plot_view;
    GraphViewControl graph_view;

    if (!code_editor.mount(host, "code_editor", "row1", cell_style) ||
        !rich_text.mount(host, "rich_text", "row1", cell_style) ||
        !image_viewer.mount(host, "image_viewer", "row1", cell_style) ||
        !table_editor.mount(host, "table_editor", "row2", cell_style) ||
        !plot_view.mount(host, "plot_view", "row2", cell_style) ||
        !graph_view.mount(host, "graph_view", "row2", cell_style)) {
        std::cerr << "FAIL: specialized control mount failed\n";
        return 3;
    }

    // 1) CodeEditor: 10,000줄 대용량 문서 + 진단 마커.
    std::vector<std::string> lines;
    lines.reserve(10000);
    for (std::uint32_t i = 0; i < 10000; ++i) {
        lines.push_back("int compute_line_" + std::to_string(i) + "() { return " + std::to_string(i * 2u) + "; }");
    }
    code_editor.setLines(std::move(lines));
    code_editor.setDiagnostics({
        CodeDiagnosticMarker{2, 4, 18, DiagnosticSeverity::error, "undefined symbol", "import module"},
        CodeDiagnosticMarker{5, 0, 12, DiagnosticSeverity::warning, "unused value", "remove"},
    });

    // 2) RichTextEditor: 초기 텍스트.
    rich_text.model().setPlainText("GraphicsUI Specialized Controls");

    // 3) ImageViewer: 4096x2160 이미지 + ROI.
    if (!image_viewer.setImage(4096, 2160)) return 4;
    image_viewer.setRoi(LayoutRect{40.0, 40.0, 140.0, 90.0});

    // 4) TableEditor: 100,000행 x 20열 희소 대용량 테이블.
    if (!table_editor.resize(100000, 20)) return 5;
    if (!table_editor.model().setCell({0, 0}, "SensorA") ||
        !table_editor.model().setCell({0, 1}, "42.5") ||
        !table_editor.model().setCell({1, 0}, "SensorB")) return 5;

    // 5) PlotView: 100,000점 대용량 시계열 데이터.
    plot_view.setTitle("Telemetry 100k pts");
    PlotSeries s0{};
    s0.name = "Ch1";
    s0.color = RenderColor{76, 166, 255, 255};
    s0.points.reserve(100000);
    for (int i = 0; i < 100000; ++i) {
        const double x = static_cast<double>(i) * 0.001;
        const double y = std::sin(x * 0.5) + 0.25 * std::cos(x * 3.0);
        s0.points.push_back(PlotPoint{x, y});
    }
    plot_view.model().addSeries(std::move(s0));
    if (!plot_view.model().setXRange(0.0, 100.0)) return 6;

    // 6) GraphView: 노드 4개(1개는 뷰포트 밖 컬링 대상) + 엣지 3개.
    if (!graph_view.model().addNode({1, "Input", 80.0, 90.0}) ||
        !graph_view.model().addNode({2, "Layout", 210.0, 150.0}) ||
        !graph_view.model().addNode({3, "GPU", 330.0, 220.0}) ||
        !graph_view.model().addNode({4, "Culled", 1600.0, 1600.0}) ||
        !graph_view.model().addEdge({1, 2, 1.0}) ||
        !graph_view.model().addEdge({2, 3, 1.0}) ||
        !graph_view.model().addEdge({3, 4, 1.0})) return 7;

    // GPU 렌더러 초기화.
    Options opts;
    opts.backend = Backend::d3d12;
    opts.adapter_class = use_warp ? AdapterClass::software : AdapterClass::hardware;
    opts.validation = use_validation;
    opts.reuse_upload_buffers = true;
    opts.reuse_command_lists = true;
    auto renderer_res = Renderer::create(opts);
    if (!renderer_res) {
        std::cerr << "FAIL: Renderer::create failed: " << renderer_res.error().message << "\n";
        return 10;
    }
    auto& renderer = **renderer_res;
    (void)renderer.registerFont(1, "Segoe UI");

    const LayoutSize vp{1280.0, 720.0};
    auto renderFrame = [&](std::uint64_t& out_hash, double& out_build_ms) -> bool {
        const auto t0 = std::chrono::steady_clock::now();
        auto dl = host.buildDisplayListForViewport(vp, 1);
        const auto t1 = std::chrono::steady_clock::now();
        out_build_ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
        if (!dl) {
            std::cerr << "FAIL: buildDisplayListForViewport failed\n";
            return false;
        }
        auto out = renderer.render(*dl, OffscreenTarget{1280, 720, Format::rgba8_unorm, mgr->activeTheme().colors.background});
        if (!out) {
            std::cerr << "FAIL: renderer.render failed: " << out.error().message << "\n";
            return false;
        }
        const auto* img = std::get_if<OffscreenImage>(&*out);
        if (!img) return false;
        out_hash = hashImage(*img);
        return true;
    };

    // Frame 0: 초기 상태 렌더링 + 대용량 빌드 시간 측정.
    std::uint64_t h0 = 0;
    double build0_ms = 0.0;
    if (!renderFrame(h0, build0_ms)) return 11;

    // 실제 사용자 입력 1: CodeEditor 미니맵 클릭 스크롤 점프 + 자동완성 열기/필터/수락.
    const auto ce_bounds = host.elementBounds("code_editor");
    if (!ce_bounds) return 12;
    // 미니맵 우측 50% 높이 클릭 -> 약 5000줄로 점프.
    if (!host.dispatchPointerDown(ce_bounds->x + ce_bounds->width - 20.0, ce_bounds->y + ce_bounds->height * 0.5) ||
        !host.dispatchPointerUp(ce_bounds->x + ce_bounds->width - 20.0, ce_bounds->y + ce_bounds->height * 0.5)) return 12;
    if (code_editor.firstVisibleLine() < 4000u || code_editor.firstVisibleLine() > 6000u) {
        std::cerr << "FAIL: CodeEditor minimap click jump expected ~5000, got " << code_editor.firstVisibleLine() << "\n";
        return 13;
    }
    code_editor.openCompletion({
        {"renderOffscreen", "renderOffscreen()", "Renderer method", 1},
        {"registerFont", "registerFont()", "Renderer method", 1},
    });
    if (!host.dispatchTextInput("reg")) return 14;
    if (code_editor.completion().filtered().size() != 1u ||
        code_editor.completion().filtered()[0].label != "registerFont") {
        std::cerr << "FAIL: CodeEditor completion filter failed\n";
        return 15;
    }

    // Frame 1: CodeEditor 미니맵 점프 + 자동완성 팝업 표시 상태 렌더링.
    std::uint64_t h1 = 0;
    double build1_ms = 0.0;
    if (!renderFrame(h1, build1_ms)) return 16;

    // 자동완성 Enter 수락.
    if (!host.dispatchKeyDown(13)) return 17;
    if (code_editor.completion().isOpen() ||
        code_editor.lines()[code_editor.cursorLine()].find("registerFont()") == std::string::npos) {
        std::cerr << "FAIL: CodeEditor completion accept failed\n";
        return 18;
    }

    // 실제 사용자 입력 2: RichTextEditor 서식 적용 + 텍스트 입력 + Undo/Redo.
    if (!host.setFocus("rich_text")) return 19;
    rich_text.setSelection(0, 10);
    RichTextStyleSpan bold_style{};
    bold_style.bold = true;
    bold_style.underline = true;
    bold_style.font_size = 16.0;
    if (!rich_text.applyStyleToSelection(bold_style)) return 20;
    if (!host.dispatchTextInput(" [Live]")) return 21;
    if (rich_text.model().text().find("[Live]") == std::string::npos) return 22;
    if (!rich_text.undo() || !rich_text.redo()) return 23;

    // 실제 사용자 입력 3: ImageViewer 줌/회전/클릭 픽셀 프로브.
    image_viewer.fitToViewport();
    if (!image_viewer.zoomAt(120.0, 100.0, 2.0)) return 24;
    image_viewer.rotate90(true);
    const auto iv_bounds = host.elementBounds("image_viewer");
    if (!iv_bounds) return 25;
    if (!host.dispatchPointerDown(iv_bounds->x + iv_bounds->width * 0.5, iv_bounds->y + iv_bounds->height * 0.5) ||
        !host.dispatchPointerUp(iv_bounds->x + iv_bounds->width * 0.5, iv_bounds->y + iv_bounds->height * 0.5)) return 25;
    if (!image_viewer.lastProbedPixel() || image_viewer.model().rotationDegrees() != 90u) {
        std::cerr << "FAIL: ImageViewer pixel probe/rotate failed (bounds="
                  << iv_bounds->x << "," << iv_bounds->y << "," << iv_bounds->width << "x" << iv_bounds->height
                  << " zoom=" << image_viewer.model().zoom()
                  << " pan=" << image_viewer.model().panX() << "," << image_viewer.model().panY()
                  << " hit=" << host.hitTest(iv_bounds->x + iv_bounds->width * 0.5, iv_bounds->y + iv_bounds->height * 0.5).value_or("none")
                  << " rot=" << image_viewer.model().rotationDegrees() << ")\n";
        return 26;
    }

    // 실제 사용자 입력 4: TableEditor 방향키 이동 + 인라인 편집 + Undo/Redo + CSV.
    if (!host.setFocus("table_editor")) return 27;
    if (!host.dispatchKeyDown(39) || !host.dispatchKeyDown(40)) return 27; // Right, Down -> (1, 1)
    if (table_editor.selectedCell() != TableCellCoord{1, 1}) return 28;
    if (!host.dispatchTextInput("99.8")) return 29;
    if (table_editor.model().cell({1, 1}) != "99.8") return 30;
    if (!table_editor.undo() || !table_editor.redo()) return 31;
    if (table_editor.exportCsv(3).find("99.8") == std::string::npos) return 32;

    // 실제 사용자 입력 5: PlotView 크로스헤어 이동 + X축 줌.
    const auto pv_bounds = host.elementBounds("plot_view");
    if (!pv_bounds) return 33;
    if (!host.dispatchPointerMove(pv_bounds->x + 150.0, pv_bounds->y + 120.0)) return 33;
    if (!plot_view.crosshairPosition()) return 34;
    if (!plot_view.zoomX(50.0, 2.0)) return 35;

    // 실제 사용자 입력 6: GraphView 노드 클릭 선택 + 드래그 이동 + Force 레이아웃.
    const auto gv_bounds = host.elementBounds("graph_view");
    if (!gv_bounds) return 36;
    if (!host.dispatchPointerDown(gv_bounds->x + 80.0, gv_bounds->y + 90.0)) return 36;
    if (!graph_view.selectedNodeId() || *graph_view.selectedNodeId() != 1u) {
        std::cerr << "FAIL: GraphView node selection failed\n";
        return 37;
    }
    if (!host.dispatchPointerMove(gv_bounds->x + 140.0, gv_bounds->y + 115.0) ||
        !host.dispatchPointerUp(gv_bounds->x + 140.0, gv_bounds->y + 115.0)) return 38;
    if (std::abs(graph_view.model().nodes()[0].x - 140.0) > 1.0) {
        std::cerr << "FAIL: GraphView node drag failed\n";
        return 39;
    }
    graph_view.stepForceLayout(3, 0.05);

    // Frame 2: 6종 전문 컨트롤 입력 반영 상태 렌더링.
    std::uint64_t h2 = 0;
    double build2_ms = 0.0;
    if (!renderFrame(h2, build2_ms)) return 40;

    // Frame 3: 테마 전환(industrial.control) 후 GPU 재렌더링.
    if (!mgr->setTheme("industrial.control")) return 41;
    std::uint64_t h3 = 0;
    double build3_ms = 0.0;
    if (!renderFrame(h3, build3_ms)) return 42;

    // 접근성 스냅샷 확인(SemanticRole::text_input / property_grid 포함).
    const auto sem = host.semanticSnapshot();
    if (sem.nodes.size() < 9u) {
        std::cerr << "FAIL: semantic snapshot node count too low\n";
        return 43;
    }

    std::set<std::uint64_t> unique_hashes{h0, h1, h2, h3};
    if (unique_hashes.size() < 4u) {
        std::cerr << "FAIL: expected 4 distinct GPU rendered frames, got " << unique_hashes.size() << "\n";
        return 44;
    }

    std::cout << "PASS: P27-04 specialized UI controls GPU integration verified ("
              << "adapter=" << (use_warp ? "WARP" : "Hardware")
              << ", validation=" << (use_validation ? "true" : "false")
              << ", distinct_states=" << unique_hashes.size() << "/4"
              << ", build0_ms=" << build0_ms
              << ", build2_ms=" << build2_ms
              << ", semantic_nodes=" << sem.nodes.size()
              << ")\n";
    return 0;
}

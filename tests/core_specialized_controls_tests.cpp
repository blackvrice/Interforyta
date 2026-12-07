// P25-02: 전문 편집·시각화 확장 컨트롤(CodeEditor Minimap/Completion/Diagnostic, RichTextEditor,
// ImageViewer, TableEditor 100k행, PlotView 100k포인트 다운샘플링, GraphView) 계약 및 대용량 성능 테스트.

#include <graphics-ui/core/specialized_controls.hpp>

#include <chrono>
#include <cmath>
#include <iostream>
#include <vector>

using namespace graphics_ui::core;

namespace {

int g_failures = 0;

void expect(bool cond, const char* msg) {
    if (!cond) {
        std::cerr << "FAIL: " << msg << "\n";
        ++g_failures;
    }
}

} // namespace

int main() {
    // 1) CodeEditor Minimap (100,000행 대용량 문서) + Diagnostic + CompletionPopup.
    CodeEditorMinimapModel minimap;
    constexpr std::uint32_t kTotalLines = 100000;
    std::vector<std::uint8_t> densities(kTotalLines, 128);
    const std::vector<CodeDiagnosticMarker> diags = {
        {25000, 0, 10, DiagnosticSeverity::warning, "Unused variable", "Remove variable"},
        {25010, 4, 12, DiagnosticSeverity::error, "Syntax error", "Insert ';'"},
    };
    const auto t_mm0 = std::chrono::steady_clock::now();
    auto mm_frame = minimap.build(kTotalLines, 5000, 60, densities, diags, 400.0, 200);
    const auto t_mm1 = std::chrono::steady_clock::now();
    const double minimap_ms = std::chrono::duration<double, std::milli>(t_mm1 - t_mm0).count();
    expect(static_cast<bool>(mm_frame) && mm_frame->bands.size() == 200, "100k-line minimap built 200 bands");
    if (mm_frame) {
        // line 25000~25010 -> band 50 -> error가 warning보다 우선 병합되어야 한다.
        expect(mm_frame->bands[50].highest_severity == DiagnosticSeverity::error,
               "Minimap band keeps highest diagnostic severity");
        auto jumped = minimap.lineFromY(kTotalLines, 200.0, 400.0);
        expect(jumped && *jumped == 50000, "Minimap click jump maps to line 50000");
    }

    CompletionPopupModel completion;
    completion.open({
        {"renderFrame", "renderFrame()", "void", 1},
        {"renderMaterialPanels", "renderMaterialPanels()", "Result", 1},
        {"setTheme", "setTheme(\"\")", "Result", 1},
    });
    completion.setFilterPrefix("render");
    expect(completion.filtered().size() == 2, "Completion prefix filters to 2 items");
    completion.selectNext();
    auto picked = completion.acceptSelected();
    expect(picked && picked->label == "renderMaterialPanels" && !completion.isOpen(),
           "Completion acceptSelected returns second item and closes popup");

    // 2) RichTextEditorModel.
    RichTextEditorModel rtf;
    rtf.setPlainText("Hello GraphicsUI");
    expect(static_cast<bool>(rtf.applyStyle(6, 16, RichTextStyleSpan{6, 16, true, false, false, std::nullopt, 16.0})),
           "Apply bold style to GraphicsUI");
    expect(static_cast<bool>(rtf.insertText(0, "Hi! ")), "Insert prefix shifts style span");
    expect(rtf.spans().size() == 1 && rtf.spans()[0].start == 10 && rtf.spans()[0].end == 20,
           "RichText span shifted cleanly on insert");
    expect(rtf.undo() && rtf.text() == "Hello GraphicsUI" && rtf.spans()[0].start == 6, "RichText undo restores");
    expect(rtf.redo() && rtf.text() == "Hi! Hello GraphicsUI", "RichText redo reapplies");

    // 3) ImageViewerModel (고정점 줌 불변식, 회전, 픽셀 변환).
    ImageViewerModel viewer;
    expect(static_cast<bool>(viewer.setImageSize(1920, 1080)) && static_cast<bool>(viewer.setViewportSize(960, 540)),
           "ImageViewer sizes set");
    viewer.fitToViewport();
    expect(std::abs(viewer.zoom() - 0.5) < 1e-6, "fitToViewport scales 1920x1080 to 0.5 in 960x540");
    const auto before_px = viewer.viewportToImagePixel(480.0, 270.0);
    expect(static_cast<bool>(viewer.zoomAt(480.0, 270.0, 2.0)), "zoomAt 2x succeeds");
    const auto after_px = viewer.viewportToImagePixel(480.0, 270.0);
    expect(before_px && after_px &&
           std::abs(before_px->first - after_px->first) < 1e-6 &&
           std::abs(before_px->second - after_px->second) < 1e-6,
           "ImageViewer zoomAt preserves pivot pixel invariant");
    viewer.rotate90(true);
    expect(viewer.rotationDegrees() == 90, "ImageViewer 90 deg rotation");

    // 4) TableEditorModel (100,000행 × 20열 희소 저장 + 가상화 + Undo/Redo + CSV).
    TableEditorModel table;
    expect(static_cast<bool>(table.resize(100000, 20)), "100k x 20 sparse table created");
    expect(static_cast<bool>(table.setCell({0, 0}, "ID")) &&
           static_cast<bool>(table.setCell({0, 1}, "Score")) &&
           static_cast<bool>(table.setCell({99999, 19}, "LastCell")),
           "Sparse table cell writes succeed");
    expect(table.populatedCellCount() == 3, "Sparse storage keeps only 3 populated cells");
    expect(table.undo() && table.cell({99999, 19}).empty() && table.redo() && table.cell({99999, 19}) == "LastCell",
           "TableEditor undo/redo works");
    const auto [r0, r1] = table.visibleRowRange(24000.0, 480.0, 24.0);
    expect(r0 == 1000 && r1 == 1021, "TableEditor virtualized visible row range exact");
    expect(table.exportCsv(1).starts_with("ID,Score,"), "TableEditor CSV export valid");

    // 5) PlotViewModel (100,000포인트 Min-Max 다운샘플링 성능 및 피크 보존).
    PlotViewModel plot;
    PlotSeries series;
    series.name = "SensorA";
    series.points.reserve(100000);
    for (int i = 0; i < 100000; ++i) {
        const double x = static_cast<double>(i) * 0.001;
        double y = std::sin(x * 0.5);
        if (i == 50000) y = 99.5; // 급격한 스파이크 피크.
        series.points.push_back({x, y});
    }
    plot.addSeries(std::move(series));
    expect(static_cast<bool>(plot.setXRange(0.0, 100.0)), "PlotView X range set");
    const auto t_pl0 = std::chrono::steady_clock::now();
    auto down = plot.downsampleForViewport(0, 512);
    const auto t_pl1 = std::chrono::steady_clock::now();
    const double plot_ms = std::chrono::duration<double, std::milli>(t_pl1 - t_pl0).count();
    expect(static_cast<bool>(down) && down->size() <= 1024 && !down->empty(),
           "100k-point plot downsampled to <= 1024 points for 512px viewport");
    if (down) {
        bool spike_preserved = false;
        for (const auto& pt : *down) {
            if (pt.y > 99.0) spike_preserved = true;
        }
        expect(spike_preserved, "Min-Max bucket downsampling preserved 99.5 spike peak");
    }

    // 6) GraphViewModel (Force Layout, BFS 도달성, 뷰포트 컬링).
    GraphViewModel graph;
    expect(static_cast<bool>(graph.addNode({1, "Root", 0.0, 0.0})) &&
           static_cast<bool>(graph.addNode({2, "ChildA", 10.0, 0.0})) &&
           static_cast<bool>(graph.addNode({3, "ChildB", 20.0, 0.0})) &&
           static_cast<bool>(graph.addNode({4, "Isolated", 500.0, 500.0})),
           "GraphView nodes added");
    expect(static_cast<bool>(graph.addEdge({1, 2, 1.0})) &&
           static_cast<bool>(graph.addEdge({2, 3, 1.0})),
           "GraphView edges added");
    expect(!graph.addEdge({1, 999, 1.0}), "Dangling graph edge rejected");
    graph.stepForceLayout(5, 0.05);
    const auto reach = graph.reachableFrom(1);
    expect(reach.size() == 3, "BFS reachability found 3 connected nodes (excluded Isolated)");
    const auto vis = graph.visibleNodes(LayoutRect{-100.0, -100.0, 200.0, 200.0});
    expect(vis.size() == 3, "Viewport culling excluded Isolated node at (500,500)");

    if (g_failures == 0) {
        std::cout << "core_specialized_controls_contracts PASS "
                  << "(minimap_100k_ms=" << minimap_ms
                  << ", plot_100k_ms=" << plot_ms
                  << ", table_rows=100000, plot_downsampled=" << (down ? down->size() : 0) << ")\n";
        return 0;
    }
    std::cerr << "core_specialized_controls_contracts FAILED (" << g_failures << " failures)\n";
    return 1;
}

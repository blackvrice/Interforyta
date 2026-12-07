// 17. Data Visualization (PlotView 100k 포인트 다운샘플링 + GraphView Force Layout/BFS)
#include <graphics-ui/core/specialized_controls.hpp>
#include <cmath>
#include <iostream>

using namespace graphics_ui::core;

int main() {
    PlotViewModel plot;
    PlotSeries s;
    s.name = "Signal";
    s.points.reserve(10000);
    for (int i = 0; i < 10000; ++i) s.points.push_back({i * 0.01, std::sin(i * 0.05)});
    plot.addSeries(std::move(s));
    if (!plot.setXRange(0.0, 100.0)) return 1;
    auto pts = plot.downsampleForViewport(0, 256);
    if (!pts || pts->empty()) return 2;

    GraphViewModel g;
    if (!g.addNode({1, "A", 0, 0}) || !g.addNode({2, "B", 10, 0}) || !g.addEdge({1, 2, 1.0})) return 3;
    g.stepForceLayout(3, 0.05);
    if (g.reachableFrom(1).size() != 2) return 4;
    std::cout << "EX17_DATA_VISUALIZATION_PASS plot_pts=" << pts->size() << " graph_nodes=" << g.nodeCount() << "\n";
    return 0;
}

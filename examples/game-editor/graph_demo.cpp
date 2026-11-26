#include "node_graph.hpp"
#include "scene_view.hpp"
#include "project.hpp"

#include <chrono>
#include <iostream>

using namespace graphics_ui::example;
using namespace graphics_ui::example::game_editor;

int main() try {
    constexpr LayoutRect region{5, 7, 720, 400};
    NodeGraph graph;
    const auto select = docking::center(graph.visible(region).nodes.front().bounds);
    graph.press(region, select);
    graph.release(select);
    require(graph.selection() == GraphId{1} && graph.hit(region, select) == GraphId{1}, "Graph click lost its stable node ID");
    const auto initial = graph.offset();
    graph.press(region, select);
    graph.motion({select.x - 40, select.y - 60});
    graph.cancel();
    require(graph.offset() == initial && graph.selection() == GraphId{1}, "Canceled graph drag published a pan");
    graph.press(region, select);
    graph.release({select.x - 40, select.y - 60});
    require(graph.offset() == LayoutPoint{initial.x + 40, initial.y + 60} && graph.selection() == GraphId{1}, "Graph pan lost selection");
    graph.reset();
    graph.zoomAt(region, select, 1.5);
    require(graph.scale() == 1.5 && graph.hit(region, select) == GraphId{1}, "Zoom did not preserve its pointer anchor");
    graph.reset();

    constexpr std::size_t windows = 1024;
    const auto start = std::chrono::steady_clock::now();
    std::size_t max_visited{}, max_visible{};
    for (std::size_t index = 0; index < windows; ++index) {
        const auto x = static_cast<double>((index * 173) % 18000), y = static_cast<double>((index * 331) % 11000);
        graph.panTo({x, y});
        const auto frame = graph.visible(region);
        std::vector<GraphId> expected;
        std::vector<std::pair<GraphId, GraphId>> edges;
        const auto link = [&](GraphId from, GraphId to, double x0, double y0, double x1, double y1) {
            if (x1 >= x && x0 < x + region.width && y1 >= y && y0 < y + region.height) edges.emplace_back(from, to);
        };
        for (GraphId id = 1; id <= NodeGraph::node_count; ++id) {
            const auto row = (id - 1) / 100, col = (id - 1) % 100;
            const double left = col * 180., top = row * 110.;
            if (left < x + region.width && left + 132 > x && top < y + region.height && top + 64 > y) expected.push_back(id);
            if (col < 99) link(id, id + 1, left + 132, top + 32, left + 180, top + 32);
            if (row < 99) link(id, id + 100, left + 66, top + 64, left + 66, top + 110);
        }
        require(frame.nodes.size() == expected.size() && frame.edges.size() == edges.size(), "Graph window contains the wrong number of nodes or edges");
        for (std::size_t n = 0; n < expected.size(); ++n) require(frame.nodes[n].id == expected[n], "Graph window node ID differs");
        for (std::size_t e = 0; e < edges.size(); ++e) require(std::pair{frame.edges[e].from, frame.edges[e].to} == edges[e], "Graph viewport edge differs");
        max_visible = std::max(max_visible, frame.nodes.size());
        max_visited = std::max(max_visited, frame.visited_cells);
    }
    const auto ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    require(max_visited < 50 && graph.selection() == GraphId{1}, "Graph window scanned the full model or lost its selection");

    SceneCamera view{0, 0, 22};
    const std::array<SceneBox, 2> overlapping{{{7, {0,0,3}, 1, {}}, {8, {0,0,-2}, 1, {}}}};
    require(pick3D(overlapping, view, region, docking::center(region)) == EntityId{8}, "3D pick did not select the nearest object");
    const auto before = projectPixel(view, region, {3, 0, 0});
    view.orbit(.4, .3);
    view.dolly(.85);
    const auto after = projectPixel(view, region, {3, 0, 0});
    require(before && after && before != after && view.distance < 22, "Camera orbit/dolly did not change projection");
    auto document = makeScene();
    require(sceneBoxes(document).size() == 4 && document.setEnabled(stage, false).has_value() && sceneBoxes(document).size() == 2,
            "3D geometry did not respect inherited visibility");
    std::cout << "{\"game_graph_demo\":\"passed\",\"nodes\":" << NodeGraph::node_count << ",\"edges\":" << NodeGraph::edge_count
              << ",\"windows\":" << windows << ",\"max_visible\":" << max_visible << ",\"max_visited_cells\":" << max_visited
              << ",\"reference_matches\":true,\"camera_pick\":true,\"query_and_reference_ms\":" << ms << "}\n";
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}

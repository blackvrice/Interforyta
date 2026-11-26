#pragma once

#include <graphics-ui/core/layout.hpp>

#include <cstdint>
#include <optional>

namespace graphics_ui::example::game_editor {
using namespace core;

using GraphId = std::uint32_t;
struct GraphNode { GraphId id; LayoutRect bounds; };
struct GraphEdge { GraphId from, to; LayoutPoint start, end; };
struct GraphFrame {
    std::vector<GraphNode> nodes;
    std::vector<GraphEdge> edges;
    std::size_t visited_cells{};
};

// A stable, deterministic large graph fixture with grid-indexed nodes and explicit east/south links.
class NodeGraph {
public:
    static constexpr std::size_t columns = 100, rows = 100;
    static constexpr double step_x = 180, step_y = 110, node_width = 132, node_height = 64;
    static constexpr std::size_t node_count = columns * rows, edge_count = rows * (columns - 1) + columns * (rows - 1);

    [[nodiscard]] static LayoutRect nodeBounds(GraphId id);
    [[nodiscard]] GraphFrame visible(LayoutRect region) const;
    [[nodiscard]] std::optional<GraphId> hit(LayoutRect region, LayoutPoint point) const;
    [[nodiscard]] double scale() const { return zoom; }
    [[nodiscard]] LayoutPoint offset() const { return origin; }
    [[nodiscard]] std::optional<GraphId> selection() const { return selected; }

    void press(LayoutRect region, LayoutPoint point);
    void motion(LayoutPoint point);
    void release(LayoutPoint point);
    void cancel();
    void zoomAt(LayoutRect region, LayoutPoint point, double factor);
    void reset();
    void panTo(LayoutPoint world);

private:
    struct Gesture { LayoutRect region; LayoutPoint start, origin; std::optional<GraphId> hit; bool moved{}; };
    [[nodiscard]] LayoutPoint toLocal(LayoutRect region, LayoutPoint world) const;
    [[nodiscard]] LayoutPoint toWorld(LayoutRect region, LayoutPoint local) const;
    double zoom = 1.;
    LayoutPoint origin{-20, -20};
    std::optional<GraphId> selected;
    std::optional<Gesture> gesture;
};
} // namespace graphics_ui::example::game_editor

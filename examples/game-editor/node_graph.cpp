#include "node_graph.hpp"
#include "../docking/workspace.hpp"

#include <algorithm>
#include <cmath>

namespace graphics_ui::example::game_editor {
namespace {
bool overlaps(LayoutRect a, LayoutRect b) {
    return a.x < b.x + b.width && b.x < a.x + a.width && a.y < b.y + b.height && b.y < a.y + a.height;
}
}

LayoutRect NodeGraph::nodeBounds(GraphId id) {
    require(id > 0 && id <= node_count, "Graph node is outside the fixture");
    return {static_cast<double>((id - 1) % columns) * step_x, static_cast<double>((id - 1) / columns) * step_y, node_width, node_height};
}

LayoutPoint NodeGraph::toLocal(LayoutRect region, LayoutPoint world) const {
    return {region.x + (world.x - origin.x) * zoom, region.y + (world.y - origin.y) * zoom};
}

LayoutPoint NodeGraph::toWorld(LayoutRect region, LayoutPoint local) const {
    return {origin.x + (local.x - region.x) / zoom, origin.y + (local.y - region.y) / zoom};
}

GraphFrame NodeGraph::visible(LayoutRect region) const {
    GraphFrame frame;
    if (region.width <= 0 || region.height <= 0) return frame;
    const LayoutRect world{origin.x, origin.y, region.width / zoom, region.height / zoom};
    // Edges can cross the viewport from the immediately preceding cell.
    const auto start_col = static_cast<int>(std::clamp(std::floor(world.x / step_x) - 1., 0., static_cast<double>(columns)));
    const auto end_col = static_cast<int>(std::clamp(std::ceil((world.x + world.width) / step_x), 0., static_cast<double>(columns)));
    const auto start_row = static_cast<int>(std::clamp(std::floor(world.y / step_y) - 1., 0., static_cast<double>(rows)));
    const auto end_row = static_cast<int>(std::clamp(std::ceil((world.y + world.height) / step_y), 0., static_cast<double>(rows)));
    const auto append = [&](GraphId from, GraphId to, LayoutPoint start, LayoutPoint end) {
        if (std::max(start.x, end.x) < world.x || std::min(start.x, end.x) >= world.x + world.width ||
            std::max(start.y, end.y) < world.y || std::min(start.y, end.y) >= world.y + world.height) return;
        frame.edges.push_back({from, to, toLocal(region, start), toLocal(region, end)});
    };
    for (int row = start_row; row < end_row; ++row) {
        for (int col = start_col; col < end_col; ++col) {
            ++frame.visited_cells;
            const auto id = static_cast<GraphId>(row * static_cast<int>(columns) + col + 1);
            const auto box = nodeBounds(id);
            if (overlaps(box, world)) {
                const auto at = toLocal(region, {box.x, box.y});
                frame.nodes.push_back({id, {at.x, at.y, box.width * zoom, box.height * zoom}});
            }
            if (col + 1 < static_cast<int>(columns))
                append(id, id + 1, {box.x + node_width, box.y + node_height / 2}, {box.x + step_x, box.y + node_height / 2});
            if (row + 1 < static_cast<int>(rows))
                append(id, id + static_cast<GraphId>(columns), {box.x + node_width / 2, box.y + node_height}, {box.x + node_width / 2, box.y + step_y});
        }
    }
    return frame;
}

std::optional<GraphId> NodeGraph::hit(LayoutRect region, LayoutPoint point) const {
    if (!docking::contains(region, point)) return {};
    const auto world = toWorld(region, point);
    if (world.x < 0 || world.y < 0 || world.x >= step_x * columns || world.y >= step_y * rows) return {};
    const auto col = static_cast<GraphId>(world.x / step_x), row = static_cast<GraphId>(world.y / step_y);
    const auto id = row * static_cast<GraphId>(columns) + col + 1;
    return docking::contains(nodeBounds(id), world) ? std::optional{id} : std::nullopt;
}

void NodeGraph::panTo(LayoutPoint world) {
    if (!std::isfinite(world.x) || !std::isfinite(world.y)) return;
    origin = {std::clamp(world.x, -step_x * 2, step_x * columns), std::clamp(world.y, -step_y * 2, step_y * rows)};
}

void NodeGraph::press(LayoutRect region, LayoutPoint point) {
    gesture = Gesture{region, point, origin, hit(region, point)};
}

void NodeGraph::motion(LayoutPoint point) {
    if (!gesture) return;
    const auto dx = point.x - gesture->start.x, dy = point.y - gesture->start.y;
    gesture->moved = gesture->moved || std::hypot(dx, dy) >= 5;
    if (gesture->moved) panTo({gesture->origin.x - dx / zoom, gesture->origin.y - dy / zoom});
}

void NodeGraph::release(LayoutPoint point) {
    if (!gesture) return;
    motion(point);
    if (!gesture->moved && docking::contains(gesture->region, point)) selected = gesture->hit;
    gesture.reset();
}

void NodeGraph::cancel() {
    if (gesture) origin = gesture->origin;
    gesture.reset();
}

void NodeGraph::zoomAt(LayoutRect region, LayoutPoint point, double factor) {
    if (gesture || !std::isfinite(factor) || factor <= 0 || !docking::contains(region, point)) return;
    const auto anchor = toWorld(region, point);
    zoom = std::clamp(zoom * factor, .15, 3.);
    panTo({anchor.x - (point.x - region.x) / zoom, anchor.y - (point.y - region.y) / zoom});
}

void NodeGraph::reset() {
    cancel();
    zoom = 1.;
    origin = {-20, -20};
}
} // namespace graphics_ui::example::game_editor

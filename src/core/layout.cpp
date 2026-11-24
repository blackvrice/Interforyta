#include <graphics-ui/core/layout.hpp>

#include "layout_geometry.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <new>
#include <stdexcept>
#include <unordered_map>

namespace graphics_ui::core::detail {
namespace {
constexpr auto no_index = std::numeric_limits<std::size_t>::max();
constexpr auto unbounded = std::numeric_limits<double>::infinity();

bool nonnegative(double value) noexcept { return std::isfinite(value) && value >= 0; }

bool valid(const LayoutLimits& limits) noexcept {
    return nonnegative(limits.minimum) &&
        (!limits.maximum || (nonnegative(*limits.maximum) && *limits.maximum >= limits.minimum));
}

bool valid(const LayoutConstraints& limits) noexcept { return valid(limits.width) && valid(limits.height); }

bool valid(const LayoutStyle& style) noexcept {
    return style.kind >= LayoutKind::leaf && style.kind <= LayoutKind::grid && valid(style.limits) &&
        (!style.preferred_width || nonnegative(*style.preferred_width)) &&
        (!style.preferred_height || nonnegative(*style.preferred_height)) &&
        nonnegative(style.padding.left) && nonnegative(style.padding.top) &&
        nonnegative(style.padding.right) && nonnegative(style.padding.bottom) && nonnegative(style.gap) &&
        (style.kind != LayoutKind::grid || style.grid_columns != 0);
}

LayoutLimits intersectLimits(const LayoutLimits& offered, const LayoutLimits& local, std::optional<double> preferred) noexcept {
    // The parent offer wins when its range and the local range are disjoint.
    const auto upper = std::max(offered.minimum, std::min(offered.maximum.value_or(unbounded), local.maximum.value_or(unbounded)));
    const auto lower = std::min(upper, std::max(offered.minimum, local.minimum));
    if (preferred) {
        const auto exact = std::clamp(*preferred, lower, upper);
        return {exact, exact};
    }
    return {lower, std::isfinite(upper) ? std::optional{upper} : std::nullopt};
}

LayoutLimits contentLimit(const LayoutLimits& box, double padding) noexcept {
    if (!box.maximum) return {};
    return {0, std::max(0.0, *box.maximum - padding)};
}

double fit(double natural, const LayoutLimits& limits) noexcept {
    return std::clamp(natural, limits.minimum, limits.maximum.value_or(unbounded));
}

Result<LayoutSize> intrinsicSize(const LayoutNode& node, const LayoutConstraints& offer) {
    if (!node.intrinsic) return LayoutSize{};
    try {
        const auto size = node.intrinsic(offer);
        if (!size) return std::unexpected(size.error());
        if (!nonnegative(size->width) || !nonnegative(size->height)) return std::unexpected(ErrorCode::invalid_argument);
        return *size;
    } catch (const std::bad_alloc&) {
        return std::unexpected(ErrorCode::out_of_memory);
    } catch (...) {
        return std::unexpected(ErrorCode::evaluation_failed);
    }
}
} // namespace

struct LayoutPass {
    struct WorkNode {
        std::size_t parent = no_index;
        std::size_t output = no_index;
        std::size_t last_child = no_index;
        const LayoutNode* descriptor{};
        LayoutConstraints box;
        LayoutConstraints content;
        LayoutSize padding;
        double grid_gaps{};
    };

    static LayoutSize measureGrid(std::vector<LayoutMeasurement::Node>& nodes, LayoutMeasurement::Node& grid,
                                  const WorkNode& work) {
        if (grid.first_child == no_index) return {};
        const auto columns = work.descriptor->style.grid_columns;
        const auto inner_minimum = std::max(0.0, work.box.width.minimum - work.padding.width);
        double track_width = std::max(0.0, inner_minimum - work.grid_gaps) / columns;
        for (auto index = grid.first_child; index != no_index; index = nodes[index].next_sibling)
            track_width = std::max(track_width, nodes[index].size.width);

        std::uint32_t column{};
        double row_top{}, row_height{};
        for (auto index = grid.first_child; index != no_index; index = nodes[index].next_sibling) {
            auto& child = nodes[index];
            child.grid_offset = {column * track_width + column * grid.gap, row_top};
            row_height = std::max(row_height, child.size.height);
            if (++column == columns && child.next_sibling != no_index) {
                row_top += row_height + grid.gap;
                column = 0;
                row_height = 0;
            }
        }
        return {columns * track_width + work.grid_gaps, row_top + row_height};
    }

    static Result<LayoutSize> measureLeaf(const WorkNode& work, const ComponentInfo& component, LayoutCache* cache,
                                         std::vector<LayoutCache::IntrinsicEntry>& next) {
        const auto& descriptor = *work.descriptor;
        if (!cache || !descriptor.intrinsic || !descriptor.intrinsic_revision)
            return intrinsicSize(descriptor, work.content);

        const auto generation = component.handle.generation();
        const auto saved = std::ranges::lower_bound(cache->entries_, generation, {},
            [](const auto& entry) { return entry.component.generation(); });
        if (saved != cache->entries_.end() && saved->component == component.handle &&
            saved->visibility_revision == component.visibility_revision &&
            saved->revision == *descriptor.intrinsic_revision && saved->offer == work.content) {
            next.push_back(*saved);
            return saved->size;
        }
        auto size = intrinsicSize(descriptor, work.content);
        if (size)
            next.push_back({component.handle, component.visibility_revision, *descriptor.intrinsic_revision, work.content, *size});
        return size;
    }

    static Result<LayoutMeasurement> measure(const ComponentSnapshot& tree, std::span<const LayoutNode> descriptors,
                                             const LayoutConstraints& viewport, LayoutCache* cache = nullptr) {
        if (!valid(viewport) || tree.components.size() != descriptors.size())
            return std::unexpected(ErrorCode::invalid_argument);
        LayoutMeasurement result;
        result.tree_revision_ = tree.revision;
        if (descriptors.empty()) {
            if (cache) cache->entries_.clear();
            return result;
        }

        const auto& components = tree.components;
        const auto owner = components.front().handle.owner_;
        std::unordered_map<std::uint64_t, std::size_t> indices;
        indices.reserve(components.size());
        std::vector<WorkNode> work(components.size());
        std::size_t visible_count{};
        for (std::size_t index = 0; index < components.size(); ++index) {
            const auto& component = components[index];
            const auto generation = component.handle.generation();
            if (owner == 0 || component.handle.owner_ != owner || generation == 0 ||
                component.parent.has_value() != (index != 0) || !indices.emplace(generation, index).second)
                return std::unexpected(ErrorCode::invalid_argument);
            bool effective = component.visible;
            if (component.parent) {
                const auto parent = indices.find(component.parent->generation());
                if (parent == indices.end() || parent->second >= index || components[parent->second].handle != *component.parent)
                    return std::unexpected(ErrorCode::invalid_argument);
                work[index].parent = parent->second;
                effective = effective && components[parent->second].effectively_visible;
            }
            if (component.effectively_visible != effective) return std::unexpected(ErrorCode::invalid_argument);
            if (effective) ++visible_count;
        }
        for (const auto& descriptor : descriptors) {
            const auto found = indices.find(descriptor.component.generation());
            if (found == indices.end() || components[found->second].handle != descriptor.component)
                return std::unexpected(ErrorCode::stale_handle);
            auto& node = work[found->second];
            const auto& style = descriptor.style;
            if (node.descriptor || !valid(style) ||
                (style.kind != LayoutKind::leaf && (descriptor.intrinsic || descriptor.intrinsic_revision)))
                return std::unexpected(ErrorCode::invalid_argument);
            node.descriptor = &descriptor;
            node.padding = {style.padding.left + style.padding.right, style.padding.top + style.padding.bottom};
            if (!std::isfinite(node.padding.width) || !std::isfinite(node.padding.height))
                return std::unexpected(ErrorCode::limit_exceeded);
        }

        // Grid cells divide the available width before leaves evaluate width-dependent content.
        result.nodes_.reserve(visible_count);
        for (std::size_t index = 0; index < components.size(); ++index) {
            auto& node = work[index];
            auto* parent = node.parent == no_index ? nullptr : &work[node.parent];
            if (parent && parent->descriptor->style.kind == LayoutKind::leaf) return std::unexpected(ErrorCode::invalid_argument);
            if (!components[index].effectively_visible) continue;
            const auto& style = node.descriptor->style;
            auto offer = parent ? parent->content : viewport;
            if (parent && parent->descriptor->style.kind == LayoutKind::grid && offer.width.maximum)
                offer.width.maximum = std::max(0.0, *offer.width.maximum - parent->grid_gaps) /
                    parent->descriptor->style.grid_columns;
            node.box = {intersectLimits(offer.width, style.limits.width, style.preferred_width),
                        intersectLimits(offer.height, style.limits.height, style.preferred_height)};
            node.content = {contentLimit(node.box.width, node.padding.width), contentLimit(node.box.height, node.padding.height)};
            if (style.kind == LayoutKind::grid) {
                node.grid_gaps = style.gap * (style.grid_columns - 1);
                if (!std::isfinite(node.grid_gaps)) return std::unexpected(ErrorCode::limit_exceeded);
            }
            node.output = result.nodes_.size();
            result.nodes_.push_back({components[index].handle, parent ? parent->output : no_index, no_index, no_index,
                                     style.kind, style.padding, style.gap, {}, {}, {}});
            if (parent) {
                if (parent->last_child == no_index) result.nodes_[parent->output].first_child = node.output;
                else result.nodes_[parent->last_child].next_sibling = node.output;
                parent->last_child = node.output;
            }
        }

        // Every child's size is available before its parent is measured. Sum siblings in
        // the same order as arrangement so positions and reported extents agree.
        std::vector<LayoutCache::IntrinsicEntry> next;
        if (cache) next.reserve(std::min(cache->entries_.size(), visible_count));
        for (std::size_t work_index = work.size(); work_index-- > 0;) {
            const auto& work_node = work[work_index];
            if (work_node.output == no_index) continue;
            auto& node = result.nodes_[work_node.output];
            LayoutSize content;
            if (node.kind == LayoutKind::leaf) {
                const auto size = measureLeaf(work_node, components[work_index], cache, next);
                if (!size) return std::unexpected(size.error());
                content = *size;
            } else if (node.kind == LayoutKind::grid) {
                content = measureGrid(result.nodes_, node, work_node);
            } else {
                const bool row = node.kind == LayoutKind::row;
                double major{}, cross{};
                for (auto index = node.first_child; index != no_index; index = result.nodes_[index].next_sibling) {
                    const auto& child = result.nodes_[index];
                    major += row ? child.size.width : child.size.height;
                    if (child.next_sibling != no_index) major += node.gap;
                    cross = std::max(cross, row ? child.size.height : child.size.width);
                }
                content = row ? LayoutSize{major, cross} : LayoutSize{cross, major};
            }
            node.natural = {(node.padding.left + content.width) + node.padding.right,
                            (node.padding.top + content.height) + node.padding.bottom};
            if (!std::isfinite(node.natural.width) || !std::isfinite(node.natural.height))
                return std::unexpected(ErrorCode::limit_exceeded);
            node.size = {fit(node.natural.width, work_node.box.width), fit(node.natural.height, work_node.box.height)};
        }
        if (cache) {
            std::ranges::sort(next, {}, [](const auto& entry) { return entry.component.generation(); });
            cache->entries_.swap(next);
        }
        return result;
    }

    static Result<LayoutFrame> arrange(const LayoutMeasurement& measurement, LayoutPoint origin) {
        if (!std::isfinite(origin.x) || !std::isfinite(origin.y)) return std::unexpected(ErrorCode::invalid_argument);
        LayoutFrame frame;
        frame.tree_revision_ = measurement.tree_revision_;
        const auto& nodes = measurement.nodes_;
        if (nodes.empty()) return frame;

        struct Placed { std::size_t box_index{}; double cursor{}; };
        std::vector<Placed> placed(nodes.size());
        std::vector<LayoutPoint> offsets;
        offsets.reserve(nodes.size());
        frame.boxes_.reserve(nodes.size());
        for (std::size_t index = 0; index != no_index;) {
            const auto& node = nodes[index];
            LayoutPoint offset;
            LayoutPoint position = origin;
            std::optional<std::size_t> parent_index;
            if (node.parent != no_index) {
                const auto& parent = nodes[node.parent];
                auto& parent_placement = placed[node.parent];
                parent_index = parent_placement.box_index;
                offset = {parent.padding.left, parent.padding.top};
                if (parent.kind == LayoutKind::grid) {
                    offset.x += node.grid_offset.x;
                    offset.y += node.grid_offset.y;
                } else {
                    const bool row = parent.kind == LayoutKind::row;
                    (row ? offset.x : offset.y) += parent_placement.cursor;
                    if (node.next_sibling != no_index) {
                        parent_placement.cursor += row ? node.size.width : node.size.height;
                        parent_placement.cursor += parent.gap;
                    }
                }
                const auto& parent_rect = frame.boxes_[*parent_index].bounds;
                position = {parent_rect.x + offset.x, parent_rect.y + offset.y};
            }
            const LayoutRect bounds{position.x, position.y, node.size.width, node.size.height};
            if (!validRect(bounds))
                return std::unexpected(ErrorCode::limit_exceeded);
            const auto hit = parent_index ? intersectRects(frame.boxes_[*parent_index].hit_bounds, bounds) : bounds;
            placed[index].box_index = frame.boxes_.size();
            frame.boxes_.push_back({node.component, parent_index, bounds,
                                    {std::max(0.0, node.natural.width - node.size.width),
                                     std::max(0.0, node.natural.height - node.size.height)}, hit});
            offsets.push_back(offset);

            // Parent-first depth-first paint order, with the original sibling order.
            if (node.first_child != no_index) index = node.first_child;
            else {
                while (index != no_index && nodes[index].next_sibling == no_index) index = nodes[index].parent;
                if (index != no_index) index = nodes[index].next_sibling;
            }
        }

        for (std::size_t index = frame.boxes_.size(); index-- > 0;) {
            const auto& box = frame.boxes_[index];
            const LayoutSize extent{box.bounds.width + box.overflow.width, box.bounds.height + box.overflow.height};
            if (!std::isfinite(box.bounds.x + extent.width) || !std::isfinite(box.bounds.y + extent.height))
                return std::unexpected(ErrorCode::limit_exceeded);
            if (!box.parent_index) continue;
            auto& parent = frame.boxes_[*box.parent_index];
            parent.overflow.width = std::max(parent.overflow.width, (offsets[index].x + extent.width) - parent.bounds.width);
            parent.overflow.height = std::max(parent.overflow.height, (offsets[index].y + extent.height) - parent.bounds.height);
        }
        return frame;
    }
};
} // namespace graphics_ui::core::detail

namespace graphics_ui::core {

std::optional<ComponentHandle> LayoutFrame::hitTest(LayoutPoint point) const noexcept {
    if (!std::isfinite(point.x) || !std::isfinite(point.y)) return std::nullopt;
    for (auto box = boxes_.rbegin(); box != boxes_.rend(); ++box) {
        const auto& hit = box->hit_bounds;
        if (point.x >= hit.x && point.y >= hit.y && point.x < hit.x + hit.width && point.y < hit.y + hit.height)
            return box->component;
    }
    return std::nullopt;
}

Result<LayoutMeasurement> measureLayout(const ComponentSnapshot& tree, std::span<const LayoutNode> nodes,
                                        LayoutConstraints viewport) {
    try {
        return detail::LayoutPass::measure(tree, nodes, viewport);
    } catch (const std::bad_alloc&) {
        return std::unexpected(ErrorCode::out_of_memory);
    } catch (const std::length_error&) {
        return std::unexpected(ErrorCode::limit_exceeded);
    }
}

Result<LayoutFrame> arrangeLayout(const LayoutMeasurement& measurement, LayoutPoint origin) {
    try {
        return detail::LayoutPass::arrange(measurement, origin);
    } catch (const std::bad_alloc&) {
        return std::unexpected(ErrorCode::out_of_memory);
    } catch (const std::length_error&) {
        return std::unexpected(ErrorCode::limit_exceeded);
    }
}

Result<LayoutMeasurement> LayoutCache::measure(const ComponentSnapshot& tree, std::span<const LayoutNode> nodes,
                                               LayoutConstraints viewport) {
    if (measuring_) return std::unexpected(ErrorCode::busy);
    measuring_ = true;
    struct Reset {
        bool& measuring;
        ~Reset() { measuring = false; }
    } reset{measuring_};
    try {
        return detail::LayoutPass::measure(tree, nodes, viewport, this);
    } catch (const std::bad_alloc&) {
        return std::unexpected(ErrorCode::out_of_memory);
    } catch (const std::length_error&) {
        return std::unexpected(ErrorCode::limit_exceeded);
    }
}

} // namespace graphics_ui::core

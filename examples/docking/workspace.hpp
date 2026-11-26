#pragma once

#include "../headless/example.hpp"

#include <graphics-ui/core/docking.hpp>

#include <algorithm>
#include <array>
#include <cmath>

namespace graphics_ui::example::docking {

inline constexpr DockPaneId scene = 1, viewport = 2, inspector = 3, console = 4;
inline constexpr std::array panes{scene, viewport, inspector, console};
inline constexpr std::array labels{L"Scene", L"Viewport", L"Inspector", L"Console"};

inline bool contains(LayoutRect bounds, LayoutPoint point) {
    return point.x >= bounds.x && point.y >= bounds.y &&
        point.x < bounds.x + bounds.width && point.y < bounds.y + bounds.height;
}

inline LayoutPoint center(LayoutRect bounds) {
    return {bounds.x + bounds.width / 2, bounds.y + bounds.height / 2};
}

class Workspace {
public:
    explicit Workspace(LayoutSize viewport_size = {760, 480}) : Workspace(panes, viewport_size) {
        dock(scene, viewport, DockSide::left);
        dock(inspector, viewport, DockSide::right);
        resizeDivider(0, .24);
        resizeDivider(1, .72);
        select(viewport);
    }

    Workspace(std::span<const DockPaneId> catalog, LayoutSize viewport_size)
        : port(viewport_size), model(checked(DockLayout::create(catalog), "create Dock workspace")) {
        update();
    }

    void dock(DockPaneId pane, DockPaneId target, DockSide side) {
        checked(model->dock(pane, target, side), "split or tab Dock pane");
        update();
    }

    void resizeDivider(std::size_t index, double fraction) {
        checked(model->resize(frame.dividers.at(index).key, fraction), "resize Dock divider");
        update();
    }

    void update() { frame = checked(model->arrange(port), "arrange Dock workspace"); }

    void resizeViewport(LayoutSize size) {
        cancel();
        port = size;
        update();
    }

    void select(DockPaneId pane) {
        checked(model->select(pane), "focus Dock pane");
        update();
    }

    bool press(LayoutPoint point, DockPaneId detached = 0) {
        if (gesture) return false;
        if (detached) {
            select(detached);
            gesture = Gesture{point, point, detached, {}};
            return true;
        }
        for (const auto& divider : frame.dividers) {
            if (contains(divider.bounds, point)) {
                gesture = Gesture{point, point, 0, divider};
                return true;
            }
        }
        for (const auto& tab : frame.tabs) {
            if (contains(tab.bounds, point)) {
                const auto pane = tab.pane;
                select(pane);
                gesture = Gesture{point, point, pane, {}};
                return true;
            }
        }
        for (const auto& group : frame.groups) {
            if (contains(group.content, point)) {
                select(group.active);
                return false;
            }
        }
        return false;
    }

    void motion(LayoutPoint point) {
        if (!gesture) return;
        gesture->point = point;
        gesture->moved = gesture->moved || std::hypot(point.x - gesture->start.x, point.y - gesture->start.y) >= 5;
    }

    void cancel() { gesture.reset(); }
    bool active() const { return gesture.has_value(); }

    void release(LayoutPoint point, DockFloatingBounds detached) {
        if (!gesture) return;
        motion(point);
        const auto previous = *gesture;
        cancel();
        if (!previous.moved) return;
        if (previous.divider) {
            const auto split = *previous.divider;
            if (split.key.revision == frame.revision)
                checked(model->resize(split.key, measureFraction(previous)), "resize Dock divider");
        } else if (const auto destination = target(point, previous.pane)) {
            checked(model->dock(previous.pane, destination->pane, destination->side), "move Dock pane");
        } else if (!contains({0, 0, port.width, port.height}, point)) {
            checked(model->undock(previous.pane, detached), "float Dock pane");
        }
        update();
    }

    std::optional<LayoutRect> guide() const {
        if (!gesture || !gesture->moved) return {};
        if (const auto split = gesture->divider) {
            auto marker = split->bounds;
            const auto fraction = measureFraction(*gesture);
            if (split->axis == DockAxis::horizontal) marker.x = split->track.x + (split->track.width - marker.width) * fraction;
            else marker.y = split->track.y + (split->track.height - marker.height) * fraction;
            return marker;
        }
        if (auto destination = target(gesture->point, gesture->pane)) return destination->bounds;
        return {};
    }

    void nextTab(bool backwards) {
        if (frame.tabs.empty()) return;
        const auto found = std::ranges::find(frame.tabs, frame.focused, &DockTabBox::pane);
        const auto count = frame.tabs.size();
        const auto index = found == frame.tabs.end() ? (backwards ? count - 1 : 0) :
            (static_cast<std::size_t>(found - frame.tabs.begin()) + (backwards ? count - 1 : 1)) % count;
        select(frame.tabs[index].pane);
    }

    void redock(DockPaneId pane) {
        const auto target_pane = frame.groups.empty() ? 0 : frame.groups.front().active;
        checked(model->dock(pane, target_pane, DockSide::tab_after), "redock pane");
        update();
    }

    void moveFloating(DockPaneId pane, DockFloatingBounds bounds) {
        checked(model->moveFloating(pane, bounds), "persist floating window bounds");
        update();
    }

    std::vector<std::byte> save() const { return checked(model->save(), "serialize Dock layout"); }

    Result<void> restore(std::span<const std::byte> bytes) {
        if (auto restored = model->restore(bytes); !restored) return restored;
        cancel();
        update();
        return {};
    }

    DockFrame frame;
    LayoutSize port;

private:
    struct Gesture {
        LayoutPoint start, point;
        DockPaneId pane;
        std::optional<DockDividerBox> divider;
        bool moved{};
    };
    struct Drop { DockPaneId pane; DockSide side; LayoutRect bounds; };

    std::unique_ptr<DockLayout> model;
    std::optional<Gesture> gesture;

    static double measureFraction(const Gesture& value) {
        const auto split = *value.divider;
        const auto horizontal = split.axis == DockAxis::horizontal;
        const auto track = horizontal ? split.track.width - split.bounds.width : split.track.height - split.bounds.height;
        if (track <= 0) return split.fraction;
        const auto start = horizontal ? split.bounds.x - split.track.x : split.bounds.y - split.track.y;
        const auto delta = horizontal ? value.point.x - value.start.x : value.point.y - value.start.y;
        return std::clamp((start + delta) / track, .0001, .9999);
    }

    std::optional<Drop> target(LayoutPoint point, DockPaneId moving) const {
        if (!contains({0, 0, port.width, port.height}, point)) return {};
        if (frame.tabs.empty()) return Drop{0, DockSide::tab_after, {0, 0, port.width, port.height}};
        for (const auto& tab : frame.tabs) {
            if (!contains(tab.bounds, point)) continue;
            if (tab.pane == moving) return {};
            const bool before = point.x < center(tab.bounds).x;
            auto marker = tab.bounds;
            marker.width = std::min(marker.width, 3.0);
            if (!before) marker.x += tab.bounds.width - marker.width;
            return Drop{tab.pane, before ? DockSide::tab_before : DockSide::tab_after, marker};
        }
        for (const auto& group : frame.groups) {
            auto area = group.content;
            if (!contains(area, point)) continue;
            const auto member = std::ranges::find_if(frame.tabs, [&](const auto& tab) {
                return tab.group_active == group.active && tab.pane != moving;
            });
            if (member == frame.tabs.end()) return {};
            const auto x = (point.x - area.x) / area.width, y = (point.y - area.y) / area.height;
            const auto edge = std::min({x, 1 - x, y, 1 - y});
            if (edge > .22) return Drop{member->pane, DockSide::tab_after, area};
            if (edge == x || edge == 1 - x) {
                area.width *= .5;
                if (edge != x) area.x += area.width;
                return Drop{member->pane, edge == x ? DockSide::left : DockSide::right, area};
            }
            area.height *= .5;
            if (edge != y) area.y += area.height;
            return Drop{member->pane, edge == y ? DockSide::top : DockSide::bottom, area};
        }
        return {};
    }
};

} // namespace graphics_ui::example::docking

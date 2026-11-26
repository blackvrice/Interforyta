#include "workspace.hpp"

#include <iostream>

using namespace graphics_ui::example;
using namespace graphics_ui::example::docking;

int main() try {
    Workspace workspace;
    const auto tab = [&](DockPaneId pane) {
        const auto found = std::ranges::find(workspace.frame.tabs, pane, &DockTabBox::pane);
        require(found != workspace.frame.tabs.end(), "Missing demo tab");
        return found->bounds;
    };
    const auto drag = [&](LayoutPoint at, LayoutPoint to, DockFloatingBounds bounds = {}) {
        require(workspace.press(at), "No drag start");
        workspace.motion(to);
        workspace.release(to, bounds);
    };
    const auto grip = center(workspace.frame.dividers.front().bounds);
    const auto baseline = workspace.save();
    require(workspace.press(grip), "No divider hit");
    workspace.motion({grip.x + 80, grip.y});
    require(workspace.guide().has_value(), "Resize guide missing");
    workspace.cancel();
    require(workspace.save() == baseline, "Canceled split committed a new ratio");
    drag(grip, {grip.x + 80, grip.y});
    require(workspace.frame.dividers.front().fraction > .3, "Split did not resize");

    auto order = center(tab(viewport));
    order.x -= 6;
    drag(center(tab(console)), order);
    require(workspace.frame.focused == console && tab(console).x < tab(viewport).x, "Tab order or focus differs");
    const auto scene_group = std::ranges::find(workspace.frame.groups, scene, &DockGroupBox::active)->content;
    drag(center(tab(console)), {center(scene_group).x, scene_group.y + scene_group.height - 4});
    require(std::ranges::any_of(workspace.frame.dividers, [](const auto& divider) {
        return divider.axis == DockAxis::vertical;
    }), "Edge docking did not create a vertical split");
    const DockFloatingBounds detached{-40, 28, 320, 210};
    drag(center(tab(console)), {-80, 100}, detached);
    require(workspace.frame.floating == std::vector<DockFloatingPane>{{console, detached}} &&
        workspace.frame.focused == console, "Undock did not publish placement or focus");

    const auto saved = workspace.save();
    Workspace reloaded;
    checked(reloaded.restore(saved), "restore a fresh Dock workspace");
    require(reloaded.save() == saved && reloaded.frame.focused == console && reloaded.frame.floating == workspace.frame.floating,
            "Layout archive did not round trip");
    reloaded.redock(console);
    require(reloaded.frame.floating.empty() && reloaded.frame.focused == console, "Redock did not publish focus");
    reloaded.nextTab(false);
    require(reloaded.frame.focused != console, "Keyboard tab traversal did not focus a different pane");

    std::cout << "{\"dock_demo\":\"passed\",\"panes\":4,\"drag_cancel\":true,\"vertical_split\":true,"
                 "\"keyboard_focus\":true,\"serialized_bytes\":" << saved.size() << "}\n";
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}

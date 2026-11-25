#pragma once

#include "settings.hpp"

#include <graphics-ui/core/inspection.hpp>

namespace graphics_ui::example {

inline std::string_view inspectedName(ComponentKey component) noexcept {
    switch (static_cast<Control>(component)) {
    case Control::root: return "Settings";
    case Control::title: return "Title";
    case Control::row: return "Row";
    case Control::volume: return "Volume";
    case Control::notifications: return "Notifications";
    case Control::language: return "Language";
    case Control::username: return "Name";
    case Control::dark: return "Dark theme";
    case Control::save: return "Save";
    case Control::status: return "Status";
    }
    return "Component";
}

inline void writeSettingsInspection(std::ostream& out, const ComponentInspector& inspector) {
    out << "Tree revision " << inspector.treeRevision() << '\n';
    for (const auto& node : inspector.components()) {
        const auto& component = node.component;
        out << (inspector.selection() == component.handle ? '>' : ' ') << ' '
            << std::string(node.depth * 2, ' ') << '[' << component.handle.generation() << "] " << inspectedName(component.key);
        if (!component.effectively_visible) out << " (hidden)";
        out << '\n';
    }
    const auto selected = inspector.selection();
    if (!selected) { out << "Selection none\n"; return; }
    const auto& node = *inspector.find(*selected);
    const auto& component = node.component;
    out << "Selection " << inspectedName(component.key) << " [" << component.handle.generation() << "]\n"
        << "Type " << component.type << "  Key " << component.key << "  Parent ";
    if (component.parent) out << component.parent->generation();
    else out << "none";
    out << "\nVisible " << std::boolalpha << component.visible << "  Effective " << component.effectively_visible << '\n';
    if (!node.layout_index) { out << "Layout unavailable\n"; return; }
    const auto& box = inspector.layout()->boxes()[*node.layout_index];
    rect(out << "Bounds ", box.bounds) << '\n';
    rect(out << "Hit area ", box.hit_bounds) << '\n';
    out << "Overflow " << box.overflow.width << " x " << box.overflow.height << '\n';
}

} // namespace graphics_ui::example

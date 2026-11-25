#pragma once

#include "binding_inspection.hpp"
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

inline std::string_view cacheDecisionName(LayoutCacheDecision decision) noexcept {
    switch (decision) {
    case LayoutCacheDecision::uncached: return "uncached";
    case LayoutCacheDecision::cold: return "cold";
    case LayoutCacheDecision::visibility_changed: return "visibility changed";
    case LayoutCacheDecision::revision_changed: return "intrinsic revision changed";
    case LayoutCacheDecision::offer_changed: return "content offer changed";
    case LayoutCacheDecision::hit: return "hit";
    case LayoutCacheDecision::same_pass: return "same-pass reuse";
    }
    return {};
}

inline void writeLimits(std::ostream& out, std::string_view label, const LayoutConstraints& limits) {
    const auto axis = [&](const LayoutLimits& range) {
        out << '[' << range.minimum << ',';
        if (range.maximum) out << *range.maximum;
        else out << "unbounded";
        out << ']';
    };
    out << label << ' ';
    axis(limits.width);
    out << " x ";
    axis(limits.height);
    out << '\n';
}

inline void writeLayoutDiagnosis(std::ostream& out, const LayoutDiagnostics& trace, ComponentHandle target) {
    const auto node = std::ranges::find(trace.nodes, target, &LayoutNodeDiagnostic::component);
    if (node == trace.nodes.end()) return;
    writeLimits(out, "Local limits", node->style.limits);
    const auto preferred = [&](std::optional<double> size) {
        if (size) out << *size;
        else out << "auto";
    };
    out << "Preferred ";
    preferred(node->style.preferred_width);
    out << " x ";
    preferred(node->style.preferred_height);
    out << '\n';
    writeLimits(out, "Parent offer", node->parent_offer);
    writeLimits(out, "Box limits", node->box_limits);
    writeLimits(out, "Content offer", node->content_offer);
    const auto& padding = node->style.padding;
    out << "Padding (L,T,R,B) " << padding.left << ',' << padding.top << ',' << padding.right << ',' << padding.bottom
        << "  Gap " << node->style.gap << '\n';
    out << "Natural " << node->natural.width << " x " << node->natural.height << "  Measured " << node->measured.width << " x " << node->measured.height << '\n';
    const auto disjoint = [](const LayoutLimits& parent, const LayoutLimits& local) {
        return (parent.maximum && local.minimum > *parent.maximum) || (local.maximum && *local.maximum < parent.minimum);
    };
    if (disjoint(node->parent_offer.width, node->style.limits.width)) out << "Parent offer overrides local width limits\n";
    if (disjoint(node->parent_offer.height, node->style.limits.height)) out << "Parent offer overrides local height limits\n";
    for (const auto& entry : trace.intrinsic)
        if (entry.component == target) out << "Intrinsic cache " << cacheDecisionName(entry.decision) << '\n';
}

inline void writeSettingsInspection(std::ostream& out, const ComponentInspector& inspector, const Settings& settings) {
    out << "Tree revision " << inspector.treeRevision() << '\n';
    const auto& trace = settings.layoutDiagnostics();
    const bool traced = trace && trace->tree_revision == inspector.treeRevision() && !trace->failure;
    if (traced) {
        const bool rebuilt = settings.lastLayoutUpdate().rebuild();
        const auto update = settings.lastLayoutRebuild();
        if (!rebuilt) out << "Layout reused\n";
        out << (rebuilt ? "Layout rebuilt" : "Last rebuild");
        if (update.initial) out << " [initial]";
        if (update.capture_requested) out << " [capture]";
        if (update.viewport) out << " [viewport]";
        if (update.tree) out << " [tree]";
        if (update.style) out << " [style]";
        if (update.popup) out << " [language popup]";
        out << '\n';
    }
    for (const auto& node : inspector.components()) {
        const auto& component = node.component;
        out << (inspector.selection() == component.handle ? '>' : ' ') << ' '
            << std::string(node.depth * 2, ' ') << '[' << component.handle.generation() << "] " << inspectedName(component.key);
        if (!component.effectively_visible) out << " (hidden)";
        out << '\n';
    }
    const auto selected = inspector.selection();
    const auto save = std::ranges::find_if(inspector.components(), [](const auto& node) { return node.component.key == key(Control::save); });
    const auto showBinding = [&] {
        const auto eligibility = settings.saveEligibilityField();
        const std::array names{BindingFieldName{settings.nameField(), "username"}, BindingFieldName{eligibility, "can_save"}};
        std::optional<ComponentHandle> expected;
        if (save != inspector.components().end()) expected = save->component.handle;
        writeBindingPath(out, checked(settings.state().inspectBindings(), "inspect Settings bindings"), eligibility, names, "Save", expected);
        out << "Save eligibility " << std::boolalpha << std::get<bool>(checked(settings.state().read(eligibility), "read Save eligibility")) << '\n';
    };
    if (!selected) { out << "Selection none\n"; showBinding(); return; }
    const auto& node = *inspector.find(*selected);
    const auto& component = node.component;
    out << "Selection " << inspectedName(component.key) << " [" << component.handle.generation() << "]\n"
        << "Type " << component.type << "  Key " << component.key << "  Parent ";
    if (component.parent) out << component.parent->generation();
    else out << "none";
    out << "\nVisible " << std::boolalpha << component.visible << "  Effective " << component.effectively_visible << '\n';
    if (node.layout_index) {
        const auto& box = inspector.layout()->boxes()[*node.layout_index];
        rect(out << "Bounds ", box.bounds) << '\n';
        rect(out << "Hit area ", box.hit_bounds) << '\n';
        out << "Overflow " << box.overflow.width << " x " << box.overflow.height << '\n';
        if (traced) writeLayoutDiagnosis(out, *trace, *selected);
    } else out << "Layout unavailable\n";
    if (component.key == key(Control::save) || component.key == key(Control::username)) showBinding();
}

} // namespace graphics_ui::example

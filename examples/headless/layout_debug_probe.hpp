#pragma once

#include "settings_inspection.hpp"

namespace graphics_ui::example {

inline void layoutDebugProbe(std::ostream& out) {
    auto tree = checked(ComponentTree::create(), "create diagnostic fixture");
    std::array<ComponentSpec, 2> specs{{{std::nullopt, 1, 0}, {0, 2, 1}}};
    checked(tree->commit(specs), "mount diagnostic fixture");
    auto snapshot = checked(tree->snapshot(), "read diagnostic fixture");
    const auto root = snapshot.components[0].handle, leaf = snapshot.components[1].handle;
    std::array descriptors{box(root, LayoutKind::column, 80, 60), box(leaf, LayoutKind::leaf, 120, 16)};
    auto& child = descriptors[1];
    child.style.limits.width.minimum = 120;
    child.intrinsic_revision = 0;
    unsigned calls{};
    child.intrinsic = [&](const LayoutConstraints&) -> Result<LayoutSize> { ++calls; return LayoutSize{120, 16}; };
    LayoutCache cache;
    LayoutDiagnostics trace;

    const auto measure = [&](std::string_view step, LayoutCacheDecision expected, unsigned expected_calls) {
        const auto measured = checked(cache.measure(snapshot, descriptors, {}, trace), "measure diagnostic fixture");
        require(!trace.failure && trace.tree_revision == snapshot.revision && trace.nodes.size() == 2 &&
            trace.intrinsic.size() == 1 && trace.intrinsic.front().component == leaf && trace.intrinsic.front().decision == expected &&
            calls == expected_calls, "Layout cache trace disagrees with real intrinsic calls");
        out << "\n" << step << "\n";
        writeLayoutDiagnosis(out, trace, leaf);
        return checked(arrangeLayout(measured), "arrange diagnostic fixture");
    };

    const auto first = measure("Parent bounds conflict with the child minimum", LayoutCacheDecision::cold, 1);
    require(trace.nodes[1].parent_offer.width == LayoutLimits{0, 80} && trace.nodes[1].style.limits.width.minimum == 120 &&
        trace.nodes[1].box_limits.width == LayoutLimits{80, 80} && trace.nodes[1].natural.width == 120 &&
        trace.nodes[1].measured.width == 80 && first.boxes()[1].overflow.width == 40, "Layout trace did not explain the constrained child");
    out << "Arranged overflow " << first.boxes()[1].overflow.width << " x " << first.boxes()[1].overflow.height << '\n';
    measure("Repeat with the same inputs", LayoutCacheDecision::hit, 1);
    descriptors[0].style.preferred_width = 64;
    measure("Narrow the parent", LayoutCacheDecision::offer_changed, 2);
    ++*child.intrinsic_revision;
    measure("Change the intrinsic revision", LayoutCacheDecision::revision_changed, 3);

    child.style.limits.width.maximum = 40;
    require(cache.measure(snapshot, descriptors, {}, trace) == std::unexpected(ErrorCode::invalid_argument) && trace.failure &&
        trace.failure->reason == LayoutFailureReason::invalid_style && trace.failure->component == leaf &&
        trace.nodes.empty() && trace.intrinsic.empty() && calls == 3, "Invalid style did not identify the responsible component");
    out << "\nRejected invalid style on generation " << trace.failure->component->generation() << '\n';
    child.style.limits.width.maximum.reset();
    measure("Repair the invalid constraint", LayoutCacheDecision::hit, 3);

    specs[1].visible = false;
    checked(tree->commit(specs), "hide cached leaf");
    specs[1].visible = true;
    checked(tree->commit(specs), "show cached leaf");
    snapshot = checked(tree->snapshot(), "read updated visibility");
    require(snapshot.components[1].handle == leaf, "Visibility probe replaced the component generation");
    measure("Hide and show the leaf", LayoutCacheDecision::visibility_changed, 4);
    require(cache.measure(snapshot, descriptors, {{90, 80}, {}}, trace) == std::unexpected(ErrorCode::invalid_argument) &&
        trace.failure && trace.failure->reason == LayoutFailureReason::invalid_viewport && !trace.failure->component,
        "Invalid viewport was reported as a component error");

    descriptors[0].style.kind = LayoutKind::flex_row;
    descriptors[0].style.preferred_width = 180;
    child.style.preferred_width.reset();
    child.style.flex_grow = 1;
    const auto plain = checked(arrangeLayout(checked(measureLayout(snapshot, descriptors), "measure untraced Flex")), "arrange untraced Flex");
    const auto traced = checked(arrangeLayout(checked(measureLayout(snapshot, descriptors, {}, trace), "measure traced Flex")), "arrange traced Flex");
    require(std::ranges::equal(plain.boxes(), traced.boxes()) && trace.nodes[1].parent_offer.width == LayoutLimits{180, 180} &&
        trace.nodes[1].box_limits.width == LayoutLimits{180, 180} && trace.nodes[1].measured.width == 180 && trace.intrinsic.size() == 2 &&
        !trace.intrinsic[0].content_offer.width.maximum && trace.intrinsic[1].content_offer.width.maximum == 180,
        "Flex trace published a speculative offer or changed geometry");
    out << "\nFlex final allocation\n";
    writeLayoutDiagnosis(out, trace, leaf);
}

} // namespace graphics_ui::example

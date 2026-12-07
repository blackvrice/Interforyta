#include <graphics-ui/core/layout.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <new>
#include <stdexcept>

namespace {
using namespace graphics_ui::core;

void check(bool condition, const char* reason) {
    if (!condition) throw std::runtime_error(reason);
}

LayoutNode container(ComponentHandle handle, LayoutKind kind, LayoutInsets padding = {}, double gap = 0) {
    LayoutStyle style;
    style.kind = kind;
    style.padding = padding;
    style.gap = gap;
    return {handle, style, {}};
}

LayoutNode leaf(ComponentHandle handle, LayoutSize size) {
    return {handle, {}, [size](const LayoutConstraints&) -> Result<LayoutSize> { return size; }};
}

void nestedGeometryAndHitOrder() {
    auto tree = ComponentTree::create().value();
    const std::array<ComponentSpec, 7> specs{{
        {std::nullopt, 1, 0}, {0, 2, 1}, {0, 3, 2}, {1, 3, 3}, {1, 3, 4}, {1, 2, 5, false}, {5, 3, 6},
    }};
    check(tree->commit(specs) == 1, "Nested fixture could not mount");
    const auto snapshot = tree->snapshot().value();
    const auto root = snapshot.components[0].handle;
    const auto group = snapshot.components[1].handle;
    const auto sibling = snapshot.components[2].handle;
    const auto first = snapshot.components[3].handle;
    const auto second = snapshot.components[4].handle;
    unsigned calls{};
    auto first_spec = leaf(first, {10, 5});
    first_spec.intrinsic = [&](const LayoutConstraints& offer) -> Result<LayoutSize> {
        ++calls;
        if (offer.width.maximum || offer.height.maximum) return std::unexpected(ErrorCode::invalid_argument);
        return LayoutSize{10, 5};
    };
    const std::array descriptors{
        leaf(second, {6, 4}), container(root, LayoutKind::row, {2, 3, 4, 5}, 4),
        container(snapshot.components[5].handle, LayoutKind::column), leaf(sibling, {8, 9}),
        container(group, LayoutKind::column, {1, 2, 1, 2}, 2), first_spec,
        LayoutNode{snapshot.components[6].handle, {}, [](const LayoutConstraints&) -> Result<LayoutSize> {
            throw std::runtime_error("Hidden descendant was measured");
        }},
    };
    const auto measured = measureLayout(snapshot, descriptors).value();
    check(measured.treeRevision() == 1 && measured.size() == LayoutSize{30, 23} && calls == 1,
          "Measure mixed axes or measured a visible leaf more than once");
    const auto arranged = arrangeLayout(measured, {10, -5.5}).value();
    const std::array<LayoutBox, 5> expected{{
        {root, std::nullopt, {10, -5.5, 30, 23}, {}, {10, -5.5, 30, 23}},
        {group, 0, {12, -2.5, 12, 15}, {}, {12, -2.5, 12, 15}},
        {first, 1, {13, -.5, 10, 5}, {}, {13, -.5, 10, 5}},
        {second, 1, {13, 6.5, 6, 4}, {}, {13, 6.5, 6, 4}},
        {sibling, 0, {28, -2.5, 8, 9}, {}, {28, -2.5, 8, 9}},
    }};
    check(arranged.treeRevision() == 1 && std::ranges::equal(arranged.boxes(), expected),
          "Exact bounds, depth-first order, parent indices or clipped bounds differed");
    check(arranged.hitTest({13, -.5}) == first && arranged.hitTest({13, 4.5}) == group &&
          arranged.hitTest({29, 0}) == sibling && !arranged.hitTest({40, 0}), "Half-open hit testing used the wrong target");

    const auto translated = arrangeLayout(measured, {8, 2.5}).value();
    check(calls == 1 && translated.boxes()[2].bounds == LayoutRect{11, 7.5, 10, 5},
          "Changing the origin reran intrinsic measurement or changed size");
    auto shuffled = descriptors;
    std::ranges::reverse(shuffled);
    const auto again = arrangeLayout(measureLayout(snapshot, shuffled).value(), {10, -5.5}).value();
    check(calls == 2 && std::ranges::equal(again.boxes(), arranged.boxes()), "Descriptor order changed repeated layout output");
}

void resizeConstraintsAndOverflow() {
    auto tree = ComponentTree::create().value();
    const std::array<ComponentSpec, 3> specs{{{std::nullopt, 1, 1}, {0, 2, 2}, {0, 2, 3}}};
    check(tree->commit(specs) == 1, "Resize fixture could not mount");
    const auto snapshot = tree->snapshot().value();
    auto root = container(snapshot.components[0].handle, LayoutKind::column, {1, 2, 1, 1}, 1);
    root.style.limits.width.maximum = 10;
    LayoutConstraints last_offer;
    LayoutNode text{snapshot.components[1].handle, {}, [&](const LayoutConstraints& offer) -> Result<LayoutSize> {
        last_offer = offer;
        return LayoutSize{22, offer.width.maximum.value_or(0) >= 18 ? 6.0 : 12.0};
    }};
    text.style.padding = {2, 0, 2, 0};
    text.style.limits.width.minimum = 5;
    auto fixed = leaf(snapshot.components[2].handle, {2, 2});
    fixed.style.limits.width = {30, 50};
    fixed.style.preferred_width = 40;
    fixed.style.preferred_height = 9;
    const std::array layout{root, text, fixed};
    const auto wide = measureLayout(snapshot, layout, {{24, 24}, {14, 14}}).value();
    const auto wide_frame = arrangeLayout(wide).value();
    check(last_offer == LayoutConstraints{{0, 18}, {0, 11}} && wide.size() == LayoutSize{24, 14},
          "Viewport, padding and local constraint precedence were wrong");
    const auto wide_boxes = wide_frame.boxes();
    check(wide_boxes[0].overflow == LayoutSize{3, 5} && wide_boxes[1].bounds == LayoutRect{1, 2, 22, 6} &&
          wide_boxes[1].overflow == LayoutSize{4, 0} && wide_boxes[2].bounds == LayoutRect{1, 9, 22, 9} &&
          wide_boxes[2].hit_bounds == LayoutRect{1, 9, 22, 5}, "Overflow or ancestor clipping differed from expected geometry");
    check(wide_frame.hitTest({2, 13.75}) == fixed.component && !wide_frame.hitTest({2, 14}) &&
          wide_frame.hitTest({23.5, 4}) == root.component && !wide_frame.hitTest({24, 4}), "Clipped child remained an input hit");

    const auto narrow = measureLayout(snapshot, layout, {{12, 12}, {14, 14}}).value();
    const auto narrow_frame = arrangeLayout(narrow).value();
    check(last_offer == LayoutConstraints{{0, 6}, {0, 11}} && narrow.size() == LayoutSize{12, 14} &&
          narrow_frame.boxes()[1].bounds == LayoutRect{1, 2, 10, 11} &&
          narrow_frame.boxes()[1].overflow == LayoutSize{16, 1} && !narrow_frame.hitTest({2, 14}),
          "Width-dependent content did not remeasure or clamp on resize");
    const auto empty_offer = measureLayout(snapshot, layout, {{0, 0}, {0, 0}}).value();
    const auto empty_frame = arrangeLayout(empty_offer).value();
    check(empty_offer.size() == LayoutSize{} && !empty_frame.hitTest({0, 0}), "Zero-size viewport accepted a hit");
}

void gridLayoutAndResize() {
    auto tree = ComponentTree::create().value();
    const std::array<ComponentSpec, 6> specs{{
        {std::nullopt, 1, 1}, {0, 2, 2}, {0, 3, 3, false}, {0, 3, 4}, {0, 3, 5}, {1, 3, 6},
    }};
    check(tree->commit(specs) == 1, "Grid fixture could not mount");
    const auto snapshot = tree->snapshot().value();
    const auto& mounted = snapshot.components;
    auto grid = container(mounted[0].handle, LayoutKind::grid, {2, 3, 2, 1}, 4);
    grid.style.grid_columns = 2;
    auto side = leaf(mounted[3].handle, {10, 7});
    side.style.limits.width.minimum = 12;
    const auto hidden = LayoutNode{mounted[2].handle, {}, [](const LayoutConstraints&) -> Result<LayoutSize> {
        return std::unexpected(ErrorCode::evaluation_failed);
    }};
    LayoutLimits text_offer;
    const auto text = LayoutNode{mounted[5].handle, {}, [&](const LayoutConstraints& offer) -> Result<LayoutSize> {
        text_offer = offer.width;
        return LayoutSize{50, *offer.width.maximum >= 32 ? 10.0 : 18.0};
    }};
    std::array descriptors{grid, container(mounted[1].handle, LayoutKind::column, {1, 2, 1, 1}),
                           hidden, side, leaf(mounted[4].handle, {9, 20}), text};
    const auto wide = arrangeLayout(measureLayout(snapshot, descriptors, {{80, 80}, {0, 30}}).value()).value();
    const std::array<LayoutBox, 5> expected{{
        {mounted[0].handle, std::nullopt, {0, 0, 80, 30}, {0, 11}, {0, 0, 80, 30}},
        {mounted[1].handle, 0, {2, 3, 36, 13}, {15, 0}, {2, 3, 36, 13}},
        {mounted[5].handle, 1, {3, 5, 34, 10}, {16, 0}, {3, 5, 34, 10}},
        {mounted[3].handle, 0, {42, 3, 12, 7}, {}, {42, 3, 12, 7}},
        {mounted[4].handle, 0, {2, 20, 9, 20}, {}, {2, 20, 9, 10}},
    }};
    check(text_offer == LayoutLimits{0, 34} && std::ranges::equal(wide.boxes(), expected),
          "Grid sizing, nested offers, ordering or overflow differed from the reference");
    check(wide.hitTest({44, 5}) == mounted[3].handle && wide.hitTest({3, 29}) == mounted[4].handle &&
          !wide.hitTest({3, 30}), "Grid used an unclipped or incorrectly ordered hit region");

    const auto narrow = arrangeLayout(measureLayout(snapshot, descriptors, {{48, 48}, {0, 30}}).value()).value();
    check(text_offer == LayoutLimits{0, 18} && narrow.boxes()[0].overflow == LayoutSize{5, 19} &&
          narrow.boxes()[2].bounds == LayoutRect{3, 5, 18, 18} &&
          narrow.boxes()[3].bounds == LayoutRect{26, 3, 12, 7} &&
          narrow.boxes()[4].hit_bounds == LayoutRect{2, 28, 9, 2},
          "A narrower grid failed to reflow text or move the next track and row");
    descriptors[0].style.grid_columns = 0;
    check(measureLayout(snapshot, descriptors) == std::unexpected(ErrorCode::invalid_argument),
          "A grid accepted zero columns");
    descriptors[0].style.grid_columns = 3;
    descriptors[0].style.gap = std::numeric_limits<double>::max();
    check(measureLayout(snapshot, descriptors) == std::unexpected(ErrorCode::limit_exceeded),
          "A grid accepted unrepresentable spacing");
}

void incrementalIntrinsicMeasurement() {
    auto tree = ComponentTree::create().value();
    std::array<ComponentSpec, 4> specs{{{std::nullopt, 1, 1}, {0, 2, 2}, {0, 2, 3}, {0, 2, 4}}};
    check(tree->commit(specs) == 1, "Cache fixture could not mount");
    auto snapshot = tree->snapshot().value();
    auto makeDescriptors = [&] {
        return std::array{container(snapshot.components[0].handle, LayoutKind::column),
                          leaf(snapshot.components[1].handle, {}), leaf(snapshot.components[2].handle, {}),
                          leaf(snapshot.components[3].handle, {})};
    };
    auto descriptors = makeDescriptors();
    LayoutCache cache;
    std::array<unsigned, 3> calls{};
    bool reject_first{};
    bool reentered{};
    bool probe_recursion{};
    double second_height = 5;
    descriptors[1].intrinsic_revision = 0;
    descriptors[1].intrinsic = [&](const LayoutConstraints& offer) -> Result<LayoutSize> {
        ++calls[0];
        if (reject_first) return std::unexpected(ErrorCode::evaluation_failed);
        return LayoutSize{40, offer.width.maximum.value_or(80) >= 70 ? 6.0 : 12.0};
    };
    descriptors[2].style.preferred_width = 12;
    descriptors[2].intrinsic_revision = 0;
    descriptors[2].intrinsic = [&](const LayoutConstraints&) -> Result<LayoutSize> {
        ++calls[1];
        if (probe_recursion) reentered = cache.measure(snapshot, descriptors) == std::unexpected(ErrorCode::busy);
        return LayoutSize{8, second_height};
    };
    descriptors[3].intrinsic = [&](const LayoutConstraints&) -> Result<LayoutSize> {
        ++calls[2];
        return LayoutSize{2, 2};
    };
    const LayoutConstraints wide{{0, 80}, {}};
    const LayoutConstraints narrow{{0, 60}, {}};
    const auto assertFrame = [&](LayoutConstraints limits, std::array<unsigned, 3> expected_calls) {
        probe_recursion = true;
        const auto incremental = arrangeLayout(cache.measure(snapshot, descriptors, limits).value()).value();
        probe_recursion = false;
        check(calls == expected_calls, "Unexpected intrinsic callback invalidation");
        const auto full = arrangeLayout(measureLayout(snapshot, descriptors, limits).value()).value();
        check(incremental.treeRevision() == full.treeRevision() && std::ranges::equal(incremental.boxes(), full.boxes()),
              "Incremental layout did not match full measurement");
        calls = expected_calls;
    };
    assertFrame(wide, {1, 1, 1});
    assertFrame(wide, {1, 1, 2});
    second_height = 9;
    descriptors[2].intrinsic_revision = 1;
    assertFrame(wide, {1, 2, 3});
    assertFrame(narrow, {2, 2, 4});

    descriptors[1].intrinsic_revision = 1;
    descriptors[2].intrinsic_revision = 2;
    reject_first = true;
    reentered = false;
    probe_recursion = true;
    check(cache.measure(snapshot, descriptors, narrow) == std::unexpected(ErrorCode::evaluation_failed) && reentered &&
          calls == std::array{3u, 3u, 5u}, "Cache failure or same-cache recursion changed the contract");
    probe_recursion = false;
    reject_first = false;
    descriptors[1].intrinsic_revision = 0;
    descriptors[2].intrinsic_revision = 1;
    assertFrame(narrow, {3, 3, 6});

    specs[2].visible = false;
    check(tree->commit(specs) == 2, "Cache fixture could not hide the child");
    snapshot = tree->snapshot().value();
    assertFrame(narrow, {3, 3, 7});
    specs[2].visible = true;
    check(tree->commit(specs) == 3, "Cache fixture could not show the child");
    snapshot = tree->snapshot().value();
    assertFrame(narrow, {3, 4, 8});

    auto other = ComponentTree::create().value();
    check(other->commit(specs) == 1, "Second cache fixture could not mount");
    snapshot = other->snapshot().value();
    for (std::size_t index = 0; index < descriptors.size(); ++index)
        descriptors[index].component = snapshot.components[index].handle;
    assertFrame(narrow, {4, 5, 9});
}

void flexRedistributionAndOverflow() {
    auto tree = ComponentTree::create().value();
    const std::array<ComponentSpec, 4> specs{{{std::nullopt, 1, 1}, {0, 2, 2}, {0, 2, 3}, {0, 2, 4}}};
    check(tree->commit(specs) == 1, "Flex fixture could not mount");
    const auto snapshot = tree->snapshot().value();
    const auto& children = snapshot.components;
    auto first = leaf(children[1].handle, {2, 5});
    first.style.flex_basis = 20;
    first.style.preferred_width = 23;
    first.style.flex_grow = 1;
    first.style.limits.width = {15, 25};
    auto second = leaf(children[2].handle, {2, 5});
    second.style.flex_basis = 30;
    second.style.flex_grow = 1;
    second.style.limits.width = {10, 60};
    auto fixed = leaf(children[3].handle, {2, 5});
    fixed.style.preferred_width = 10;
    fixed.style.flex_shrink = 0;
    std::array descriptors{container(children[0].handle, LayoutKind::flex_row, {2, 1, 2, 1}, 2),
                           first, second, fixed};
    const auto frame = [&](double width) {
        return arrangeLayout(measureLayout(snapshot, descriptors, {{width, width}, {}}).value()).value();
    };
    const auto intrinsic = measureLayout(snapshot, descriptors).value();
    check(intrinsic.size() == LayoutSize{68, 7}, "Unbounded Flex did not use its summed clamped bases");
    const auto wide = frame(94);
    check(wide.boxes()[1].bounds == LayoutRect{2, 1, 25, 5} &&
          wide.boxes()[2].bounds == LayoutRect{29, 1, 51, 5} &&
          wide.boxes()[3].bounds == LayoutRect{82, 1, 10, 5}, "Grow did not redistribute space after the first maximum");
    const auto narrow = frame(54);
    check(narrow.boxes()[1].bounds == LayoutRect{2, 1, 15, 5} &&
          narrow.boxes()[2].bounds == LayoutRect{19, 1, 21, 5} &&
          narrow.boxes()[3].bounds == LayoutRect{42, 1, 10, 5}, "Shrink did not redistribute after the first minimum");
    const auto weighted = frame(63);
    check(weighted.boxes()[1].bounds.width == 18 && weighted.boxes()[2].bounds.width == 27,
          "Shrink did not weight items by their bases");
    const auto clipped = frame(30);
    check(clipped.boxes()[0].overflow == LayoutSize{13, 0} && clipped.boxes()[2].bounds.width == 10 &&
          clipped.boxes()[3].bounds.x == 31 && clipped.boxes()[3].hit_bounds.width == 0 &&
          clipped.hitTest({24, 2}) == children[2].handle && !clipped.hitTest({31, 2}),
          "Flex with insufficient capacity lost a hard minimum or the ancestor hit clip");

    const auto large = std::ldexp(1.0, 1020);
    for (std::size_t index = 1; index <= 2; ++index) {
        descriptors[index].style.limits.width = {};
        descriptors[index].style.flex_basis = large;
        descriptors[index].style.flex_shrink = large;
    }
    descriptors[3].style.preferred_width = 0;
    const auto large_frame = frame(large);
    check(large_frame.boxes()[1].bounds.width == large / 2 && large_frame.boxes()[2].bounds.width == large / 2,
          "Finite Flex shrink weights overflowed when multiplied by a large basis");
    descriptors[1].style.flex_basis = -1;
    check(measureLayout(snapshot, descriptors) == std::unexpected(ErrorCode::invalid_argument),
          "Flex accepted a negative basis");
    descriptors[1].style.flex_basis = 1;
    descriptors[1].style.flex_grow = std::numeric_limits<double>::quiet_NaN();
    check(measureLayout(snapshot, descriptors) == std::unexpected(ErrorCode::invalid_argument),
          "Flex accepted a nonfinite weight");
}

void nestedFlexReflowAndCache() {
    auto tree = ComponentTree::create().value();
    const std::array<ComponentSpec, 7> specs{{
        {std::nullopt, 1, 1}, {0, 2, 2}, {0, 3, 3}, {1, 3, 4}, {1, 4, 5}, {4, 3, 6}, {4, 3, 7},
    }};
    check(tree->commit(specs) == 1, "Nested Flex fixture could not mount");
    const auto snapshot = tree->snapshot().value();
    const auto& mounted = snapshot.components;
    auto column = container(mounted[1].handle, LayoutKind::flex_column, {1, 1, 1, 1}, 3);
    column.style.flex_grow = 1;
    auto sidebar = leaf(mounted[2].handle, {30, 8});
    sidebar.style.flex_basis = 30;
    sidebar.style.flex_shrink = 0;
    auto grid = container(mounted[4].handle, LayoutKind::grid, {}, 2);
    grid.style.grid_columns = 2;
    grid.style.flex_basis = 7;
    unsigned calls{};
    bool reject_final{};
    const LayoutNode text{mounted[3].handle, {}, [&](const LayoutConstraints& offer) -> Result<LayoutSize> {
        ++calls;
        if (reject_final && offer.width.maximum && offer.height.maximum)
            return std::unexpected(ErrorCode::evaluation_failed);
        return LayoutSize{80, offer.width.maximum.value_or(80) >= 60 ? 10.0 : 20.0};
    }, 0};
    std::array descriptors{container(mounted[0].handle, LayoutKind::flex_row, {}, 4),
                           column, sidebar, text, grid, leaf(mounted[5].handle, {28, 4}), leaf(mounted[6].handle, {12, 6})};
    LayoutCache cache;
    const LayoutConstraints wide{{100, 100}, {}};
    const LayoutConstraints narrow{{70, 70}, {}};
    const auto assertFrame = [&](LayoutConstraints limits, unsigned expected_calls) {
        const auto incremental = arrangeLayout(cache.measure(snapshot, descriptors, limits).value()).value();
        check(calls == expected_calls, "Flex did not selectively remeasure its distinct offers");
        const auto full = arrangeLayout(measureLayout(snapshot, descriptors, limits).value()).value();
        check(std::ranges::equal(incremental.boxes(), full.boxes()), "Cached Flex did not match full measurement");
        calls = expected_calls;
        return incremental;
    };
    const auto wide_frame = assertFrame(wide, 4);
    check(wide_frame.boxes()[0].bounds == LayoutRect{0, 0, 100, 22} &&
          wide_frame.boxes()[1].bounds == LayoutRect{0, 0, 66, 22} &&
          wide_frame.boxes()[2].bounds == LayoutRect{1, 1, 64, 10} &&
          wide_frame.boxes()[3].bounds == LayoutRect{1, 14, 58, 7} &&
          wide_frame.boxes()[5].bounds == LayoutRect{31, 14, 12, 6} &&
          wide_frame.boxes()[6].bounds == LayoutRect{70, 0, 30, 8}, "Wide nested Flex or Grid reference differed");
    assertFrame(wide, 4);
    const auto narrow_frame = assertFrame(narrow, 6);
    check(narrow_frame.boxes()[0].bounds == LayoutRect{0, 0, 70, 32} &&
          narrow_frame.boxes()[0].overflow == LayoutSize{11, 0} &&
          narrow_frame.boxes()[1].bounds == LayoutRect{0, 0, 36, 32} &&
          narrow_frame.boxes()[2].bounds == LayoutRect{1, 1, 34, 20} &&
          narrow_frame.boxes()[3].bounds == LayoutRect{1, 24, 34, 7} &&
          narrow_frame.boxes()[5].bounds == LayoutRect{19, 24, 12, 6} &&
          narrow_frame.boxes()[6].bounds == LayoutRect{40, 0, 30, 8}, "Nested Flex reused geometry from its preliminary offer");
    assertFrame(narrow, 6);

    descriptors[3].intrinsic_revision = 1;
    reject_final = true;
    check(cache.measure(snapshot, descriptors, narrow) == std::unexpected(ErrorCode::evaluation_failed) && calls == 10,
          "Flex did not propagate an error from its final child offer");
    reject_final = false;
    descriptors[3].intrinsic_revision = 0;
    assertFrame(narrow, 10);
}

void conditionalAndRepeatedNodes() {
    auto tree = ComponentTree::create().value();
    const ComponentSpec root{std::nullopt, 1, 1};
    const ComponentSpec a{0, 2, 10};
    const ComponentSpec b{0, 2, 20};
    check(tree->commit(std::array{root, a, b}) == 1, "Repeated fixture could not mount");
    const auto original = tree->snapshot().value();
    const auto first = original.components[1].handle;
    const auto second = original.components[2].handle;
    const auto layout_root = container(original.components[0].handle, LayoutKind::row, {}, 2);
    const auto layout_a = leaf(first, {3, 5});
    const auto layout_b = leaf(second, {7, 3});
    const std::array layout{layout_root, layout_a, layout_b};
    const auto measured = measureLayout(original, layout).value();
    const auto initial = arrangeLayout(measured).value();
    check(initial.boxes()[2].bounds.x == 5, "Initial sibling offset differed");
    check(tree->commit(std::array{root, b, a}) == 2, "Could not reorder repeated nodes");
    const auto reordered = arrangeLayout(measureLayout(tree->snapshot().value(), layout).value()).value();
    check(reordered.boxes()[1].component == second && reordered.boxes()[2].component == first &&
          reordered.boxes()[2].bounds.x == 9, "Reordered tree did not bind style to the retained handle");

    auto hidden_a = a;
    hidden_a.visible = false;
    check(tree->commit(std::array{root, hidden_a, b}) == 3, "Could not hide a child");
    const auto hidden = arrangeLayout(measureLayout(tree->snapshot().value(), layout).value()).value();
    check(hidden.boxes().size() == 2 && hidden.boxes()[1].component == second && hidden.boxes()[1].bounds.x == 0,
          "Hidden child still took space or inserted a gap");
    check(tree->commit(std::array{root, b}) == 4 && tree->commit(std::array{root, a, b}) == 5,
          "Could not reinsert the same key");
    const auto replacement = tree->snapshot().value();
    check(measureLayout(replacement, layout) == std::unexpected(ErrorCode::stale_handle), "Old declaration bound to an inserted generation");
    const std::array new_layout{layout_root, leaf(replacement.components[1].handle, {4, 5}), layout_b};
    const auto replaced = arrangeLayout(measureLayout(replacement, new_layout).value()).value();
    check(replaced.boxes()[1].component != first && replaced.boxes()[2].bounds.x == 6, "Insertion did not calculate fresh geometry");
    const auto replayed = arrangeLayout(measured).value();
    check(replayed.treeRevision() == 1 && std::ranges::equal(replayed.boxes(), initial.boxes()),
          "Existing measurement or frame was affected by tree changes");
}

void invalidInputsAndRetry() {
    auto tree = ComponentTree::create().value();
    auto other = ComponentTree::create().value();
    const std::array<ComponentSpec, 3> specs{{{std::nullopt, 1, 0}, {0, 2, 1}, {0, 2, 2}}};
    check(tree->commit(specs) == 1 && other->commit(specs) == 1, "Validation fixture could not mount");
    const auto original = tree->snapshot().value();
    const auto first = original.components[1].handle;
    const auto second = original.components[2].handle;
    const std::array layout{container(original.components[0].handle, LayoutKind::row), leaf(first, {2, 1}), leaf(second, {2, 1})};
    auto foreign = original;
    foreign.components[2].handle = other->snapshot()->components[2].handle;
    check(measureLayout(foreign, layout) == std::unexpected(ErrorCode::invalid_argument), "Mixed-owner snapshot was accepted");
    auto invalid_parent = original;
    invalid_parent.components[1].parent = second;
    check(measureLayout(invalid_parent, layout) == std::unexpected(ErrorCode::invalid_argument), "Forward parent was accepted");
    auto invalid_vis = original;
    invalid_vis.components[1].effectively_visible = false;
    check(measureLayout(invalid_vis, layout) == std::unexpected(ErrorCode::invalid_argument), "Inconsistent visibility was accepted");
    auto invalid = layout;
    invalid[2].component = first;
    check(measureLayout(original, invalid) == std::unexpected(ErrorCode::invalid_argument), "Duplicate layout declaration was accepted");
    invalid = layout;
    invalid[0].style.kind = LayoutKind::leaf;
    check(measureLayout(original, invalid) == std::unexpected(ErrorCode::invalid_argument), "A leaf was permitted to own children");
    invalid = layout;
    invalid[1].style.limits.width = {3, 2};
    check(measureLayout(original, invalid) == std::unexpected(ErrorCode::invalid_argument) &&
          measureLayout(original, std::span(layout).first(2)) == std::unexpected(ErrorCode::invalid_argument),
          "Invalid bounds or missing description was accepted");
    check(measureLayout(original, layout, {{0, -1}, {}}) == std::unexpected(ErrorCode::invalid_argument), "Invalid viewport was accepted");

    invalid = layout;
    invalid[2].intrinsic = [](const LayoutConstraints&) -> Result<LayoutSize> { throw std::bad_alloc(); };
    check(measureLayout(original, invalid) == std::unexpected(ErrorCode::out_of_memory), "Intrinsic allocation error was lost");
    invalid[2].intrinsic = [](const LayoutConstraints&) -> Result<LayoutSize> { throw std::runtime_error("host error"); };
    check(measureLayout(original, invalid) == std::unexpected(ErrorCode::evaluation_failed), "Intrinsic exception was lost");
    invalid[2].intrinsic = [](const LayoutConstraints&) -> Result<LayoutSize> { return std::unexpected(ErrorCode::closed); };
    check(measureLayout(original, invalid) == std::unexpected(ErrorCode::closed), "Typed intrinsic failure was lost");
    invalid[2] = leaf(second, {std::numeric_limits<double>::infinity(), 1});
    check(measureLayout(original, invalid) == std::unexpected(ErrorCode::invalid_argument), "Non-finite content was accepted");

    constexpr auto extreme = std::numeric_limits<double>::max();
    invalid[1] = leaf(first, {extreme, 1});
    invalid[2] = leaf(second, {extreme, 1});
    check(measureLayout(original, invalid) == std::unexpected(ErrorCode::limit_exceeded), "Sibling sum overflow was accepted");
    invalid[2] = leaf(second, {0, 1});
    const auto big = measureLayout(original, invalid).value();
    check(arrangeLayout(big, {extreme, 0}) == std::unexpected(ErrorCode::limit_exceeded), "Absolute bounds overflow was accepted");
    const auto measured = measureLayout(original, layout).value();
    check(arrangeLayout(measured, {0, std::numeric_limits<double>::quiet_NaN()}) == std::unexpected(ErrorCode::invalid_argument) &&
          arrangeLayout(measured)->treeRevision() == original.revision, "Invalid origin affected the successful measurement");
}

void deepAndEmptyTrees() {
    auto tree = ComponentTree::create().value();
    const auto empty = arrangeLayout(measureLayout(tree->snapshot().value(), {}).value()).value();
    check(empty.boxes().empty() && !empty.hitTest({}), "Empty tree emitted geometry");
    constexpr std::size_t count = 2048;
    std::vector<ComponentSpec> specs(1, {std::nullopt, 1, 0});
    for (std::size_t index = 1; index < count; ++index) specs.push_back({index - 1, 1, 0});
    check(tree->commit(specs) == 1, "Deep tree fixture could not mount");
    const auto snapshot = tree->snapshot().value();
    std::vector<LayoutNode> layout;
    layout.reserve(count);
    for (std::size_t index = 0; index + 1 < count; ++index)
        layout.push_back(container(snapshot.components[index].handle, LayoutKind::column));
    layout.push_back(leaf(snapshot.components.back().handle, {4, 4}));
    const auto frame = arrangeLayout(measureLayout(snapshot, layout).value()).value();
    check(frame.boxes().size() == count && frame.boxes().back().parent_index == count - 2 &&
          frame.hitTest({2, 2}) == layout.back().component, "Deep iterative traversal or frontmost hit failed");
    for (auto& item : std::span(layout).first(count - 1)) item.style.kind = LayoutKind::flex_row;
    const auto flex = arrangeLayout(measureLayout(snapshot, layout).value()).value();
    check(std::ranges::equal(flex.boxes(), frame.boxes()), "Deep implicit Flex produced different geometry");
}

// arrangeLayout 의 스크롤 overload: 컨테이너 상자·overflow 는 그대로, 자손만 -offset, hit 영역은 조상으로 잘림.
void scrollOffsetsMoveDescendantsOnly() {
    auto tree = ComponentTree::create().value();
    const std::array<ComponentSpec, 3> specs{{{std::nullopt, 1, 0}, {0, 2, 1}, {0, 2, 2}}};
    check(tree->commit(specs) == 1, "Scroll fixture could not mount");
    const auto snapshot = tree->snapshot().value();
    const auto root = snapshot.components[0].handle;
    const auto first = snapshot.components[1].handle;
    const auto second = snapshot.components[2].handle;
    auto viewport = container(root, LayoutKind::column);
    viewport.style.preferred_width = 100;
    viewport.style.preferred_height = 50;
    const std::array nodes{viewport, leaf(first, {100, 40}), leaf(second, {100, 40})};
    const auto measured = measureLayout(snapshot, nodes).value();

    const auto plain = arrangeLayout(measured).value();
    const std::array<LayoutScroll, 1> scroll{{{root, {0, 25}}}};
    const auto scrolled = arrangeLayout(measured, {}, scroll).value();
    check(plain.boxes().size() == 3 && scrolled.boxes().size() == 3, "Scroll arrange changed the box count");
    check(scrolled.boxes()[0] == plain.boxes()[0], "Scroll container box or content overflow moved");
    check(plain.boxes()[0].overflow.height == 30, "Unscrolled content overflow is wrong");
    check(scrolled.boxes()[1].bounds.y == plain.boxes()[1].bounds.y - 25 &&
              scrolled.boxes()[2].bounds.y == plain.boxes()[2].bounds.y - 25,
        "Scrolled descendants did not move by -offset");
    check(scrolled.boxes()[1].hit_bounds == LayoutRect{0, 0, 100, 15}, "Scrolled hit bounds escaped the viewport");
    check(plain.hitTest({10, 20}) == first && scrolled.hitTest({10, 20}) == second,
        "Hit-test does not follow the scrolled boxes");

    const auto none = arrangeLayout(measured, {}, std::span<const LayoutScroll>{}).value();
    for (std::size_t index = 0; index < 3; ++index)
        check(none.boxes()[index] == plain.boxes()[index], "An empty scroll list changed the arrangement");

    const std::array<LayoutScroll, 1> not_finite{{{root, {std::numeric_limits<double>::quiet_NaN(), 0}}}};
    const std::array<LayoutScroll, 1> foreign{{{ComponentHandle{}, {0, 1}}}};
    const std::array<LayoutScroll, 2> duplicate{{{root, {0, 1}}, {root, {0, 2}}}};
    check(arrangeLayout(measured, {}, not_finite) == std::unexpected(ErrorCode::invalid_argument),
        "A non-finite scroll offset was accepted");
    check(arrangeLayout(measured, {}, foreign) == std::unexpected(ErrorCode::invalid_argument),
        "A scroll offset outside the measurement was accepted");
    check(arrangeLayout(measured, {}, duplicate) == std::unexpected(ErrorCode::invalid_argument),
        "A duplicate scroll offset was accepted");
}
} // namespace

int main() {
    try {
        nestedGeometryAndHitOrder();
        resizeConstraintsAndOverflow();
        gridLayoutAndResize();
        incrementalIntrinsicMeasurement();
        flexRedistributionAndOverflow();
        nestedFlexReflowAndCache();
        conditionalAndRepeatedNodes();
        invalidInputsAndRetry();
        deepAndEmptyTrees();
        scrollOffsetsMoveDescendantsOnly();
    } catch (const std::exception& failure) {
        std::cerr << failure.what() << '\n';
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}

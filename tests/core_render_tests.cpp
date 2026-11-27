#include <graphics-ui/core/animation.hpp>

#include <algorithm>
#include <array>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace {
using namespace graphics_ui::core;

constexpr RenderColor backdrop{20, 30, 40};
constexpr RenderColor panel_color{200, 50, 30, 128};
constexpr RenderColor white{255, 255, 255};
constexpr RenderColor accent{0, 120, 230};

void check(bool condition, const char* reason) {
    if (!condition) throw std::runtime_error(reason);
}

LayoutNode fixedBox(ComponentHandle target, double width, double height, LayoutKind kind = LayoutKind::leaf) {
    LayoutStyle style;
    style.kind = kind;
    style.preferred_width = width;
    style.preferred_height = height;
    return {target, style, {}};
}

void layoutOrderClippingAndOwnership() {
    auto tree = ComponentTree::create().value();
    const std::array<ComponentSpec, 6> components{{
        {std::nullopt, 1, 0}, {0, 2, 1}, {0, 3, 2}, {1, 2, 3}, {3, 3, 4}, {0, 3, 5, false},
    }};
    check(tree->commit(components) == 1, "Render fixture mount failed");
    const auto snapshot = tree->snapshot().value();
    const auto root = snapshot.components[0].handle;
    const auto panel = snapshot.components[1].handle;
    const auto sibling = snapshot.components[2].handle;
    const auto label = snapshot.components[4].handle;
    auto root_layout = fixedBox(root, 18, 10, LayoutKind::row);
    root_layout.style.gap = 2;
    const std::array layout{root_layout, fixedBox(panel, 6, 6, LayoutKind::column), fixedBox(sibling, 5, 4),
        fixedBox(snapshot.components[3].handle, 2, 2, LayoutKind::column), fixedBox(label, 2, 2),
        fixedBox(snapshot.components[5].handle, 2, 2)};
    const auto frame = arrangeLayout(measureLayout(snapshot, layout).value(), {10, -4}).value();
    const std::string text = "Layout \xed\x95\x9c\xea\xb8\x80 \xf0\x9f\x99\x82";
    const std::array<DrawCommand, 1> root_paint{FillRect{{0, 0, 18, 10}, backdrop}};
    const std::array<DrawCommand, 1> panel_paint{FillRect{{-2, -1, 8, 8}, panel_color}};
    std::array<DrawCommand, 1> label_paint{DrawText{{1, 1, 7, 4}, 7, 12.5, text, white}};
    const std::array<DrawCommand, 2> sibling_paint{FillRect{{-1, 0, 9, 4}, accent}, DrawText{{0, 0, 1, 2}, 8, 9, "B", white}};
    std::array paints{RenderNode{sibling, false, sibling_paint}, RenderNode{panel, true, panel_paint},
        RenderNode{label, false, label_paint}, RenderNode{root, true, root_paint}};
    const auto list = buildDisplayList(frame, paints).value();
    const std::array<RenderCommand, 9> expected{{
        PushClip{{10, -4, 18, 10}}, FillRect{{10, -4, 18, 10}, backdrop},
        PushClip{{10, -4, 6, 6}}, FillRect{{8, -5, 8, 8}, panel_color},
        DrawText{{11, -3, 7, 4}, 7, 12.5, text, white}, PopClip{},
        FillRect{{17, -4, 9, 4}, accent}, DrawText{{18, -4, 1, 2}, 8, 9, "B", white}, PopClip{},
    }};
    check(list.treeRevision() == frame.treeRevision() && std::ranges::equal(list.commands(), expected),
          "Render commands did not preserve depth-first and local draw ordering");
    std::ranges::reverse(paints);
    const auto repeated = buildDisplayList(frame, paints).value();
    check(std::ranges::equal(repeated.commands(), list.commands()), "Descriptor order changed the display list");
    std::get<DrawText>(label_paint.front()).utf8.assign(80, 'x');
    check(std::ranges::equal(list.commands(), expected), "Display list borrowed the caller's text storage");

    MockRenderer mock;
    check(!mock.recording() && mock.replay(list).has_value(), "Mock did not accept the display list");
    const auto* recorded = mock.recording();
    const std::array<RecordedDraw, 5> expected_draws{{
        {std::get<FillRect>(expected[1]), LayoutRect{10, -4, 18, 10}, {10, -4, 18, 10}},
        {std::get<FillRect>(expected[3]), LayoutRect{10, -4, 6, 6}, {10, -4, 6, 6}},
        {std::get<DrawText>(expected[4]), LayoutRect{10, -4, 6, 6}, {11, -3, 5, 4}},
        {std::get<FillRect>(expected[6]), LayoutRect{10, -4, 18, 10}, {17, -4, 9, 4}},
        {std::get<DrawText>(expected[7]), LayoutRect{10, -4, 18, 10}, {18, -4, 1, 2}},
    }};
    check(recorded && recorded->treeRevision() == 1 && std::ranges::equal(recorded->draws(), expected_draws),
          "Mock clip intersection, sibling scope or alpha payload differed");
    check(mock.replay(repeated).has_value() && std::ranges::equal(mock.recording()->draws(), expected_draws),
          "Replaying identical content did not produce the same records");

    auto other = ComponentTree::create().value();
    check(other->commit(components) == 1, "Second owner could not mount");
    const std::array foreign{RenderNode{other->snapshot()->components[0].handle, false, root_paint}};
    const std::array hidden{RenderNode{snapshot.components[5].handle, false, root_paint}};
    const std::array duplicate{paints[0], paints[0]};
    check(buildDisplayList(frame, foreign) == std::unexpected(ErrorCode::stale_handle) &&
          buildDisplayList(frame, hidden) == std::unexpected(ErrorCode::stale_handle) &&
          buildDisplayList(frame, duplicate) == std::unexpected(ErrorCode::invalid_argument),
          "Wrong owner, hidden target or duplicate paint was accepted");
    check(tree->commit(std::span(components).first(1)) == 2 && tree->commit(components) == 3,
          "Fixture could not remove and reinsert the paint target");
    const auto new_snapshot = tree->snapshot().value();
    auto new_layout = layout;
    for (std::size_t index = 0; index < new_layout.size(); ++index)
        new_layout[index].component = new_snapshot.components[index].handle;
    const auto new_frame = arrangeLayout(measureLayout(new_snapshot, new_layout).value()).value();
    check(buildDisplayList(new_frame, paints) == std::unexpected(ErrorCode::stale_handle) &&
          mock.replay(list).has_value() && mock.recording()->treeRevision() == 1,
          "New frame accepted the retired handle or invalidated a previous list");
}

void rawReplayAndFailedPublication() {
    MockRenderer mock;
    const FillRect unclipped{{-1, 0, 4, 2}, backdrop};
    const FillRect partial{{3, 4, 8, 10}, accent};
    const std::array<RenderCommand, 11> stream{{
        unclipped, PushClip{{4, 5, 7, 8}}, PushClip{{8, 9, 9, 9}}, partial,
        PushClip{{20, 21, 2, 2}}, partial, PopClip{}, PopClip{},
        FillRect{{4, 5, 1, 1}, {1, 2, 3, 0}}, DrawText{{4, 5, 1, 1}, 9, 8, "", white}, PopClip{},
    }};
    check(mock.replay(stream, 123).has_value(), "Valid raw command stream failed");
    const auto* last = mock.recording();
    const std::array<RecordedDraw, 2> expected{{
        {unclipped, std::nullopt, {-1, 0, 4, 2}}, {partial, LayoutRect{8, 9, 3, 4}, {8, 9, 3, 4}},
    }};
    check(last && last->treeRevision() == 123 && std::ranges::equal(last->draws(), expected),
          "Mock recorded fully clipped, transparent or empty draws, or lost the active clip");

    const auto reject = [&](std::span<const RenderCommand> invalid) {
        check(mock.replay(invalid, 456) == std::unexpected(ErrorCode::invalid_argument) && mock.recording() == last &&
              last->treeRevision() == 123 && std::ranges::equal(last->draws(), expected),
              "Rejected replay replaced or partially modified the previous recording");
    };
    reject(std::array<RenderCommand, 2>{partial, PopClip{}});
    reject(std::array<RenderCommand, 2>{PushClip{{0, 0, 1, 1}}, partial});
    reject(std::array<RenderCommand, 2>{partial, PushClip{{0, 0, -1, 1}}});
    reject(std::array<RenderCommand, 2>{partial, FillRect{{0, 0, std::numeric_limits<double>::infinity(), 1}, white}});
    reject(std::array<RenderCommand, 2>{partial, DrawText{{0, 0, 1, 1}, 0, 8, "missing font", white}});
    reject(std::array<RenderCommand, 2>{partial, DrawText{{0, 0, 1, 1}, 1, 0, "zero em", white}});
    for (const auto* malformed : {"\x80", "\xc0\x80", "\xc2\x41", "\xe0\x9f\x80", "\xed\xa0\x80",
                                 "\xf0\x8f\x80\x80", "\xf4\x90\x80\x80", "\xf0\x90\x80", "\xf5\x80\x80\x80"})
        reject(std::array<RenderCommand, 2>{partial, DrawText{{0, 0, 1, 1}, 1, 8, malformed, white}});

    constexpr char boundary_bytes[] = "\0\x7f\xc2\x80\xdf\xbf\xe0\xa0\x80\xed\x9f\xbf\xee\x80\x80"
        "\xf0\x90\x80\x80\xf4\x8f\xbf\xbf";
    const std::string valid_boundaries{boundary_bytes, sizeof(boundary_bytes) - 1};
    const std::array<RenderCommand, 1> valid_text{DrawText{{0, 0, 1, 1}, 1, 8, valid_boundaries, white}};
    check(mock.replay(valid_text, 789).has_value() && mock.recording()->treeRevision() == 789 &&
          std::get<DrawText>(mock.recording()->draws()[0].command).utf8 == valid_boundaries,
          "Valid UTF-8 boundary scalar or embedded NUL did not round-trip");
    check(mock.replay(DisplayList{}).has_value() && mock.recording()->draws().empty() && mock.recording()->treeRevision() == 0,
          "Empty replay did not replace the previous recording with an empty frame");
}

void invalidPaintAndCoordinateOverflow() {
    auto tree = ComponentTree::create().value();
    check(tree->commit(std::array<ComponentSpec, 1>{{{std::nullopt, 1, 0}}}) == 1, "Paint validation fixture failed");
    const auto snapshot = tree->snapshot().value();
    const auto root = snapshot.components[0].handle;
    const auto measured = measureLayout(snapshot, std::array{fixedBox(root, 2, 2)}).value();
    const auto frame = arrangeLayout(measured).value();
    std::array<DrawCommand, 1> paint{DrawText{{0, 0, 1, 1}, 1, 8, "\xed\xa0\x80", white}};
    const std::array input{RenderNode{root, false, paint}};
    check(buildDisplayList(frame, input) == std::unexpected(ErrorCode::invalid_argument), "Malformed text entered the display list");
    paint[0] = FillRect{{0, 0, -1, 1}, white};
    check(buildDisplayList(frame, input) == std::unexpected(ErrorCode::invalid_argument), "Negative geometry entered the display list");
    constexpr auto largest = std::numeric_limits<double>::max();
    const auto far = arrangeLayout(measured, {largest, 0}).value();
    paint[0] = FillRect{{largest, 0, 1, 1}, white};
    check(buildDisplayList(far, input) == std::unexpected(ErrorCode::limit_exceeded), "Overflow in layout-relative placement was accepted");
    const auto unpainted = buildDisplayList(frame, {}).value();
    const auto blank = buildDisplayList(LayoutFrame{}, {}).value();
    check(unpainted.commands().size() == 2 && blank.commands().empty() &&
          buildDisplayList(LayoutFrame{}, input) == std::unexpected(ErrorCode::stale_handle), "Empty frame or viewport scope was inconsistent");
}

void visualScopesAndEffects() {
    auto tree = ComponentTree::create().value();
    const std::array<ComponentSpec, 4> components{{
        {std::nullopt, 1, 0}, {0, 2, 1}, {1, 3, 2}, {0, 4, 3},
    }};
    check(tree->commit(components) == 1, "Visual fixture could not mount");
    const auto snapshot = tree->snapshot().value();
    const auto root = snapshot.components[0].handle;
    const auto parent = snapshot.components[1].handle;
    const auto child = snapshot.components[2].handle;
    const auto sibling = snapshot.components[3].handle;
    const std::array nodes{fixedBox(root, 40, 20, LayoutKind::row), fixedBox(parent, 8, 6, LayoutKind::row),
        fixedBox(child, 3, 2), fixedBox(sibling, 2, 2)};
    const auto frame = arrangeLayout(measureLayout(snapshot, nodes).value(), {10, 12}).value();
    constexpr auto shadow_color = RenderColor{10, 20, 30, 100};
    const std::array<DrawCommand, 2> panel_draws{
        DropShadow{{1, 1, 4, 2}, shadow_color, 2},
        LinearGradient{{0, 0, 8, 6}, panel_color, white, GradientAxis::vertical},
    };
    const std::array<DrawCommand, 1> text{DrawText{{0, 0, 2, 1}, 2, 8, "child", white}};
    const std::array<DrawCommand, 1> marker{FillRect{{0, 0, 2, 2}, accent}};
    std::array paint{RenderNode{sibling, false, marker}, RenderNode{child, false, text, {{{1, 1}, 0.5}, 0.5}},
        RenderNode{parent, true, panel_draws, {{{2, 3}, 2}, 0.5}}};
    const auto list = buildDisplayList(frame, paint).value();
    const std::array<RenderCommand, 8> expected{
        PushClip{{10, 12, 40, 20}}, PushClip{{12, 15, 16, 12}},
        DropShadow{{14, 17, 8, 4}, {10, 20, 30, 50}, 4},
        LinearGradient{{12, 15, 16, 12}, {200, 50, 30, 64}, {255, 255, 255, 128}, GradientAxis::vertical},
        DrawText{{14, 17, 2, 1}, 2, 8, "child", {255, 255, 255, 64}}, PopClip{},
        FillRect{{18, 12, 2, 2}, accent}, PopClip{},
    };
    check(std::ranges::equal(list.commands(), expected), "Visual composition lost order, scaling, scope or attenuation");
    MockRenderer mock;
    check(mock.replay(list).has_value(), "Visual list failed replay");
    const auto* last = mock.recording();
    check(last->draws().size() == 4 && last->draws()[0].visible_bounds == LayoutRect{12, 15, 14, 10} &&
          last->draws()[3].clip == LayoutRect{10, 12, 40, 20}, "Shadow extent or sibling clip was wrong");

    paint[2].visual.opacity = -1;
    check(buildDisplayList(frame, paint) == std::unexpected(ErrorCode::invalid_argument), "Invalid opacity was accepted");
    paint[2].visual = {{{}, std::numeric_limits<double>::max()}, 1};
    check(buildDisplayList(frame, paint) == std::unexpected(ErrorCode::limit_exceeded), "Visual overflow was accepted");
    const std::array<RenderCommand, 1> invalid{DropShadow{{1, 1, 2, 2}, white, -1}};
    check(mock.replay(invalid) == std::unexpected(ErrorCode::invalid_argument) && mock.recording() == last,
          "Invalid shadow was accepted or overwrote prior recording");
    const std::array<RenderCommand, 1> invalid_axis{LinearGradient{{1, 1, 2, 2}, white, accent, static_cast<GradientAxis>(99)}};
    check(mock.replay(invalid_axis) == std::unexpected(ErrorCode::invalid_argument) && mock.recording() == last,
          "Invalid gradient axis was accepted or overwrote prior recording");

    const auto shifted = buildDisplayList(frame, std::array{RenderNode{root, false, marker, {{{60, 0}, 1}, 1}}}).value();
    check(std::get<PushClip>(shifted.commands().front()).bounds == frame.boxes().front().bounds &&
          mock.replay(shifted).has_value() && mock.recording()->draws().empty(), "Root transform moved the viewport");
}

void animationPublication() {
    using namespace std::chrono_literals;
    VisualAnimation track;
    const auto check_frame = [](Result<AnimationFrame> frame, bool changed, bool active) {
        check(frame && frame->changed == changed && frame->needs_tick == active, "Unexpected redraw or scheduling decision");
    };
    constexpr VisualState target{{{16, 8}, 2}, 0};
    constexpr VisualState quarter{{{4, 2}, 1.25}, 0.75};
    check_frame(track.advance(20ms), false, false);
    check_frame(track.play(target, 20ms), false, true);
    check_frame(track.advance(25ms), true, true);
    check(track.value() == quarter, "Linear sample ignored the play epoch");
    check_frame(track.advance(25ms), false, true);
    check(track.advance(24ms) == std::unexpected(ErrorCode::invalid_argument) && track.value() == quarter,
          "Backwards clock changed the sample");
    track.cancel();
    check_frame(track.advance(28ms), false, false);
    check(track.value() == quarter && !track.needsTick(), "Cancellation did not freeze the current value");
    check_frame(track.play(target, 8ms, AnimationEasing::smoothstep), false, true);
    check_frame(track.advance(30ms), true, true);
    check(track.value().transform.translation.x == 5.875, "Smoothstep restart did not use the frozen sample");
    check_frame(track.play({}, 8ms), false, true);
    check(track.value().transform.translation.x == 5.875, "Retarget jumped before the next sample");
    check(track.play(target, -1ms) == std::unexpected(ErrorCode::invalid_argument) &&
          track.play(target, AnimationTime::max()) == std::unexpected(ErrorCode::limit_exceeded) && track.needsTick(),
          "Invalid play changed an active transition");
    check_frame(track.advance(40ms), true, false);
    check(track.value() == VisualState{} && !track.needsTick(), "Completion missed the exact retargeted endpoint");
    check_frame(track.play(target, 0ms), true, false);
    check_frame(track.play(target, 20ms), false, false);
    check_frame(track.advance(AnimationTime::max()), false, false);
}
void logicalImageContracts() {
    auto tree = ComponentTree::create().value();
    check(tree->commit(std::array{ComponentSpec{std::nullopt, 1, 0}}) == 1, "Image fixture mount");
    const auto state = tree->snapshot().value();
    const auto root = state.components.front().handle;
    const auto frame = arrangeLayout(measureLayout(state, std::array{fixedBox(root, 8, 8)}).value()).value();
    const ImageHandle handle{11, 2, 5};
    const DrawImage source{{1, 1, 2, 3}, handle, {0.25, 0, 0.5, 1}, {64, 128, 255, 128}};
    std::array<DrawCommand, 1> paint{source};
    const VisualState visual{{{1, 2}, 2}, 0.5};
    const auto list = buildDisplayList(frame, std::array{RenderNode{root, false, paint, visual}}).value();
    paint.front() = DrawImage{};
    const DrawImage expected{{3, 4, 4, 6}, handle, source.uv, {64, 128, 255, 64}};
    check(list.containsImages() && std::get<DrawImage>(list.commands()[1]) == expected, "Image identity/UV/visual transform changed");
    MockRenderer mock;
    check(mock.replay(list).has_value() && mock.recording()->draws().size() == 1 &&
          mock.recording()->draws()[0] == RecordedDraw{expected, LayoutRect{0, 0, 8, 8}, {3, 4, 4, 4}},
          "Image mock lost clipping or command");
    const auto* previous = mock.recording();
    for (const auto uv : {LayoutRect{-0.1, 0, 1, 1}, LayoutRect{0, 0, 0, 1}, LayoutRect{0.5, 0, 0.6, 1},
                          LayoutRect{0, 0, 1, std::numeric_limits<double>::infinity()}}) {
        auto invalid = source;
        invalid.uv = uv;
        paint.front() = invalid;
        const auto rejected = buildDisplayList(frame, std::array{RenderNode{root, false, paint}});
        check(!rejected && rejected.error() == ErrorCode::invalid_argument, "Invalid source UV accepted");
        check(mock.replay(std::array<RenderCommand, 1>{invalid}, 2) == std::unexpected(ErrorCode::invalid_argument) &&
              mock.recording() == previous, "Invalid image changed published recording");
    }
    auto invisible = source;
    invisible.tint.alpha = 0;
    paint.front() = invisible;
    const auto transparent = buildDisplayList(frame, std::array{RenderNode{root, false, paint}}).value();
    check(transparent.containsImages() && mock.replay(transparent) && mock.recording()->draws().empty(),
          "Transparent image did not preserve identity and skip painting");
    invisible.image = {};
    paint.front() = invisible;
    const auto rejected = buildDisplayList(frame, std::array{RenderNode{root, false, paint}});
    check(!rejected && rejected.error() == ErrorCode::invalid_argument, "Empty image identity accepted even if transparent");
}
} // namespace

int main() {
    try {
        layoutOrderClippingAndOwnership();
        rawReplayAndFailedPublication();
        invalidPaintAndCoordinateOverflow();
        visualScopesAndEffects();
        animationPublication();
        logicalImageContracts();
    } catch (const std::exception& failure) {
        std::cerr << failure.what() << '\n';
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}

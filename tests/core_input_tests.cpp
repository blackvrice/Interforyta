#include <graphics-ui/core/input_dispatcher.hpp>

#include <algorithm>
#include <array>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <thread>

#if defined(_MSC_VER) && defined(_DEBUG)
#include <crtdbg.h>
#endif

namespace {
using namespace graphics_ui::core;

constexpr std::array<ComponentSpec, 5> nodes{{
    {std::nullopt, 1, 0}, {0, 2, 1}, {1, 3, 2}, {0, 3, 3}, {1, 3, 4, false},
}};
constexpr KeyChord save{83, KeyModifiers::control};

void check(bool condition, const char* reason) {
    if (!condition) throw std::runtime_error(reason);
}

struct Fixture {
    Fixture() : tree(ComponentTree::create().value()), input(InputDispatcher::create(*tree).value()) {
        check(tree->commit(nodes) == 1, "Input fixture mount failed");
        const auto snapshot = tree->snapshot().value();
        root = snapshot.components[0].handle;
        group = snapshot.components[1].handle;
        leaf = snapshot.components[2].handle;
        sibling = snapshot.components[3].handle;
        hidden = snapshot.components[4].handle;
    }

    std::unique_ptr<ComponentTree> tree;
    std::unique_ptr<InputDispatcher> input;
    ComponentHandle root, group, leaf, sibling, hidden;
};

void routedPhasesAndInterception() {
    struct Visit {
        ComponentHandle receiver;
        EventPhase phase{};
        bool operator==(const Visit&) const = default;
    };
    std::array<Visit, 8> calls{};
    std::size_t count{};
    bool exact_payload = true;
    bool intercept{};
    bool nested_rejected{};
    Fixture fixture;
    auto& input = *fixture.input;
    const PointerEvent press{PointerAction::down, 12, 4.25, -5.5, PointerButton::auxiliary1, KeyModifiers::shift};
    const auto handler = [&](const RoutedEvent& visit) noexcept -> EventReply {
        const auto* event = std::get_if<PointerEvent>(&visit.input);
        exact_payload = exact_payload && visit.target == fixture.leaf && event &&
            event->action == press.action && event->pointer == press.pointer && event->x == press.x && event->y == press.y &&
            event->button == press.button && event->modifiers == press.modifiers;
        if (count < calls.size()) calls[count] = {visit.receiver, visit.phase};
        ++count;
        if (visit.phase == EventPhase::target) {
            nested_rejected = input.dispatchKey({KeyAction::down, save}) == std::unexpected(ErrorCode::busy);
            return {true, false};
        }
        return {false, intercept && visit.receiver == fixture.group && visit.phase == EventPhase::capture};
    };
    for (const auto node : {fixture.root, fixture.group, fixture.leaf})
        check(input.setHandler(node, handler).has_value(), "Could not install route handler");
    const auto routed = input.dispatchPointer(press, fixture.leaf).value();
    const std::array<Visit, 5> expected{{
        {fixture.root, EventPhase::capture}, {fixture.group, EventPhase::capture}, {fixture.leaf, EventPhase::target},
        {fixture.group, EventPhase::bubble}, {fixture.root, EventPhase::bubble},
    }};
    check(exact_payload && nested_rejected && routed.target == fixture.leaf && routed.handled && count == expected.size() &&
          std::equal(expected.begin(), expected.end(), calls.begin()), "Route phases, event values or nested-dispatch guard failed");
    count = 0;
    intercept = true;
    check(!input.dispatchPointer(press, fixture.leaf)->handled && count == 2, "Capture stop invoked the target or bubble handlers");
    check(!input.dispatchPointer(press, fixture.hidden)->target && count == 2, "Hidden target received a pointer event");
    check(!input.dispatchPointer(press)->target && count == 2, "Pointer outside the tree was incorrectly routed");

    Fixture foreign;
    check(input.dispatchPointer(press, foreign.leaf) == std::unexpected(ErrorCode::stale_handle) &&
          input.setHandler(foreign.leaf, handler) == std::unexpected(ErrorCode::stale_handle), "Foreign target aliased a local generation");
    auto invalid = press;
    invalid.x = std::numeric_limits<double>::infinity();
    check(input.dispatchPointer(invalid, fixture.leaf) == std::unexpected(ErrorCode::invalid_argument), "Invalid coordinates were accepted");
    bool thread_checks{};
    std::thread worker([&] {
        thread_checks = input.dispatchPointer(press, fixture.leaf) == std::unexpected(ErrorCode::wrong_thread) &&
            input.setFocus(fixture.leaf) == std::unexpected(ErrorCode::wrong_thread) &&
            input.capturePointer(5, fixture.leaf) == std::unexpected(ErrorCode::wrong_thread) &&
            input.close() == std::unexpected(ErrorCode::wrong_thread) &&
            InputDispatcher::create(*fixture.tree) == std::unexpected(ErrorCode::wrong_thread);
    });
    worker.join();
    check(thread_checks && !input.capturedPointer(5)->has_value() && count == 2, "Off-thread call changed dispatch state");
}

void focusTraversalAndVisibility() {
    Fixture fixture;
    auto& input = *fixture.input;
    check(input.setFocus(fixture.root) == std::unexpected(ErrorCode::invalid_argument), "Ineligible node accepted direct focus");
    for (const auto node : {fixture.leaf, fixture.sibling, fixture.hidden})
        check(input.setFocusable(node, true).has_value(), "Failed to enable focus for node");
    check(input.setFocus(fixture.hidden) == std::unexpected(ErrorCode::invalid_argument), "Hidden node accepted direct focus");
    check(input.moveFocus(FocusDirection::forward).value() == fixture.leaf &&
          input.moveFocus(FocusDirection::forward).value() == fixture.sibling &&
          input.moveFocus(FocusDirection::forward).value() == fixture.leaf &&
          input.moveFocus(FocusDirection::backward).value() == fixture.sibling, "Focus skip or wrap order changed");

    const std::array<ComponentSpec, 5> reordered{{nodes[0], nodes[3], nodes[1], {2, 3, 2}, {2, 3, 4, false}}};
    check(fixture.tree->commit(reordered) == 2 && input.focus().value() == fixture.sibling &&
          input.moveFocus(FocusDirection::forward).value() == fixture.leaf, "Reorder lost focus or used the old traversal order");
    check(input.capturePointer(4, fixture.leaf).has_value(), "Could not capture leaf before hiding its ancestor");
    auto hidden = reordered;
    hidden[2].visible = false;
    check(fixture.tree->commit(hidden) == 3 && fixture.tree->commit(reordered) == 4, "Visibility changes failed");
    check(!input.focus()->has_value() && !input.capturedPointer(4)->has_value(), "A hide/show pair revived old focus or capture");
    check(input.moveFocus(FocusDirection::backward).value() == fixture.leaf, "Visible component did not keep focus registration");
    check(input.setFocusable(fixture.leaf, false).has_value() && !input.focus()->has_value() &&
          input.moveFocus(FocusDirection::forward).value() == fixture.sibling, "Disabling focus eligibility did not release current focus");
}

void pointerCaptureAndRelease() {
    Fixture fixture;
    auto& input = *fixture.input;
    std::array<PointerAction, 5> actions{};
    std::size_t count{};
    bool acquired_on_down{}, released_on_up{}, recaptured{}, released_on_cancel{};
    check(input.setHandler(fixture.leaf, [&](const RoutedEvent& visit) noexcept -> EventReply {
        const auto& pointer = std::get<PointerEvent>(visit.input);
        if (count < actions.size()) actions[count] = pointer.action;
        ++count;
        if (pointer.action == PointerAction::down) acquired_on_down = input.capturePointer(pointer.pointer, visit.target).has_value();
        if (pointer.action == PointerAction::up) {
            const auto current = input.capturedPointer(pointer.pointer);
            released_on_up = current && !*current;
            recaptured = input.capturePointer(pointer.pointer, visit.target).has_value();
        }
        if (pointer.action == PointerAction::cancel) {
            const auto current = input.capturedPointer(pointer.pointer);
            released_on_cancel = current && !*current;
        }
        return {true, false};
    }).has_value(), "Failed to install capture handler");

    check(input.dispatchPointer({PointerAction::down, 7}, fixture.leaf)->handled && acquired_on_down &&
          input.capturedPointer(7).value() == fixture.leaf, "Target could not capture a pointer in its handler");
    check(input.capturePointer(8, fixture.sibling).has_value() && input.capturedPointer(8).value() == fixture.sibling,
          "Second pointer did not receive independent capture");
    check(input.dispatchPointer({PointerAction::move, 7}, fixture.sibling)->target == fixture.leaf &&
          input.dispatchPointer({PointerAction::move, 7})->target == fixture.leaf, "Capture did not override hit testing or preserve an outside move");
    check(input.dispatchPointer({PointerAction::up, 7}, ComponentHandle{}) == std::unexpected(ErrorCode::stale_handle) &&
          input.capturedPointer(7).value() == fixture.leaf, "Rejected terminal event consumed a live capture");
    check(input.dispatchPointer({PointerAction::up, 7}, fixture.sibling)->handled && released_on_up && recaptured &&
          input.capturedPointer(7).value() == fixture.leaf, "Up did not release the previous capture before a new lease");
    check(input.dispatchPointer({PointerAction::cancel, 7})->handled && released_on_cancel && !input.capturedPointer(7)->has_value() &&
          input.capturedPointer(8).value() == fixture.sibling && count == actions.size() &&
          actions == std::array{PointerAction::down, PointerAction::move, PointerAction::move, PointerAction::up, PointerAction::cancel},
          "Platform cancel failed to route to the captor or released another pointer");
    check(input.releasePointer(8).has_value() && input.releasePointer(8).has_value() && !input.capturedPointer(8)->has_value(),
          "Explicit release did not clear capture exactly once");
}

void shortcutsAndKeyPrecedence() {
    Fixture fixture;
    auto& input = *fixture.input;
    int leaf_count{}, group_count{}, root_count{}, keys{};
    bool group_claims{}, leaf_claims{}, stop{};
    check(input.setFocusable(fixture.leaf, true).has_value() && input.setFocus(fixture.leaf).has_value(), "Keyboard fixture could not focus");
    check(input.setHandler(fixture.leaf, [&](const RoutedEvent& event) noexcept -> EventReply {
        if (std::get_if<KeyEvent>(&event.input)) ++keys;
        return {leaf_claims, stop};
    }).has_value(), "Failed to install keyboard handler");
    check(input.setShortcut(fixture.leaf, save, [&](const KeyEvent&) noexcept { ++leaf_count; return false; }).has_value() &&
          input.setShortcut(fixture.group, save, [&](const KeyEvent&) noexcept { ++group_count; return group_claims; }).has_value() &&
          input.setShortcut(fixture.root, save, [&](const KeyEvent&) noexcept { ++root_count; return true; }).has_value(),
          "Failed to register shortcut path");
    check(input.dispatchKey({KeyAction::down, save})->target == fixture.leaf && leaf_count == 1 && group_count == 1 && root_count == 1 && keys == 1,
          "Shortcut fallback did not visit nearest bindings before the root");
    group_claims = true;
    check(input.dispatchKey({KeyAction::down, save})->handled && leaf_count == 2 && group_count == 2 && root_count == 1,
          "Nearest claiming shortcut did not stop ancestor shortcut");
    check(!input.dispatchKey({KeyAction::down, save, true})->handled && !input.dispatchKey({KeyAction::up, save})->handled &&
          !input.dispatchKey({KeyAction::down, {save.key, KeyModifiers::control | KeyModifiers::shift}})->handled && leaf_count == 2,
          "Repeat, key-up, or different modifier triggered a shortcut");
    leaf_claims = true;
    check(input.dispatchKey({KeyAction::down, save})->handled && leaf_count == 2, "Shortcut overrode a handled routed key");
    leaf_claims = false;
    stop = true;
    check(!input.dispatchKey({KeyAction::down, save})->handled && leaf_count == 2, "Stopped routing still invoked a shortcut");
    check(input.setFocus(std::nullopt).has_value() && input.dispatchKey({KeyAction::down, save})->target == fixture.root &&
          root_count == 2 && keys == 7, "Root shortcut without focus was not isolated from routed keys");
    check(input.setShortcut(fixture.root, save, {}).has_value() && !input.dispatchKey({KeyAction::down, save})->target,
          "Cleared root shortcut received new input");
    check(input.dispatchKey({KeyAction::down, {0}}) == std::unexpected(ErrorCode::invalid_argument), "Invalid key code was accepted");
}

void removalDuringDispatchAndTeardown() {
    bool early_invalidation{}, removed{}, armed{}, handler_replaced{}, owner_released{};
    int visits{};
    Fixture fixture;
    auto& input = *fixture.input;
    const auto old = fixture.leaf;
    check(fixture.tree->onUnmount(old, [&, old](ComponentHandle) noexcept {
        if (!armed) return;
        early_invalidation = !input.focus()->has_value() && !input.capturedPointer(3)->has_value() &&
            input.setFocus(old) == std::unexpected(ErrorCode::stale_handle);
    }).has_value(), "Failed to register prior unmount observer");
    auto capture = std::make_shared<int>(5);
    const std::weak_ptr<int> retained_by_handler = capture;
    check(input.setHandler(old, [&, capture](const RoutedEvent&) noexcept { ++visits; return EventReply{}; }).has_value(),
          "Failed to register leaf callback");
    capture.reset();
    check(input.setFocusable(old, true).has_value() && input.setFocus(old).has_value() && input.capturePointer(3, old).has_value(),
          "Failed to prepare focus and capture for removal");
    check(input.setHandler(fixture.root, [&](const RoutedEvent& visit) noexcept -> EventReply {
        ++visits;
        if (visit.phase == EventPhase::capture)
            removed = fixture.tree->commit(std::span(nodes).first(2)) == 2;
        return {};
    }).has_value(), "Failed to register removal in capture phase");
    armed = true;
    const auto route = input.dispatchPointer({PointerAction::move, 3});
    armed = false;
    check(route && route->target == old && early_invalidation && removed && visits == 1 && retained_by_handler.expired(),
          "Unpublished invalidation, stale invocation or callback leak during removal");
    check(fixture.tree->commit(nodes) == 3 && input.dispatchPointer({PointerAction::move, 3}, old) ==
          std::unexpected(ErrorCode::stale_handle), "Remount accepted input from retired generation");
    check(input.setHandler(fixture.root, {}).has_value(), "Could not clear ancestor handler");
    const auto replacement = fixture.tree->snapshot()->components[2].handle;
    check(input.setHandler(replacement, [&, replacement](const RoutedEvent&) noexcept -> EventReply {
        handler_replaced = input.setHandler(replacement, [&](const RoutedEvent&) noexcept {
            fixture.input.reset();
            owner_released = true;
            return EventReply{true, false};
        }).has_value();
        return {};
    }).has_value(), "Could not install replacement during routing");
    check(!input.dispatchPointer({PointerAction::move, 3}, replacement)->handled && handler_replaced && fixture.input,
          "Replacing a handler broke the running callback");
    const auto last = input.dispatchPointer({PointerAction::move, 3}, replacement);
    check(last && last->handled && owner_released && !fixture.input, "Destroying the dispatcher invalidated the current dispatch");
}

void treeCanCloseBeforeDispatcher() {
    Fixture fixture;
    auto& input = *fixture.input;
    check(input.setFocusable(fixture.sibling, true).has_value() && input.setFocus(fixture.sibling).has_value() &&
          input.capturePointer(8, fixture.leaf).has_value(), "Could not prepare tree-first shutdown");
    fixture.tree.reset();
    check(!input.focus()->has_value() && !input.capturedPointer(8)->has_value() &&
          !input.moveFocus(FocusDirection::forward)->has_value() && !input.dispatchKey({KeyAction::down, save})->target &&
          input.dispatchPointer({PointerAction::move, 8}, fixture.leaf) == std::unexpected(ErrorCode::stale_handle),
          "Destroying the tree left live input or unsafe lookups");
    check(input.close().has_value() && input.close().has_value() && input.focus() == std::unexpected(ErrorCode::closed),
          "Dispatcher close did not reject later input operations");
}
} // namespace

int main() {
#if defined(_MSC_VER) && defined(_DEBUG)
    _CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_FILE);
    _CrtSetReportFile(_CRT_ASSERT, _CRTDBG_FILE_STDERR);
    _set_abort_behavior(_WRITE_ABORT_MSG, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
#endif
    try {
        routedPhasesAndInterception();
        focusTraversalAndVisibility();
        pointerCaptureAndRelease();
        shortcutsAndKeyPrecedence();
        removalDuringDispatchAndTeardown();
        treeCanCloseBeforeDispatcher();
    } catch (const std::exception& failure) {
        std::cerr << failure.what() << '\n';
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}

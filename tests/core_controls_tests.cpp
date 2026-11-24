#include <graphics-ui/core/controls.hpp>
#include <graphics-ui/core/state_store.hpp>

#include <array>
#include <cstdlib>
#include <iostream>
#include <stdexcept>

namespace {
using namespace graphics_ui::core;
constexpr PointerId pointer = 12;

void check(bool passed, const char* message) {
    if (!passed) throw std::runtime_error(message);
}

void styledTextUsesRenderValidation() {
    StyleProperties style;
    style.font = {7, 16};
    style.ink = {44, 55, 66};
    std::string source = "Settings";
    const LayoutRect bounds{1, 2, 90, 20};
    const auto text = makeText(bounds, source, style);
    source.clear();
    check(text && *text == DrawText{bounds, 7, 16, "Settings", {44, 55, 66}}, "Text failed to own its styled paint");
    check(makeText(bounds, "\xED\xA0\x80", style) == std::unexpected(ErrorCode::invalid_argument),
          "Text accepted an encoded surrogate");
    check(makeText({1, 2, -1, 0}, "Settings", style) == std::unexpected(ErrorCode::invalid_argument),
          "Text accepted invalid geometry");
    style.font.font = 0;
    check(makeText(bounds, "Settings", style) == std::unexpected(ErrorCode::invalid_argument),
          "Text accepted a missing font");
}

void buttonGestureAndFocus() {
    auto tree = ComponentTree::create().value();
    std::array<ComponentSpec, 3> specs{{{std::nullopt, 1, 0}, {0, 2, 1}, {0, 2, 2}}};
    check(tree->commit(specs) == 1, "Button fixture failed to mount");
    const auto mounted = tree->snapshot().value();
    const auto target = mounted.components[1].handle;
    const auto neighbor = mounted.components[2].handle;
    auto input = InputDispatcher::create(*tree).value();
    Button button(*input, target);
    check(button.setEnabled(true).has_value() && input->setFocusable(neighbor, true).has_value(),
          "Button fixture could not register focus");
    unsigned activations{};
    bool handler_failed{};
    check(input->setHandler(target, [&](const RoutedEvent& event) noexcept {
        const auto action = button.handle(event);
        if (!action) {
            handler_failed = true;
            return EventReply{};
        }
        activations += action->activated;
        return action->reply;
    }).has_value(), "Button handler failed to bind");

    const auto send = [&](PointerAction action, std::optional<ComponentHandle> hit,
                          PointerButton button_kind = PointerButton::primary, PointerId id = pointer) {
        return input->dispatchPointer({action, id, 0, 0, button_kind}, hit).value().handled;
    };
    check(!send(PointerAction::up, target) && !send(PointerAction::down, target, PointerButton::secondary),
          "Button consumed an unarmed release or a secondary press");
    check(send(PointerAction::down, target) && button.visualState(target) == ControlVisualState{true, true, true, true},
          "Primary down did not focus, arm and capture the button");
    check(!send(PointerAction::down, target, PointerButton::primary, pointer + 1) &&
          send(PointerAction::move, neighbor, PointerButton::none) &&
          button.visualState(neighbor) == ControlVisualState{true, false, true, false} &&
          send(PointerAction::up, neighbor) && activations == 0 && !input->capturedPointer(pointer).value(),
          "Outside release or concurrent pointer activated the button");
    check(send(PointerAction::down, target) && send(PointerAction::cancel, {}, PointerButton::none) &&
          activations == 0 && !input->capturedPointer(pointer).value(), "Cancel did not end the gesture");
    check(send(PointerAction::down, target) && send(PointerAction::up, target) && activations == 1 &&
          !send(PointerAction::up, target), "One in-bounds press did not activate exactly once");

    check(send(PointerAction::down, target) && input->capturePointer(pointer, target).has_value() &&
          !send(PointerAction::up, target) && activations == 1, "An unrelated replacement capture reused an old press");
    check(send(PointerAction::down, target) && button.setEnabled(false).has_value() &&
          button.visualState(target) == ControlVisualState{} && !input->capturedPointer(pointer).value() &&
          !input->focus().value() && !send(PointerAction::up, target) &&
          input->moveFocus(FocusDirection::forward) == neighbor, "Disabled button remained pressed or focusable");
    check(button.setEnabled(true).has_value() && send(PointerAction::down, target) &&
          input->capturePointer(pointer, neighbor).has_value() && button.setEnabled(false).has_value() &&
          input->capturedPointer(pointer) == neighbor && input->releasePointer(pointer).has_value(),
          "Disabling a button released another widget's capture");
    check(button.setEnabled(true).has_value() && send(PointerAction::down, target), "Button could not rearm");
    specs[1].visible = false;
    check(tree->commit(specs) == 2, "Button did not hide");
    specs[1].visible = true;
    check(tree->commit(specs) == 3, "Button did not show again");
    check(input->capturePointer(pointer, target).has_value() && !send(PointerAction::up, target) &&
          activations == 1 && !input->focus().value(), "Hidden-to-visible reuse accepted a press from an older visibility lease");

    check(input->setFocus(target).has_value(), "Button could not be focused for keys");
    check(input->dispatchKey({KeyAction::down, {enter_key}})->handled &&
          input->dispatchKey({KeyAction::down, {enter_key}, true})->handled &&
          input->dispatchKey({KeyAction::up, {enter_key}})->handled &&
          !input->dispatchKey({KeyAction::down, {space_key, KeyModifiers::control}})->handled &&
          input->dispatchKey({KeyAction::down, {space_key}})->handled && activations == 3 && !handler_failed,
          "Button keyboard activation or repeat handling differed");
    check(send(PointerAction::down, target) && tree->commit(std::span(specs).first(1)) == 4 &&
          !input->focus().value() && !input->capturedPointer(pointer).value() &&
          button.setEnabled(true) == std::unexpected(ErrorCode::stale_handle), "Removed button retained input state");
}

void toggleProposesThroughState() {
    auto tree = ComponentTree::create().value();
    check(tree->commit(std::array{ComponentSpec{std::nullopt, 1, 0}}) == 1, "Toggle fixture failed to mount");
    const auto mounted = tree->snapshot().value();
    const auto target = mounted.components.front().handle;
    auto input = InputDispatcher::create(*tree).value();
    auto store = StateStore::create(*tree).value();
    bool allow_on{};
    const auto field = store->define(false, [&](const StateValue& value) { return !std::get<bool>(value) || allow_on; }).value();
    Toggle toggle(*input, target);
    check(toggle.setEnabled(true).has_value() && input->setFocus(target).has_value(), "Toggle could not acquire focus");
    std::optional<ErrorCode> failure;
    check(input->setHandler(target, [&](const RoutedEvent& event) noexcept -> EventReply {
        const auto current = store->read(field);
        if (!current) { failure = current.error(); return {}; }
        const auto action = toggle.handle(event, std::get<bool>(*current));
        if (!action) { failure = action.error(); return {}; }
        if (action->proposed) {
            const auto committed = store->transact(std::array{StateWrite{field, *action->proposed}});
            failure = committed ? std::nullopt : std::optional{committed.error()};
        }
        return action->reply;
    }).has_value(), "Toggle handler failed to bind");
    const auto press = [&] { return input->dispatchKey({KeyAction::down, {space_key}})->handled; };
    check(press() && failure == ErrorCode::invalid_argument && store->read(field) == StateValue{false},
          "Rejected toggle proposal leaked into state");
    allow_on = true;
    check(press() && !failure && store->read(field) == StateValue{true} && press() &&
          !failure && store->read(field) == StateValue{false}, "Accepted toggle proposals did not alternate");
}
} // namespace

int main() {
    try {
        styledTextUsesRenderValidation();
        buttonGestureAndFocus();
        toggleProposesThroughState();
    } catch (const std::exception& failure) {
        std::cerr << failure.what() << '\n';
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}

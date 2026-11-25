#include <graphics-ui/core/controls.hpp>
#include <graphics-ui/core/state_store.hpp>

#include <array>
#include <cstdlib>
#include <iostream>
#include <limits>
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

void sliderTrackAndKeyboard() {
    auto tree = ComponentTree::create().value();
    check(tree->commit(std::array{ComponentSpec{std::nullopt, 1, 0}}) == 1, "Slider fixture failed to mount");
    const auto snapshot = tree->snapshot().value();
    const auto target = snapshot.components.front().handle;
    auto input = InputDispatcher::create(*tree).value();
    Slider slider(*input, target);
    check(slider.setEnabled(true).has_value(), "Slider could not register focus");
    std::int32_t current = 0;
    SliderRange range{-10, 11, 5};
    std::optional<ErrorCode> failure;
    check(input->setHandler(target, [&](const RoutedEvent& event) noexcept -> EventReply {
        const auto action = slider.handle(event, {10, 0, 100, 20}, range, current);
        if (!action) { failure = action.error(); return {}; }
        if (action->proposed) current = *action->proposed;
        return action->reply;
    }).has_value(), "Slider could not bind");
    const auto send = [&](PointerAction action, double x, std::optional<ComponentHandle> hit = {}) {
        return input->dispatchPointer({action, pointer, x, 5, PointerButton::primary}, hit).value().handled;
    };
    const auto key = [&](KeyCode code, bool repeat = false) {
        return input->dispatchKey({KeyAction::down, {code}, repeat}).value().handled;
    };
    check(send(PointerAction::down, 35, target) && current == -5 && send(PointerAction::move, 150) &&
          current == 11 && send(PointerAction::up, -10) && current == -10 && !input->capturedPointer(pointer).value(),
          "Slider did not snap or clamp the captured track");
    check(key(end_key) && current == 11 && key(left_key) && current == 10 && key(right_key, true) && current == 11 &&
          key(home_key) && current == -10 && key(down_key) && current == -10, "Slider lost an endpoint or a keyboard step");
    check(send(PointerAction::down, 80, target) && current == 5 && send(PointerAction::cancel, 200) &&
          current == 5, "Slider applied the coordinate from a canceled gesture");
    range.step = 0;
    check(!key(right_key) && failure == ErrorCode::invalid_argument && current == 5, "Slider accepted a zero step");
    range = {std::numeric_limits<std::int32_t>::min(), std::numeric_limits<std::int32_t>::max(), 1};
    current = range.minimum;
    check(key(right_key) && current == range.minimum + 1 && key(end_key) && current == range.maximum &&
          key(right_key) && current == range.maximum, "Slider overflowed the full signed range");
    check(slider.setEnabled(false).has_value() && !key(left_key) && !send(PointerAction::down, 60, target),
          "Disabled slider accepted input");
}

void comboSelectionAndFocus() {
    auto tree = ComponentTree::create().value();
    const std::array<ComponentSpec, 2> specs{{{std::nullopt, 1, 0}, {0, 2, 1}}};
    check(tree->commit(specs) == 1, "ComboBox fixture failed to mount");
    const auto snapshot = tree->snapshot().value();
    const auto target = snapshot.components[1].handle;
    auto input = InputDispatcher::create(*tree).value();
    ComboBox combo(*input, target);
    check(combo.setEnabled(true).has_value() && input->setFocus(target).has_value(), "ComboBox could not focus");
    std::optional<std::size_t> selection = 1;
    std::optional<std::size_t> item_hit;
    std::optional<ErrorCode> failure;
    check(input->setHandler(target, [&](const RoutedEvent& event) noexcept -> EventReply {
        const auto action = combo.handle(event, 3, selection, item_hit);
        if (!action) { failure = action.error(); return {}; }
        if (action->proposed) selection = action->proposed;
        return action->reply;
    }).has_value(), "ComboBox could not bind");
    const auto key = [&](KeyCode code, bool repeat = false) {
        return input->dispatchKey({KeyAction::down, {code}, repeat}).value().handled;
    };
    const auto click = [&] {
        const auto down = input->dispatchPointer({PointerAction::down, pointer, 0, 0, PointerButton::primary}, target);
        const auto up = input->dispatchPointer({PointerAction::up, pointer, 0, 0, PointerButton::primary}, target);
        return down && up && down->handled && up->handled;
    };
    check(key(space_key) && combo.highlighted() == std::size_t{1} && key(space_key, true) &&
          key(down_key) && combo.highlighted() == std::size_t{2} && selection == 1 &&
          key(home_key) && key(enter_key) && selection == 0 && !combo.highlighted().value(),
          "ComboBox committed a preview or mishandled a repeated activation");
    check(key(end_key) && combo.highlighted() == std::size_t{2} && key(escape_key) && selection == 0 &&
          !combo.highlighted().value() && !key(escape_key), "ComboBox did not cancel its pending selection");
    check(click() && combo.highlighted() == std::size_t{0}, "Pointer did not open ComboBox");
    item_hit = 2;
    check(click() && selection == 2 && !combo.highlighted().value(), "Pointer row did not commit the option");
    item_hit.reset();
    check(click() && input->setFocus({}).has_value() && input->setFocus(target).has_value() &&
          !combo.highlighted().value(), "ComboBox reopened a list from a prior focus lease");
    item_hit = 3;
    check(!key(enter_key) && failure == ErrorCode::invalid_argument && selection == 2,
          "ComboBox accepted an invalid row index");
    check(combo.setEnabled(false).has_value() && !combo.highlighted().value() && !key(space_key) &&
          !click() && selection == 2, "Disabled ComboBox did not close and ignore input");
}

void textInputValidatesHostSession() {
    auto tree = ComponentTree::create().value();
    std::array<ComponentSpec, 2> specs{{{std::nullopt, 1, 0}, {0, 2, 1}}};
    check(tree->commit(specs) == 1, "TextInput fixture failed to mount");
    const auto snapshot = tree->snapshot().value();
    const auto target = snapshot.components[1].handle;
    auto input = InputDispatcher::create(*tree).value();
    TextInput text(*input, target, 8);
    check(text.setEnabled(true).has_value() && !text.beginInput().value(), "Unfocused TextInput issued a session");
    check(input->setHandler(target, [&](const RoutedEvent& event) noexcept {
        return text.handle(event).value_or(EventReply{});
    }).has_value(), "TextInput could not bind");
    check(input->dispatchPointer({PointerAction::down, pointer, 0, 0, PointerButton::primary}, target)->handled &&
          input->dispatchPointer({PointerAction::up, pointer, 0, 0, PointerButton::primary}, target)->handled,
          "TextInput pointer did not focus");
    const auto session = text.beginInput().value().value();
    constexpr std::string_view utf8 = "\xED\x95\x9C\xF0\x9F\x99\x82";
    check(text.commit(session, utf8) == utf8 && text.commit(session, "") == std::string_view{} &&
          text.commit(session, "\xED\xA0\x80") == std::unexpected(ErrorCode::invalid_argument) &&
          text.commit(session, "line\nbreak") == std::unexpected(ErrorCode::limit_exceeded) &&
          text.commit(session, "a\rb") == std::unexpected(ErrorCode::invalid_argument) &&
          text.commit(session, "a\xe2\x80\xa8" "b") == std::unexpected(ErrorCode::invalid_argument) &&
          text.commit(session, std::string_view("a\0b", 3)) == std::unexpected(ErrorCode::invalid_argument),
          "TextInput did not validate UTF-8, single-line boundaries or byte limit");
    check(input->setFocus(target).has_value() && text.beginInput().value() == session,
          "TextInput restarted an unchanged focus");
    auto foreign = InputDispatcher::create(*tree).value();
    TextInput other(*foreign, target);
    check(other.setEnabled(true).has_value() && foreign->setFocus(target).has_value() &&
          other.commit(session, "name") == std::unexpected(ErrorCode::stale_handle),
          "TextInput accepted a session from another dispatcher");
    const auto foreign_session = other.beginInput().value().value();
    check(other.setEnabled(false).has_value() && !other.beginInput().value() &&
          other.commit(foreign_session, "name") == std::unexpected(ErrorCode::stale_handle),
          "Disabled TextInput accepted a session");
    check(input->setFocus({}).has_value() && input->setFocus(target).has_value() &&
          text.commit(session, "name") == std::unexpected(ErrorCode::stale_handle),
          "TextInput accepted input after focus departed and returned");
    const auto visible = text.beginInput().value().value();
    specs[1].visible = false;
    check(tree->commit(specs) == 2 && !text.beginInput().value() &&
          text.commit(visible, "name") == std::unexpected(ErrorCode::stale_handle) && text.setEnabled(false).has_value(),
          "Hidden or disabled TextInput retained a session");
}

void textInputEditsGraphemesAndHistory() {
    using Action = TextEditAction;
    auto tree = ComponentTree::create().value();
    const std::array specs{ComponentSpec{std::nullopt, 1, 1}};
    check(tree->commit(specs) == 1, "Editing fixture failed to mount");
    const auto target = tree->snapshot()->components.front().handle;
    auto input = InputDispatcher::create(*tree).value();
    TextInput editor(*input, target, 128);
    check(editor.setEnabled(true).has_value() && input->setFocus(target).has_value(), "Editing fixture failed to focus");
    const auto session = editor.beginInput()->value();
    const std::string combining = "e\xcc\x81";
    const std::string emoji = "\xf0\x9f\x91\xa9\xe2\x80\x8d\xf0\x9f\x92\xbb";
    const std::string indic = "\u0915\u094d\u0937\u093f";
    const std::string original = "A" + combining + emoji + indic + "\u05e9\u05dc";
    std::string host, clipboard;
    unsigned writes{};
    bool reject{}, fail_clipboard{};
    TextEditCallbacks callbacks{
        [&](std::string_view value) -> Result<void> {
            ++writes;
            check(editor.edit(session, {Action::select_all}) == std::unexpected(ErrorCode::busy), "Reentrant edit ran during publication");
            if (reject) return std::unexpected(ErrorCode::limit_exceeded);
            host.assign(value);
            return {};
        },
        [&]() -> Result<std::string> { return clipboard; },
        [&](std::string_view value) -> Result<void> {
            if (fail_clipboard) return std::unexpected(ErrorCode::busy);
            clipboard.assign(value);
            return {};
        },
    };
    check(input->setHandler(target, [&](const RoutedEvent& event) noexcept {
        return editor.handle(event, callbacks).value_or(EventReply{});
    }).has_value(), "Text edit handler failed to bind");
    const auto key = [&](KeyCode code, KeyModifiers modifiers = KeyModifiers::none, bool repeat = false) {
        return input->dispatchKey({KeyAction::down, {code, modifiers}, repeat})->handled;
    };
    const auto edit = [&](Action action, std::string_view value = {}) { return editor.edit(session, {action, value}, callbacks); };
    const auto select = [&](std::size_t anchor, std::size_t caret) { return editor.setSelection(session, {anchor, caret}); };

    check(edit(Action::replace_all, original) == true && editor.text() == host, "Text did not publish through the host");
    check(key(home_key) && key(right_key) && editor.selection() == TextSelection{1, 1} &&
          key(right_key, KeyModifiers::shift) && editor.selection() == TextSelection{1, 4} &&
          key(right_key, KeyModifiers::shift, true) && editor.selection() == TextSelection{1, 15} &&
          select(2, 15) == std::unexpected(ErrorCode::invalid_argument) && editor.selection() == TextSelection{1, 15},
          "Movement or extension split a grapheme");
    check(key('C', KeyModifiers::control) && clipboard == combining + emoji && editor.text() == original && writes == 1,
          "Copy mutated the underlying value or split a cluster");
    fail_clipboard = true;
    check(edit(Action::cut) == std::unexpected(ErrorCode::busy) && editor.text() == original &&
          editor.selection() == TextSelection{1, 15} && writes == 1, "Clipboard failure changed a cut");
    fail_clipboard = false;
    check(key('X', KeyModifiers::control) && editor.text() == "A" + indic + "\u05e9\u05dc" &&
          editor.selection() == TextSelection{1, 1}, "Cut did not remove the selected range");
    check(key('X', KeyModifiers::control, true) && editor.text() == host && clipboard == combining + emoji,
          "Repeating the clipboard shortcut changed the buffer");
    check(key('V', KeyModifiers::control) && editor.text() == original && editor.selection() == TextSelection{15, 15},
          "Paste did not restore the selected graphemes at the caret");
    check(key(delete_key) && editor.text() == "A" + combining + emoji + "\u05e9\u05dc" &&
          key(backspace_key) && editor.text() == "A" + combining + "\u05e9\u05dc",
          "Delete split an Indic conjunct or an emoji ZWJ sequence");
    check(key('Z', KeyModifiers::control) && editor.text() == "A" + combining + emoji + "\u05e9\u05dc" &&
          editor.selection() == TextSelection{15, 15} && key('Z', KeyModifiers::control | KeyModifiers::shift) &&
          editor.selection() == TextSelection{4, 4}, "Undo or redo did not restore the respective selection");
    check(key('Z', KeyModifiers::control) && key(home_key) && key('Y', KeyModifiers::control) &&
          editor.text() == "A" + combining + "\u05e9\u05dc", "Caret movement discarded redo");
    check(key('Z', KeyModifiers::control) && edit(Action::replace_selection, "x") == true &&
          edit(Action::redo) == false, "A new edit did not invalidate redo");

    check(key('A', KeyModifiers::control) && editor.selection().caret == editor.text().size(), "Select All missed the whole value");
    const auto before = host;
    const auto prior_selection = editor.selection();
    reject = true;
    check(edit(Action::replace_selection, "Rejected") == std::unexpected(ErrorCode::limit_exceeded) &&
          edit(Action::undo) == std::unexpected(ErrorCode::limit_exceeded) && host == before &&
          editor.text() == before && editor.selection() == prior_selection, "Host rejection changed text, history or selection");
    reject = false;
    for (const std::string malformed : {std::string("\xed\xa0\x80"), std::string("line\n"), std::string(129, 'x')}) {
        clipboard = malformed;
        check(!edit(Action::paste) && editor.text() == before && editor.selection() == prior_selection, "Invalid paste changed the selection");
    }
    clipboard.clear();
    check(edit(Action::paste) == false && editor.selection() == prior_selection, "Empty clipboard deleted a selection");
    check(edit(Action::undo) == true && editor.text() == "A" + combining + emoji + "\u05e9\u05dc",
          "A rejected edit disturbed the existing undo record");

    check(editor.setText("\xcc\x81" "b").has_value() && select(0, 0) == true &&
          editor.edit(session, {Action::replace_selection, "e"}) == true &&
          editor.text() == combining + "b" && editor.selection() == TextSelection{3, 3},
          "Caret stopped inside a cluster formed across an insertion");
    check(editor.setText("").has_value() && editor.edit(session, {Action::undo}) == false, "External reset kept stale history");
    for (int i = 0; i != 34; ++i)
        check(editor.edit(session, {Action::replace_selection, "x"}) == true, "History fixture could not type");
    for (int i = 0; i != 32; ++i)
        check(editor.edit(session, {Action::undo}) == true, "Undo history was shorter than its limit");
    check(editor.edit(session, {Action::undo}) == false && editor.text() == "xx", "Undo history exceeded its limit");
    check(input->setFocus({}).has_value() && input->setFocus(target).has_value() &&
          select(0, 0) == std::unexpected(ErrorCode::stale_handle) && edit(Action::paste) == std::unexpected(ErrorCode::stale_handle),
          "An old focus session was allowed to change the buffer");
}
} // namespace

int main() {
    try {
        styledTextUsesRenderValidation();
        buttonGestureAndFocus();
        toggleProposesThroughState();
        sliderTrackAndKeyboard();
        comboSelectionAndFocus();
        textInputValidatesHostSession();
        textInputEditsGraphemesAndHistory();
    } catch (const std::exception& failure) {
        std::cerr << failure.what() << '\n';
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}

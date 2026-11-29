#include <graphics-ui/core/application_host.hpp>

#include <array>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <thread>

using namespace graphics_ui::core;

namespace {
unsigned checks{};
void check(bool condition, const char* reason) {
    ++checks;
    if (!condition) throw std::runtime_error(reason);
}
template<class T> T require(Result<T> result) {
    if (!result) throw std::runtime_error("Unexpected Core error");
    return std::move(*result);
}
void require(Result<void> result) {
    if (!result) throw std::runtime_error("Unexpected Core error");
}

static_assert(keyCode(LogicalKey::backspace) == backspace_key);
static_assert(keyCode(LogicalKey::enter) == enter_key);
static_assert(keyCode(LogicalKey::escape) == escape_key);
static_assert(keyCode(LogicalKey::space) == space_key);
static_assert(keyCode(LogicalKey::end) == end_key);
static_assert(keyCode(LogicalKey::home) == home_key);
static_assert(keyCode(LogicalKey::left) == left_key);
static_assert(keyCode(LogicalKey::up) == up_key);
static_assert(keyCode(LogicalKey::right) == right_key);
static_assert(keyCode(LogicalKey::down) == down_key);
static_assert(keyCode(LogicalKey::delete_key) == delete_key);
static_assert(keyCode(LogicalKey::s) == 'S');

struct Window {
    explicit Window(ApplicationHost& host, HostWindowMetrics metrics) : host(host) {
        HostWindowCallbacks callbacks;
        callbacks.hit_test = [this](LayoutPoint point) {
            hit_point = point;
            ++hit_calls;
            if (foreign_hit) return foreign_hit;
            if (point.x < 0 || point.y < 0 || point.x >= 200 || point.y >= 100) return std::optional<ComponentHandle>{};
            return std::optional{point.x < 100 ? text_handle : button_handle};
        };
        callbacks.scroll = [this](const HostScrollEvent& event) -> Result<bool> {
            last_scroll = event;
            ++scrolls;
            return true;
        };
        callbacks.text = [this](const HostTextEvent& event) -> Result<void> {
            ++text_events;
            reentry_blocked = this->host.closeWindow(handle) == std::unexpected(ErrorCode::busy);
            if (event.action == HostTextAction::cancel) {
                preview.clear();
                feedback.clear();
                ++cancels;
                if (reject_cancel) return std::unexpected(ErrorCode::evaluation_failed);
                return {};
            }
            if (event.target != text_handle) return std::unexpected(ErrorCode::invalid_argument);
            if (event.action == HostTextAction::start) {
                ++starts;
                feedback.clear();
                return {};
            }
            if (event.action == HostTextAction::update) {
                preview = event.utf8;
                cursor = event.selection;
                feedback.assign(event.feedback.begin(), event.feedback.end());
                return {};
            }
            if (reject_publication) return std::unexpected(ErrorCode::evaluation_failed);
            const auto session = text->beginInput();
            if (!session || !*session) return std::unexpected(ErrorCode::stale_handle);
            auto edited = text->edit(**session, {TextEditAction::replace_selection, event.utf8});
            if (!edited) return std::unexpected(edited.error());
            preview.clear();
            feedback.clear();
            ++commits;
            return {};
        };
        callbacks.read_clipboard = [this]() -> Result<std::string> {
            ++clipboard_reads;
            return clipboard;
        };
        callbacks.write_clipboard = [this](std::string_view value) -> Result<void> {
            clipboard_recursion_blocked = this->host.readClipboard(handle) == std::unexpected(ErrorCode::busy);
            clipboard = value;
            ++clipboard_writes;
            return {};
        };
        handle = require(host.openWindow(metrics, std::move(callbacks)));
        auto context = require(host.context(handle));
        input = &context.input;
        tree = &context.tree;
        require(tree->commit(std::array<ComponentSpec, 3>{{{std::nullopt, 1, 1}, {0, 2, 2}, {0, 3, 3}}}));
        const auto mounted = require(tree->snapshot());
        text_handle = mounted.components[1].handle;
        button_handle = mounted.components[2].handle;
        text = std::make_unique<TextInput>(*input, text_handle);
        button = std::make_unique<Button>(*input, button_handle);
        require(text->setEnabled(true));
        require(button->setEnabled(true));
        require(text->setText("base"));

        require(input->setHandler(text_handle, [this](const RoutedEvent& event) noexcept {
            TextEditCallbacks callbacks;
            callbacks.read_clipboard = [this] { return this->host.readClipboard(handle); };
            callbacks.write_clipboard = [this](std::string_view value) { return this->host.writeClipboard(handle, value); };
            auto reply = text->handle(event, callbacks);
            if (!reply) { callback_error = true; return EventReply{}; }
            return *reply;
        }));
        require(input->setHandler(button_handle, [this](const RoutedEvent& event) noexcept {
            if (const auto* pointer = std::get_if<PointerEvent>(&event.input)) {
                last_pointer = *pointer;
                if (pointer->action == PointerAction::cancel) ++pointer_cancels;
            }
            auto action = button->handle(event);
            if (!action) { callback_error = true; return EventReply{}; }
            if (action->activated) ++activations;
            return action->reply;
        }));
        require(input->setShortcut(button_handle, {keyCode(LogicalKey::s), KeyModifiers::control},
            [this](const KeyEvent&) noexcept { ++shortcuts; return true; }));
    }

    void focusText() { require(host.setFocused(handle, true)); require(input->setFocus(text_handle)); }

    ApplicationHost& host;
    HostWindowHandle handle;
    InputDispatcher* input{};
    ComponentTree* tree{};
    ComponentHandle text_handle, button_handle;
    std::unique_ptr<TextInput> text;
    std::unique_ptr<Button> button;
    std::optional<ComponentHandle> foreign_hit;
    LayoutPoint hit_point;
    HostScrollEvent last_scroll;
    PointerEvent last_pointer;
    TextSelection cursor;
    std::string preview, clipboard;
    std::vector<TextFeedbackSpan> feedback;
    unsigned hit_calls{}, scrolls{}, text_events{}, starts{}, commits{}, cancels{}, activations{}, shortcuts{};
    unsigned clipboard_reads{}, clipboard_writes{}, pointer_cancels{};
    bool reentry_blocked{}, clipboard_recursion_blocked{}, reject_publication{}, reject_cancel{}, callback_error{};
};

void verifyHost() {
    auto host = require(ApplicationHost::create());
    auto other_host = require(ApplicationHost::create());
    Window first(*host, {800, 600, 2.0, false});
    Window second(*host, {600, 450, 1.25, false});
    const auto foreign = require(other_host->openWindow({100, 100, 1, false}));
    check(first.handle != second.handle && first.handle != foreign, "Window generations aliased");
    check(host->context(foreign) == std::unexpected(ErrorCode::stale_handle), "Foreign window accepted");
    check(host->openWindow({0, 100, 1, false}) == std::unexpected(ErrorCode::invalid_argument), "Zero extent accepted");
    check(host->openWindow({100, 100, std::numeric_limits<double>::infinity(), false}) ==
        std::unexpected(ErrorCode::invalid_argument), "Infinite DPI accepted");
    check(require(host->toLogical(first.handle, {-10, 8})) == LayoutPoint{-5, 4}, "DPI conversion incorrect");
    const auto initial = require(host->state(first.handle));
    check(host->setMetrics(first.handle, {800, 600, 0, false}) == std::unexpected(ErrorCode::invalid_argument) &&
        require(host->state(first.handle)).revision == initial.revision, "Rejected metrics changed revision");

    first.focusText();
    check(require(host->state(first.handle)).focused && !require(host->state(second.handle)).focused, "Initial focus wrong");
    check(host->key(second.handle, {KeyAction::down, {keyCode(LogicalKey::a)}}) ==
        std::unexpected(ErrorCode::invalid_argument), "Inactive window accepted key");
    check(!isLogicalKey(0) && !isLogicalKey(255) && isLogicalKey(keyCode(LogicalKey::f24)), "Logical key validity wrong");
    check(host->key(first.handle, {KeyAction::down, {255}}) == std::unexpected(ErrorCode::invalid_argument), "Unknown key routed");
    check(host->key(first.handle, {KeyAction::up, {keyCode(LogicalKey::a)}, true}) ==
        std::unexpected(ErrorCode::invalid_argument), "Repeat key-up routed");

    require(host->commitText(first.handle, "🙂"));
    check(first.text->text() == "base🙂" && first.commits == 1 && first.reentry_blocked, "Direct text commit or callback guard failed");
    const auto composition = require(host->beginComposition(first.handle));
    require(host->updateComposition(first.handle, composition, "한글", {3, 6}));
    check(first.preview == "한글" && first.cursor == TextSelection{3, 6} && first.text->text() == "base🙂", "Preview edited model");
    const std::array<TextFeedbackSpan, 2> styled{{{0, 3, TextFeedbackStyle::underline},
        {3, 6, TextFeedbackStyle::highlight | TextFeedbackStyle::primary}}};
    require(host->updateComposition(first.handle, composition, "한글", {3, 6}, styled));
    check(first.feedback == std::vector(styled.begin(), styled.end()) && first.text->text() == "base🙂",
        "Feedback did not preserve preview/model");
    check(require(projectTextFeedback("e\xcc\x81Z", 1, 2,
        std::array{TextFeedbackSpan{0, 2, TextFeedbackStyle::reverse}})) ==
        std::vector{TextFeedbackSpan{0, 3, TextFeedbackStyle::reverse}}, "Projection split a cross-boundary grapheme");
    check(projectTextFeedback("e\xcc\x81Z", 2, 0, {}) == std::unexpected(ErrorCode::invalid_argument),
        "Projection accepted interior preedit offset");
    const auto event_count = first.text_events;
    check(host->updateComposition(first.handle, composition, "한글", {1, 3}) ==
        std::unexpected(ErrorCode::invalid_argument) && first.text_events == event_count, "Interior UTF-8 offset accepted");
    for (const auto& invalid : std::array<std::array<TextFeedbackSpan, 2>, 6>{{
            {{{0, 3, TextFeedbackStyle::underline}, {2, 6, TextFeedbackStyle::primary}}},
            {{{0, 1, TextFeedbackStyle::underline}, {3, 6, TextFeedbackStyle::primary}}},
            {{{0, 3, TextFeedbackStyle::none}, {3, 6, TextFeedbackStyle::primary}}},
            {{{0, 3, static_cast<TextFeedbackStyle>(128)}, {3, 6, TextFeedbackStyle::primary}}},
            {{{3, 6, TextFeedbackStyle::underline}, {0, 3, TextFeedbackStyle::primary}}},
            {{{0, 3, TextFeedbackStyle::underline}, {6, 7, TextFeedbackStyle::primary}}},
        }}) {
        check(host->updateComposition(first.handle, composition, "한글", {3, 6}, invalid) ==
            std::unexpected(ErrorCode::invalid_argument) && first.text_events == event_count &&
            first.feedback == std::vector(styled.begin(), styled.end()), "Invalid feedback published or replaced prior state");
    }
    check(host->commitComposition(first.handle, composition, "\xF0\x80\x80\x80") ==
        std::unexpected(ErrorCode::invalid_argument), "Malformed UTF-8 accepted");
    check(host->commitText(first.handle, "x") == std::unexpected(ErrorCode::busy) &&
        host->key(first.handle, {KeyAction::down, {backspace_key}}) == std::unexpected(ErrorCode::busy),
        "Native key/text bypassed active composition");
    first.reject_publication = true;
    check(host->commitComposition(first.handle, composition, "한글") == std::unexpected(ErrorCode::evaluation_failed) &&
        first.preview == "한글" && first.text->text() == "base🙂" &&
        first.feedback == std::vector(styled.begin(), styled.end()), "Failed publication changed preview/model");
    first.reject_publication = false;
    require(host->commitComposition(first.handle, composition, "한글"));
    check(first.text->text() == "base🙂한글" && first.preview.empty() && first.feedback.empty() &&
        host->commitComposition(first.handle, composition, "again") == std::unexpected(ErrorCode::stale_handle), "Composition committed twice");

    const auto invalidated = require(host->beginComposition(first.handle));
    require(host->updateComposition(first.handle, invalidated, "x", {1, 1},
        std::array{TextFeedbackSpan{0, 1, TextFeedbackStyle::reverse}}));
    require(first.input->setFocus(first.button_handle));
    require(first.input->setFocus(first.text_handle));
    require(host->synchronizeInput(first.handle));
    check(first.preview.empty() && first.feedback.empty() && first.cancels == 1, "Frame synchronization left invalid composition preview");
    check(host->commitComposition(first.handle, invalidated, "bad") == std::unexpected(ErrorCode::stale_handle) &&
        first.preview.empty() && first.cancels == 1, "Blur/refocus revived stale IME");
    const auto newer = require(host->beginComposition(first.handle));
    check(newer != invalidated && host->cancelComposition(first.handle, invalidated) == std::unexpected(ErrorCode::stale_handle),
        "Old token cancelled new composition");
    require(host->cancelComposition(first.handle, newer));

    // Native clipboard callbacks must be usable inside a routed TextInput edit
    // but recursive clipboard invocation is rejected.
    require(host->writeClipboard(first.handle, "붙여넣기"));
    require(host->key(first.handle, {KeyAction::down, {keyCode(LogicalKey::a), KeyModifiers::control}}));
    require(host->key(first.handle, {KeyAction::down, {keyCode(LogicalKey::v), KeyModifiers::control}}));
    check(first.text->text() == "붙여넣기" && first.clipboard_reads == 1 && !first.callback_error, "Routed paste failed");
    require(host->key(first.handle, {KeyAction::down, {keyCode(LogicalKey::a), KeyModifiers::control}}));
    require(host->key(first.handle, {KeyAction::down, {keyCode(LogicalKey::c), KeyModifiers::control}}));
    check(first.clipboard == "붙여넣기" && first.clipboard_writes == 2 && first.clipboard_recursion_blocked, "Routed copy failed");
    check(host->writeClipboard(first.handle, std::string_view("a\0b", 3)) == std::unexpected(ErrorCode::invalid_argument),
        "Embedded NUL clipboard accepted");
    first.clipboard = "\xff";
    check(host->readClipboard(first.handle) == std::unexpected(ErrorCode::invalid_argument), "Invalid clipboard read accepted");

    check(require(host->key(first.handle, {KeyAction::down, {keyCode(LogicalKey::tab)}})).target == first.button_handle,
        "Tab focus traversal failed");
    check(require(host->key(first.handle, {KeyAction::down, {keyCode(LogicalKey::s), KeyModifiers::control}})).handled &&
        first.shortcuts == 1, "Legacy shortcut did not route");
    check(require(host->key(first.handle, {KeyAction::down, {keyCode(LogicalKey::tab), KeyModifiers::shift}})).target ==
        first.text_handle, "Reverse Tab traversal failed");

    require(host->pointer(first.handle, {PointerAction::down, 7, 300, 60, PointerButton::primary}));
    check(first.hit_point == LayoutPoint{150, 30} && require(first.input->capturedPointer(7)) == first.button_handle,
        "Physical pointer/capture mismatch");
    require(host->pointer(first.handle, {PointerAction::move, 7, 600, 60, PointerButton::none}));
    check(first.last_pointer.x == 300 && first.last_pointer.y == 30, "Captured pointer coordinates not converted");
    const auto scroll = HostScrollEvent{{300, 60}, 12, -22, HostScrollUnit::pixel, KeyModifiers::shift};
    check(require(host->scroll(first.handle, scroll)) && first.last_scroll.position == LayoutPoint{150, 30} &&
        first.last_scroll.delta_x == 6 && first.last_scroll.delta_y == -11 && first.last_scroll.hit == first.button_handle,
        "Pixel scroll boundary incorrect");
    check(host->scroll(first.handle, {{300, 60}, std::numeric_limits<double>::infinity(), 0, HostScrollUnit::pixel}) ==
        std::unexpected(ErrorCode::invalid_argument) && first.scrolls == 1, "Invalid scroll dispatched");
    auto forged_scroll = scroll;
    forged_scroll.hit = second.text_handle;
    check(host->scroll(first.handle, forged_scroll) == std::unexpected(ErrorCode::invalid_argument) &&
        first.scrolls == 1, "Caller supplied scroll hit accepted");
    require(host->scroll(second.handle, {{50, 25}, 0, 3, HostScrollUnit::line}));
    check(second.last_scroll.position == LayoutPoint{40, 20} && second.last_scroll.delta_y == 3 && first.scrolls == 1,
        "Line scroll or window isolation incorrect");

    first.foreign_hit = second.text_handle;
    check(host->pointer(first.handle, {PointerAction::move, 7, 300, 60}) == std::unexpected(ErrorCode::stale_handle) &&
        require(first.input->capturedPointer(7)) == first.button_handle, "Foreign hit mutated capture");
    first.foreign_hit.reset();
    require(host->setFocused(second.handle, true));
    check(first.pointer_cancels == 1 && !require(first.input->capturedPointer(7)) &&
        !require(first.input->focus()) && require(host->state(second.handle)).focused &&
        !require(host->state(first.handle)).focused, "Window focus transfer left old input active");
    require(second.input->setFocus(second.text_handle));
    const auto second_composition = require(host->beginComposition(second.handle));
    require(host->updateComposition(second.handle, second_composition, "x", {0, 1}));
    require(host->setMetrics(second.handle, {0, 0, 1.25, true}));
    check(!require(host->state(second.handle)).focused && second.preview.empty() && second.cancels == 1 &&
        host->commitComposition(second.handle, second_composition, "x") == std::unexpected(ErrorCode::stale_handle),
        "Minimize preserved active composition");
    check(host->setFocused(second.handle, true) == std::unexpected(ErrorCode::invalid_argument), "Minimized window focused");
    require(host->setMetrics(second.handle, {600, 450, 1.5, false}));
    check(require(host->toLogical(second.handle, {150, 90})) == LayoutPoint{100, 60}, "Restored DPI not updated");

    bool other_thread{};
    std::thread worker([&] {
        other_thread = host->state(first.handle) == std::unexpected(ErrorCode::wrong_thread) &&
            host->closeWindow(second.handle) == std::unexpected(ErrorCode::wrong_thread);
    });
    worker.join();
    check(other_thread, "Off-thread host access accepted");
    require(host->closeWindow(first.handle));
    check(host->context(first.handle) == std::unexpected(ErrorCode::stale_handle), "Closed window revived");
    const auto replacement = require(host->openWindow({120, 80, 1, false}));
    check(replacement != first.handle, "Replacement window reused old identity");
    require(host->close());
    check(host->state(second.handle) == std::unexpected(ErrorCode::closed) && host->close().has_value(),
        "Host close was not terminal/idempotent");
}

void verifyCancellationFailure() {
    auto host = require(ApplicationHost::create());
    Window first(*host, {100, 100, 1, false});
    Window second(*host, {100, 100, 1, false});
    first.focusText();
    const auto composition = require(host->beginComposition(first.handle));
    require(host->updateComposition(first.handle, composition, "x", {1, 1}));
    first.reject_cancel = true;
    check(host->setFocused(second.handle, true) == std::unexpected(ErrorCode::evaluation_failed),
        "Native cancellation callback failure was hidden");
    check(!require(host->state(first.handle)).focused && require(host->state(second.handle)).focused &&
        !require(first.input->focus()) && first.preview.empty() &&
        host->commitComposition(first.handle, composition, "x") == std::unexpected(ErrorCode::stale_handle),
        "Failed cancellation prevented native focus transfer or revived token");
    require(second.input->setFocus(second.text_handle));
    const auto closing = require(host->beginComposition(second.handle));
    require(host->updateComposition(second.handle, closing, "y", {1, 1}));
    second.reject_cancel = true;
    check(host->closeWindow(second.handle) == std::unexpected(ErrorCode::evaluation_failed) &&
        host->state(second.handle) == std::unexpected(ErrorCode::stale_handle),
        "Failed cancel callback preserved a closed native session");
    require(host->close());
}

void verifyCancellation() {
    auto host = require(ApplicationHost::create());
    const auto window = require(host->openWindow({100, 100, 1, false}));
    auto context = require(host->context(window));
    require(context.tree.commit(std::array<ComponentSpec, 1>{{{std::nullopt, 1, 1}}}));
    const auto target = require(context.tree.snapshot()).components.front().handle;
    require(context.input.capturePointer(1, target));
    require(context.input.capturePointer(2, target));
    unsigned delivered{};
    bool recaptured{};
    require(context.input.setHandler(target, [&](const RoutedEvent& event) noexcept {
        const auto& pointer = std::get<PointerEvent>(event.input);
        if (pointer.action == PointerAction::cancel) {
            ++delivered;
            recaptured = context.input.capturePointer(1, target).has_value() &&
                context.input.capturePointer(2, target).has_value() && context.input.capturePointer(3, target).has_value();
        }
        return EventReply{true, true};
    }));
    require(host->cancelPointers(window));
    check(delivered == 1 && recaptured && !require(context.input.capturedPointer(1)) &&
        !require(context.input.capturedPointer(2)) && !require(context.input.capturedPointer(3)),
        "Capture loss delivered a new lease or left recapture active");
}
} // namespace

int main() {
    try {
        verifyHost();
        verifyCancellation();
        verifyCancellationFailure();
        std::cout << "application_host_checks=" << checks << " window_isolation=pass dpi=pass capture=pass logical_keys=pass "
                     "text_input=pass ime_tokens=pass clipboard=pass lifecycle=pass\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}

#include <graphics-ui/platform/x11_host.hpp>
#include <graphics-ui/core/text.hpp>

#include <X11/Xlib.h>
#include <X11/Xlib-xcb.h>
#include <X11/XKBlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <xcb/xcb.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <exception>
#include <limits>
#include <map>
#include <new>
#include <poll.h>
#include <bitset>
#include <thread>
#include <utility>
#include <vector>

namespace graphics_ui::x11 {
namespace {
using core::ErrorCode;
using core::Result;
using core::HostWindowHandle;
using core::LogicalKey;
using core::KeyModifiers;
using core::PointerButton;
using core::TextFeedbackSpan;
using core::TextFeedbackStyle;
template<class T> using Reply = std::unique_ptr<T, decltype(&std::free)>;
#if defined(GRAPHICSUI_X11_CALLBACK_SPOT)
constexpr bool callback_spot_supported = true;
#else
constexpr bool callback_spot_supported = false;
#endif

bool checked(xcb_connection_t* connection, xcb_void_cookie_t cookie) noexcept {
    Reply<xcb_generic_error_t> error(xcb_request_check(connection, cookie), &std::free);
    return !error && !xcb_connection_has_error(connection);
}

std::optional<LogicalKey> logicalKey(KeySym symbol) noexcept {
    if (symbol >= XK_a && symbol <= XK_z)
        return static_cast<LogicalKey>(core::keyCode(LogicalKey::a) + symbol - XK_a);
    if (symbol >= XK_A && symbol <= XK_Z)
        return static_cast<LogicalKey>(core::keyCode(LogicalKey::a) + symbol - XK_A);
    if (symbol >= XK_0 && symbol <= XK_9)
        return static_cast<LogicalKey>(core::keyCode(LogicalKey::digit0) + symbol - XK_0);
    if (symbol >= XK_F1 && symbol <= XK_F24)
        return static_cast<LogicalKey>(core::keyCode(LogicalKey::f1) + symbol - XK_F1);
    switch (symbol) {
    case XK_BackSpace: return LogicalKey::backspace;
    case XK_Tab: case XK_ISO_Left_Tab: return LogicalKey::tab;
    case XK_Return: case XK_KP_Enter: return LogicalKey::enter;
    case XK_Shift_L: case XK_Shift_R: return LogicalKey::shift;
    case XK_Control_L: case XK_Control_R: return LogicalKey::control;
    case XK_Alt_L: case XK_Alt_R: return LogicalKey::alt;
    case XK_Meta_L: case XK_Meta_R: case XK_Super_L: case XK_Super_R: return LogicalKey::meta;
    case XK_Escape: return LogicalKey::escape;
    case XK_space: return LogicalKey::space;
    case XK_Prior: case XK_KP_Prior: return LogicalKey::page_up;
    case XK_Next: case XK_KP_Next: return LogicalKey::page_down;
    case XK_End: case XK_KP_End: return LogicalKey::end;
    case XK_Home: case XK_KP_Home: return LogicalKey::home;
    case XK_Left: case XK_KP_Left: return LogicalKey::left;
    case XK_Up: case XK_KP_Up: return LogicalKey::up;
    case XK_Right: case XK_KP_Right: return LogicalKey::right;
    case XK_Down: case XK_KP_Down: return LogicalKey::down;
    case XK_Insert: case XK_KP_Insert: return LogicalKey::insert;
    case XK_Delete: case XK_KP_Delete: return LogicalKey::delete_key;
    case XK_minus: return LogicalKey::minus;
    case XK_equal: return LogicalKey::equal;
    case XK_bracketleft: return LogicalKey::left_bracket;
    case XK_bracketright: return LogicalKey::right_bracket;
    case XK_backslash: return LogicalKey::backslash;
    case XK_semicolon: return LogicalKey::semicolon;
    case XK_apostrophe: return LogicalKey::apostrophe;
    case XK_grave: return LogicalKey::grave;
    case XK_comma: return LogicalKey::comma;
    case XK_period: return LogicalKey::period;
    case XK_slash: return LogicalKey::slash;
    default: return {};
    }
}
std::optional<PointerButton> pointerButton(unsigned button) noexcept {
    switch (button) {
    case Button1: return PointerButton::primary;
    case Button2: return PointerButton::middle;
    case Button3: return PointerButton::secondary;
    case 8: return PointerButton::auxiliary1;
    case 9: return PointerButton::auxiliary2;
    default: return {};
    }
}
bool printable(std::string_view value) noexcept {
    return !value.empty() && std::ranges::none_of(value, [](unsigned char c) { return c < 32 || c == 127; });
}
Result<void> waitReadable(Display* display, std::chrono::steady_clock::time_point deadline) noexcept {
    for (;;) {
        const auto now = std::chrono::steady_clock::now();
        if (now >= deadline) return std::unexpected(ErrorCode::busy);
        const auto remaining = std::chrono::ceil<std::chrono::milliseconds>(deadline - now);
        pollfd fd{ConnectionNumber(display), POLLIN, 0};
        const int result = poll(&fd, 1, static_cast<int>(remaining.count()));
        if (result > 0) {
            if (fd.revents & (POLLERR | POLLHUP | POLLNVAL)) return std::unexpected(ErrorCode::evaluation_failed);
            return {};
        }
        if (!result) return std::unexpected(ErrorCode::busy);
        if (errno != EINTR) return std::unexpected(ErrorCode::evaluation_failed);
    }
}
struct SelectionMatch { Window requestor; Atom selection, target; };
Bool selectedReply(Display*, XEvent* event, XPointer value) noexcept {
    const auto& match = *reinterpret_cast<const SelectionMatch*>(value);
    return event->type == SelectionNotify && event->xselection.requestor == match.requestor &&
        event->xselection.selection == match.selection && event->xselection.target == match.target;
}
} // namespace

struct Host::Impl {
    struct NativeWindow {
        explicit NativeWindow(xcb_connection_t* connection) noexcept : connection(connection) {}
        ~NativeWindow() noexcept {
            suppress_callbacks = true;
            if (ic) XDestroyIC(ic);
            if (id) (void)checked(connection, xcb_destroy_window_checked(connection, id));
        }
        xcb_connection_t* connection;
        xcb_window_t id{};
        HostWindowHandle handle;
        XIC ic{};
        bool ic_focused{}, text_enabled{}, inline_preedit{}, suppress_callbacks{};
        Impl* owner{};
        std::optional<core::HostCompositionHandle> composition;
        std::optional<XPoint> last_ime_spot;
        std::u32string preedit;
        std::vector<TextFeedbackStyle> feedback;
        std::size_t caret{};
        bool protocol_active{}, done_pending{}, discard_orphan{};
        std::bitset<256> pressed;
    };
    struct Operation {
        explicit Operation(Impl& owner) noexcept : owner(owner), previous(owner.busy) { owner.busy = true; }
        ~Operation() { owner.busy = previous; }
        Impl& owner;
        bool previous;
    };

    explicit Impl(Options opts) : options(std::move(opts)) {}
    ~Impl() noexcept {
        // Destruction, unlike explicit close, does not call user callbacks.
        for (auto& [id, window] : windows) window->suppress_callbacks = true;
        common.reset();
        if (display && grabbed) XUngrabPointer(display, CurrentTime);
        windows.clear();
        if (im) XCloseIM(im);
        if (display) XCloseDisplay(display);
    }
    std::optional<ErrorCode> access(bool mutating = true) const noexcept {
        if (thread != std::this_thread::get_id()) return ErrorCode::wrong_thread;
        if (closed) return ErrorCode::closed;
        if (mutating && busy) return ErrorCode::busy;
        return {};
    }
    Result<NativeWindow*> find(HostWindowHandle handle, bool mutating = true) const noexcept {
        if (auto error = access(mutating)) return std::unexpected(*error);
        for (const auto& [id, window] : windows)
            if (window->handle == handle) return window.get();
        return std::unexpected(ErrorCode::stale_handle);
    }

    void updateModifiers() noexcept {
        alt_mask = meta_mask = 0;
        XModifierKeymap* map = XGetModifierMapping(display);
        if (!map) return;
        for (int modifier = 3; modifier < 8; ++modifier) {
            for (int i = 0; i < map->max_keypermod; ++i) {
                const auto code = map->modifiermap[modifier * map->max_keypermod + i];
                if (!code) continue;
                for (int level = 0; level < 2; ++level) {
                    const auto symbol = XkbKeycodeToKeysym(display, code, 0, level);
                    if (symbol == XK_Alt_L || symbol == XK_Alt_R) alt_mask |= 1u << modifier;
                    if (symbol == XK_Meta_L || symbol == XK_Meta_R || symbol == XK_Super_L || symbol == XK_Super_R)
                        meta_mask |= 1u << modifier;
                }
            }
        }
        XFreeModifiermap(map);
        // Meta and Alt commonly share Mod1; do not send two logical modifiers.
        meta_mask &= ~alt_mask;
    }
    KeyModifiers modifiers(unsigned state) const noexcept {
        auto result = KeyModifiers::none;
        if (state & ShiftMask) result = result | KeyModifiers::shift;
        if (state & ControlMask) result = result | KeyModifiers::control;
        if (state & alt_mask) result = result | KeyModifiers::alt;
        if (state & meta_mask) result = result | KeyModifiers::meta;
        return result;
    }

    Result<xcb_window_t> selectionOwner() const noexcept {
        Reply<xcb_get_selection_owner_reply_t> reply(
            xcb_get_selection_owner_reply(connection, xcb_get_selection_owner(connection, clipboard), nullptr), &std::free);
        if (!reply) return std::unexpected(ErrorCode::evaluation_failed);
        return reply->owner;
    }

    Result<void> writeClipboard(xcb_window_t window, std::string_view value) {
        if (value.size() > clipboard_byte_limit) return std::unexpected(ErrorCode::limit_exceeded);
        try {
            std::string next(value);
            if (!checked(connection, xcb_set_selection_owner_checked(connection, window, clipboard, XCB_CURRENT_TIME)))
                return std::unexpected(ErrorCode::evaluation_failed);
            const auto owner = selectionOwner();
            if (!owner) return std::unexpected(owner.error());
            if (*owner != window) return std::unexpected(ErrorCode::evaluation_failed);
            clipboard_owner = window;
            clipboard_text = std::move(next);
            return {};
        } catch (const std::bad_alloc&) {
            return std::unexpected(ErrorCode::out_of_memory);
        }
    }
    Result<std::string> readClipboard() {
        try {
            const auto owner = selectionOwner();
            if (!owner) return std::unexpected(owner.error());
            if (*owner == XCB_NONE) return std::string{};
            if (*owner == clipboard_owner) return clipboard_text;
            // A unique requestor XID isolates late replies after timeout.
            // Never dispatch arbitrary UI events inside a Core clipboard callback.
            NativeWindow requestor(connection);
            const auto id = xcb_generate_id(connection);
            if (!id || !checked(connection, xcb_create_window_checked(connection, 0, id, screen->root,
                0, 0, 1, 1, 0, XCB_WINDOW_CLASS_INPUT_ONLY, XCB_COPY_FROM_PARENT, 0, nullptr)))
                return std::unexpected(ErrorCode::evaluation_failed);
            requestor.id = id;
            if (!checked(connection, xcb_convert_selection_checked(connection, id, clipboard, utf8, transfer, XCB_CURRENT_TIME)))
                return std::unexpected(ErrorCode::evaluation_failed);
            SelectionMatch match{id, clipboard, utf8};
            XEvent event{};
            const auto deadline = std::chrono::steady_clock::now() + options.clipboard_timeout;
            while (!XCheckIfEvent(display, &event, selectedReply, reinterpret_cast<XPointer>(&match))) {
                auto ready = waitReadable(display, deadline);
                if (!ready) return std::unexpected(ready.error());
            }
            if (event.xselection.property != transfer) return std::unexpected(ErrorCode::evaluation_failed);
            Reply<xcb_get_property_reply_t> reply(xcb_get_property_reply(connection,
                xcb_get_property(connection, 1, id, transfer, XCB_GET_PROPERTY_TYPE_ANY, 0,
                    static_cast<std::uint32_t>((clipboard_byte_limit + 3) / 4)), nullptr), &std::free);
            if (!reply || reply->type != utf8 || reply->format != 8)
                return std::unexpected(ErrorCode::evaluation_failed); // INCR and other encodings unsupported.
            const auto size = xcb_get_property_value_length(reply.get());
            if (reply->bytes_after || size < 0 || static_cast<std::size_t>(size) > clipboard_byte_limit)
                return std::unexpected(ErrorCode::limit_exceeded);
            if (!size) return std::string{};
            return std::string(static_cast<const char*>(xcb_get_property_value(reply.get())), static_cast<std::size_t>(size));
        } catch (const std::bad_alloc&) {
            return std::unexpected(ErrorCode::out_of_memory);
        }
    }
    void serveSelection(const XSelectionRequestEvent& request) noexcept {
        xcb_selection_notify_event_t response{};
        response.response_type = XCB_SELECTION_NOTIFY;
        response.time = static_cast<xcb_timestamp_t>(request.time);
        response.requestor = static_cast<xcb_window_t>(request.requestor);
        response.selection = static_cast<xcb_atom_t>(request.selection);
        response.target = static_cast<xcb_atom_t>(request.target);
        const auto property = static_cast<xcb_atom_t>(request.property ? request.property : request.target);
        const auto owner = selectionOwner();
        if (owner && *owner == clipboard_owner && request.owner == clipboard_owner && request.selection == clipboard) {
            bool stored{};
            if (request.target == utf8) {
                stored = checked(connection, xcb_change_property_checked(connection, XCB_PROP_MODE_REPLACE,
                    response.requestor, property, utf8, 8, static_cast<std::uint32_t>(clipboard_text.size()), clipboard_text.data()));
            } else if (request.target == targets) {
                const std::array<xcb_atom_t, 2> supported{targets, utf8};
                stored = checked(connection, xcb_change_property_checked(connection, XCB_PROP_MODE_REPLACE,
                    response.requestor, property, XCB_ATOM_ATOM, 32, supported.size(), supported.data()));
            }
            if (stored) response.property = property;
        }
        // Requestor may disappear before reply. Use checked protocol requests.
        std::array<char, 32> wire{};
        static_assert(sizeof(response) <= 32);
        std::memcpy(wire.data(), &response, sizeof(response));
        (void)checked(connection, xcb_send_event_checked(connection, 0, response.requestor, XCB_EVENT_MASK_NO_EVENT, wire.data()));
    }

    void releaseGrab(xcb_window_t id) noexcept {
        if (grabbed == id) {
            XUngrabPointer(display, CurrentTime);
            grabbed = 0;
            XFlush(display);
        }
    }
    static bool editableError(ErrorCode error) noexcept {
        return error == ErrorCode::busy || error == ErrorCode::invalid_argument ||
            error == ErrorCode::stale_handle || error == ErrorCode::limit_exceeded;
    }
    void invalidatePreedit(NativeWindow& window) noexcept {
        if (window.composition || window.protocol_active || window.done_pending) window.discard_orphan = true;
        window.composition.reset();
        window.preedit.clear();
        window.feedback.clear();
        window.caret = 0;
        window.protocol_active = window.done_pending = false;
    }
    void cancelPreedit(NativeWindow& window) {
        auto token = window.composition;
        invalidatePreedit(window);
        if (!token) return;
        const auto result = common->cancelComposition(window.handle, *token);
        if (!result && !editableError(result.error())) callback_error = result.error();
        if (result) callback_event = WindowEvent{window.handle, EventKind::input, true};
    }
    void callbackFailure(NativeWindow& window, ErrorCode error) {
        cancelPreedit(window);
        window.discard_orphan = true;
        if (!editableError(error)) callback_error = error;
    }
    // The XIM character index is not a UTF-8 byte offset.
    static bool appendScalar(std::string& bytes, char32_t scalar) {
        if (!scalar || scalar > 0x10ffff || (scalar >= 0xd800 && scalar <= 0xdfff)) return false;
        if (scalar <= 0x7f) bytes.push_back(static_cast<char>(scalar));
        else if (scalar <= 0x7ff) {
            bytes.push_back(static_cast<char>(0xc0 | (scalar >> 6)));
            bytes.push_back(static_cast<char>(0x80 | (scalar & 0x3f)));
        } else if (scalar <= 0xffff) {
            bytes.push_back(static_cast<char>(0xe0 | (scalar >> 12)));
            bytes.push_back(static_cast<char>(0x80 | ((scalar >> 6) & 0x3f)));
            bytes.push_back(static_cast<char>(0x80 | (scalar & 0x3f)));
        } else {
            bytes.push_back(static_cast<char>(0xf0 | (scalar >> 18)));
            bytes.push_back(static_cast<char>(0x80 | ((scalar >> 12) & 0x3f)));
            bytes.push_back(static_cast<char>(0x80 | ((scalar >> 6) & 0x3f)));
            bytes.push_back(static_cast<char>(0x80 | (scalar & 0x3f)));
        }
        return true;
    }
    static TextFeedbackStyle mapFeedback(XIMFeedback native) noexcept {
        auto style = TextFeedbackStyle::none;
        if (native & XIMUnderline) style = style | TextFeedbackStyle::underline;
        if (native & XIMReverse) style = style | TextFeedbackStyle::reverse;
        if (native & XIMHighlight) style = style | TextFeedbackStyle::highlight;
        if (native & XIMPrimary) style = style | TextFeedbackStyle::primary;
        if (native & XIMSecondary) style = style | TextFeedbackStyle::secondary;
        if (native & XIMTertiary) style = style | TextFeedbackStyle::tertiary;
        return style;
    }

    void publishPreedit(NativeWindow& window, std::u32string next,
        std::vector<TextFeedbackStyle> feedback, std::size_t caret) {
        if (!window.composition || caret > next.size() || feedback.size() != next.size() ||
            next.size() > clipboard_byte_limit) {
            callbackFailure(window, ErrorCode::invalid_argument);
            return;
        }
        std::string utf8;
        std::vector<TextFeedbackSpan> spans;
        std::size_t offset = 0;
        for (std::size_t i = 0; i < next.size(); ++i) {
            if (i == caret) offset = utf8.size();
            const auto begin = utf8.size();
            if (!appendScalar(utf8, next[i])) { callbackFailure(window, ErrorCode::invalid_argument); return; }
            const auto style = feedback[i];
            if (style != TextFeedbackStyle::none) {
                if (!spans.empty() && spans.back().end == begin && spans.back().style == style)
                    spans.back().end = utf8.size();
                else spans.push_back({begin, utf8.size(), style});
            }
        }
        if (caret == next.size()) offset = utf8.size();
        if (utf8.size() > clipboard_byte_limit) { callbackFailure(window, ErrorCode::limit_exceeded); return; }
        const auto result = common->updateComposition(window.handle, *window.composition, utf8, {offset, offset}, spans);
        if (!result) { callbackFailure(window, result.error()); return; }
        if (!window.composition) return;
        window.preedit = std::move(next);
        window.feedback = std::move(feedback);
        window.caret = caret;
        callback_event = WindowEvent{window.handle, EventKind::input, true};
    }
    int startPreedit(NativeWindow& window) {
        cancelPreedit(window);
        const auto token = common->beginComposition(window.handle);
        if (!token) { callbackFailure(window, token.error()); return 0; }
        window.composition = *token;
        window.protocol_active = true;
        window.discard_orphan = false;
        callback_event = WindowEvent{window.handle, EventKind::input, true};
        return static_cast<int>(clipboard_byte_limit);
    }
    void drawPreedit(NativeWindow& window, const XIMPreeditDrawCallbackStruct& draw) {
        if (!window.protocol_active || !window.composition) return;
        if (draw.chg_first < 0 || draw.chg_length < 0 || draw.caret < 0 ||
            static_cast<std::size_t>(draw.chg_first) > window.preedit.size() ||
            static_cast<std::size_t>(draw.chg_length) > window.preedit.size() - draw.chg_first) {
            callbackFailure(window, ErrorCode::invalid_argument);
            return;
        }
        auto next = window.preedit;
        auto feedback = window.feedback;
        const auto* text = draw.text;
        // Null text deletes a range; null string with feedback only preserves it.
        if (!text || (text->encoding_is_wchar ? text->string.wide_char != nullptr : text->string.multi_byte != nullptr)) {
            std::u32string insertion;
            if (text) {
                if (text->encoding_is_wchar) {
                    for (unsigned i = 0; i < text->length; ++i)
                        insertion.push_back(static_cast<char32_t>(text->string.wide_char[i]));
                } else {
                    std::mbstate_t state{};
                    const char* bytes = text->string.multi_byte;
                    for (unsigned i = 0; i < text->length; ++i) {
                        wchar_t value{};
                        const auto count = std::mbrtowc(&value, bytes, MB_CUR_MAX, &state);
                        if (count == static_cast<std::size_t>(-1) || count == static_cast<std::size_t>(-2) || !count) {
                            callbackFailure(window, ErrorCode::invalid_argument);
                            return;
                        }
                        bytes += count;
                        insertion.push_back(static_cast<char32_t>(value));
                    }
                }
            }
            next.replace(draw.chg_first, draw.chg_length, insertion);
            std::vector<TextFeedbackStyle> inserted_feedback(insertion.size(), TextFeedbackStyle::none);
            if (text && text->feedback)
                for (std::size_t i = 0; i < insertion.size(); ++i) inserted_feedback[i] = mapFeedback(text->feedback[i]);
            const auto first = feedback.begin() + draw.chg_first;
            const auto position = feedback.erase(first, first + draw.chg_length);
            feedback.insert(position, inserted_feedback.begin(), inserted_feedback.end());
        } else if (text->feedback) {
            // A feedback-only XIMText applies length elements at chg_first,
            // independently of the replacement character count.
            if (text->length > feedback.size() - static_cast<std::size_t>(draw.chg_first)) {
                callbackFailure(window, ErrorCode::invalid_argument);
                return;
            }
            for (std::size_t i = 0; i < text->length; ++i)
                feedback[static_cast<std::size_t>(draw.chg_first) + i] = mapFeedback(text->feedback[i]);
        }
        publishPreedit(window, std::move(next), std::move(feedback), static_cast<std::size_t>(draw.caret));
    }
    void caretPreedit(NativeWindow& window, XIMPreeditCaretCallbackStruct& caret) {
        if (!window.protocol_active || !window.composition) return;
        auto position = window.caret;
        switch (caret.direction) {
        case XIMAbsolutePosition:
            if (caret.position >= 0 && static_cast<std::size_t>(caret.position) <= window.preedit.size())
                position = static_cast<std::size_t>(caret.position);
            break;
        case XIMForwardChar: position = std::min(position + 1, window.preedit.size()); break;
        case XIMBackwardChar: if (position) --position; break;
        case XIMLineStart: position = 0; break;
        case XIMLineEnd: position = window.preedit.size(); break;
        default: break;
        }
        publishPreedit(window, window.preedit, window.feedback, position);
        caret.position = static_cast<int>(window.caret);
    }
    void donePreedit(NativeWindow& window) {
        if (!window.protocol_active) return;
        window.protocol_active = false;
        if (!window.composition) return;
        // DONE can precede a synthetic COMMIT. Clear the preview but keep
        // the focus-bound token until the subsequent key or cancellation.
        publishPreedit(window, {}, {}, 0);
        window.done_pending = window.composition.has_value();
    }
    template<class Action> static void invokeCallback(XPointer data, Action&& action) noexcept {
        auto& window = *reinterpret_cast<NativeWindow*>(data);
        if (window.suppress_callbacks || !window.ic_focused || !window.owner->common) return;
        try {
            action(*window.owner, window);
        } catch (const std::bad_alloc&) {
            try { window.owner->cancelPreedit(window); } catch (...) {}
            window.discard_orphan = true;
            window.owner->callback_error = ErrorCode::out_of_memory;
        } catch (...) {
            try { window.owner->cancelPreedit(window); } catch (...) {}
            window.discard_orphan = true;
            window.owner->callback_error = ErrorCode::evaluation_failed;
        }
    }
    static int ximStart(XIM, XPointer data, XPointer) noexcept {
        int limit = 0;
        invokeCallback(data, [&](Impl& owner, NativeWindow& window) { limit = owner.startPreedit(window); });
        return limit;
    }
    static void ximDraw(XIM, XPointer data, XPointer call) noexcept {
        if (call) invokeCallback(data, [&](Impl& owner, NativeWindow& window) {
            owner.drawPreedit(window, *reinterpret_cast<const XIMPreeditDrawCallbackStruct*>(call));
        });
    }
    static void ximCaret(XIM, XPointer data, XPointer call) noexcept {
        if (call) invokeCallback(data, [&](Impl& owner, NativeWindow& window) {
            owner.caretPreedit(window, *reinterpret_cast<XIMPreeditCaretCallbackStruct*>(call));
        });
    }
    static void ximDone(XIM, XPointer data, XPointer) noexcept {
        invokeCallback(data, [](Impl& owner, NativeWindow& window) { owner.donePreedit(window); });
    }

    void resetIc(NativeWindow& window) noexcept {
        window.pressed.reset();
        window.last_ime_spot.reset();
        invalidatePreedit(window);
        window.suppress_callbacks = true;
        if (window.ic && window.ic_focused) {
            // Do not commit XIM's reset string into a different focus lease.
            if (auto* discarded = Xutf8ResetIC(window.ic)) XFree(discarded);
            XUnsetICFocus(window.ic);
            window.ic_focused = false;
        }
        window.suppress_callbacks = false;
    }
    Result<void> blur(NativeWindow& window) {
        resetIc(window);
        releaseGrab(window.id);
        return common->setFocused(window.handle, false);
    }
    Result<void> syncGrab(NativeWindow& window) {
        auto context = common->context(window.handle);
        if (!context) return std::unexpected(context.error());
        const auto current = context->input.capturedPointer(1);
        if (!current) return std::unexpected(current.error());
        if (!*current) { releaseGrab(window.id); return {}; }
        if (grabbed == window.id) return {};
        if (grabbed) releaseGrab(grabbed);
        const auto result = XGrabPointer(display, window.id, False, ButtonPressMask | ButtonReleaseMask | PointerMotionMask,
            GrabModeAsync, GrabModeAsync, None, None, CurrentTime);
        if (result != GrabSuccess) {
            const auto cancelled = common->cancelPointers(window.handle);
            return cancelled ? Result<void>{std::unexpected(ErrorCode::evaluation_failed)} : cancelled;
        }
        grabbed = window.id;
        return {};
    }

    Result<std::string> lookupText(NativeWindow& window, XKeyEvent& event) {
        std::array<char, 128> buffer{};
        KeySym symbol{};
        if (window.ic) {
            Status status{};
            int size = Xutf8LookupString(window.ic, &event, buffer.data(), static_cast<int>(buffer.size()), &symbol, &status);
            if (status == XBufferOverflow) {
                if (size <= 0 || static_cast<std::size_t>(size) > clipboard_byte_limit)
                    return std::unexpected(ErrorCode::limit_exceeded);
                std::vector<char> expanded(static_cast<std::size_t>(size) + 1);
                size = Xutf8LookupString(window.ic, &event, expanded.data(), static_cast<int>(expanded.size()), &symbol, &status);
                if (size < 0 || static_cast<std::size_t>(size) > expanded.size() || status == XBufferOverflow)
                    return std::unexpected(ErrorCode::evaluation_failed);
                if (status == XLookupChars || status == XLookupBoth) return std::string(expanded.data(), static_cast<std::size_t>(size));
                return std::string{};
            }
            if (size < 0 || size > static_cast<int>(buffer.size())) return std::unexpected(ErrorCode::evaluation_failed);
            if (status == XLookupChars || status == XLookupBoth) return std::string(buffer.data(), static_cast<std::size_t>(size));
            return std::string{};
        }
        // XLookupString is not a UTF-8 API. Without an XIC admit ASCII only.
        const int size = XLookupString(&event, buffer.data(), static_cast<int>(buffer.size()), &symbol, nullptr);
        if (size <= 0 || size > static_cast<int>(buffer.size())) return std::string{};
        if (std::ranges::any_of(std::span(buffer).first(static_cast<std::size_t>(size)), [](unsigned char c) { return c >= 128; }))
            return std::string{};
        return std::string(buffer.data(), static_cast<std::size_t>(size));
    }

    Result<bool> key(NativeWindow& window, XKeyEvent& event, bool down) {
        const auto state = common->state(window.handle);
        if (!state) return std::unexpected(state.error());
        if (!state->focused || state->metrics.minimized) return false;
        if (event.keycode >= window.pressed.size()) return false;
        // Xlib delivers an external XIM commit as a synthetic keycode-0
        // KeyPress. Consume its composition token before routing logical keys.
        if (window.inline_preedit && down && event.keycode == 0) {
            auto text = lookupText(window, event);
            if (!text) return std::unexpected(text.error());
            if (window.discard_orphan || !printable(*text)) return false;
            if (window.composition) {
                const auto result = common->commitComposition(window.handle, *window.composition, *text);
                if (result) {
                    window.composition.reset();
                    window.preedit.clear();
                    window.feedback.clear();
                    window.caret = 0;
                    window.done_pending = false;
                    return true;
                }
                callbackFailure(window, result.error());
                if (editableError(result.error())) return false;
                return std::unexpected(result.error());
            }
            const auto result = common->commitText(window.handle, *text);
            if (!result && editableError(result.error())) return false;
            if (!result) return std::unexpected(result.error());
            return true;
        }
        const auto symbol = XkbKeycodeToKeysym(display, static_cast<::KeyCode>(event.keycode),
            XkbGroupForCoreState(event.state), 0);
        const auto logical = logicalKey(symbol);
        if (!down) {
            if (!detectable_repeat && XEventsQueued(display, QueuedAfterReading)) {
                XEvent next{};
                XPeekEvent(display, &next);
                if (next.type == KeyPress && next.xkey.window == event.window && next.xkey.keycode == event.keycode &&
                    next.xkey.time == event.time) return false;
            }
            const bool pressed = window.pressed.test(event.keycode);
            window.pressed.reset(event.keycode);
            if (!pressed || !logical) return false;
            auto result = common->key(window.handle, {core::KeyAction::up, {core::keyCode(*logical), modifiers(event.state)}, false});
            if (!result && result.error() == ErrorCode::busy) return false;
            if (!result) return std::unexpected(result.error());
            return result->handled;
        }
        if (window.done_pending) cancelPreedit(window);
        if (window.protocol_active) return false;
        window.discard_orphan = false;
        auto text = lookupText(window, event);
        if (!text) return std::unexpected(text.error());
        const bool repeat = window.pressed.test(event.keycode);
        window.pressed.set(event.keycode);
        const auto mods = modifiers(event.state);
        if (logical) {
            const auto result = common->key(window.handle, {core::KeyAction::down, {core::keyCode(*logical), mods}, repeat});
            if (!result && result.error() == ErrorCode::busy) return false;
            if (!result) return std::unexpected(result.error());
            if (result->handled) return true;
        }
        const auto command_modifiers = KeyModifiers::control | KeyModifiers::alt | KeyModifiers::meta;
        if (!window.text_enabled || !printable(*text) ||
            (static_cast<unsigned>(mods) & static_cast<unsigned>(command_modifiers))) return false;
        const auto context = common->context(window.handle);
        if (!context) return std::unexpected(context.error());
        const auto focus = context->input.focus();
        if (!focus) return std::unexpected(focus.error());
        if (!*focus) return false;
        const auto committed = common->commitText(window.handle, *text);
        if (!committed) {
            // The window may contain focusable non-text controls, or a model
            // can reject a valid commit at its editing/length boundary. This
            // is an unhandled input receipt, not a failed native event loop.
            const auto error = committed.error();
            if (error == ErrorCode::busy || error == ErrorCode::invalid_argument ||
                error == ErrorCode::stale_handle || error == ErrorCode::limit_exceeded) return false;
            return std::unexpected(error);
        }
        return true;
    }

    Result<void> retire(xcb_window_t id, bool native_destroyed = false) {
        auto found = windows.find(id);
        if (found == windows.end()) return std::unexpected(ErrorCode::stale_handle);
        auto& window = *found->second;
        // A direct Core callback can reject close as busy. Do not tear down
        // the native window before the common generation is actually retired.
        auto result = common->closeWindow(window.handle);
        if (!result && common->state(window.handle).has_value()) return result;
        resetIc(window);
        releaseGrab(id);
        if (clipboard_owner == id) {
            clipboard_owner = 0;
            clipboard_text.clear();
        }
        if (native_destroyed) window.id = 0;
        windows.erase(found);
        return result;
    }

    Result<std::optional<WindowEvent>> route(XEvent& event) {
        if (event.type == MappingNotify) {
            XRefreshKeyboardMapping(&event.xmapping);
            updateModifiers();
            return std::optional<WindowEvent>{};
        }
        if (event.type == SelectionRequest) {
            serveSelection(event.xselectionrequest);
            return std::optional<WindowEvent>{};
        }
        if (event.type == SelectionClear) {
            const auto owner = selectionOwner();
            if (owner && *owner != clipboard_owner) {
                clipboard_owner = 0;
                clipboard_text.clear();
            }
            return std::optional<WindowEvent>{};
        }
        const auto id = static_cast<xcb_window_t>(event.type == DestroyNotify ? event.xdestroywindow.window : event.xany.window);
        const auto found = windows.find(id);
        if (found == windows.end()) return std::optional<WindowEvent>{};
        auto& window = *found->second;
        const auto handle = window.handle;
        const auto receipt = [handle](EventKind kind, bool handled = true) {
            return std::optional<WindowEvent>{WindowEvent{handle, kind, handled}};
        };
        switch (event.type) {
        case DestroyNotify: {
            const auto retired = retire(id, true);
            if (!retired) return std::unexpected(retired.error());
            return receipt(EventKind::destroyed);
        }
        case ClientMessage:
            if (event.xclient.message_type == wm_protocols && event.xclient.format == 32 &&
                static_cast<Atom>(event.xclient.data.l[0]) == wm_delete) return receipt(EventKind::close_requested);
            return std::optional<WindowEvent>{};
        case ConfigureNotify: case MapNotify: case UnmapNotify: {
            const auto previous = common->state(handle);
            if (!previous) return std::unexpected(previous.error());
            auto metrics = previous->metrics;
            if (event.type == ConfigureNotify) {
                metrics.physical_width = static_cast<std::uint32_t>(event.xconfigure.width);
                metrics.physical_height = static_cast<std::uint32_t>(event.xconfigure.height);
            } else metrics.minimized = event.type == UnmapNotify;
            if (metrics.minimized) { resetIc(window); releaseGrab(id); }
            const auto changed = common->setMetrics(handle, metrics);
            if (!changed) return std::unexpected(changed.error());
            return receipt(event.type == ConfigureNotify ? EventKind::resized :
                event.type == MapNotify ? EventKind::mapped : EventKind::unmapped);
        }
        case FocusIn: case FocusOut: {
            if (event.xfocus.mode == NotifyGrab || event.xfocus.mode == NotifyUngrab || event.xfocus.detail == NotifyInferior)
                return std::optional<WindowEvent>{};
            if (event.type == FocusOut) {
                auto result = blur(window);
                if (!result) return std::unexpected(result.error());
            } else {
                const auto state = common->state(handle);
                if (!state) return std::unexpected(state.error());
                if (state->metrics.minimized) return receipt(EventKind::focus, false);
                // Normally FocusOut arrives first. Reset other native leases
                // defensively before Core's one-focus-window transfer.
                for (auto& [other_id, other] : windows)
                    if (other_id != id) { resetIc(*other); releaseGrab(other_id); }
                const auto result = common->setFocused(handle, true);
                if (!result) return std::unexpected(result.error());
                if (window.ic && !window.ic_focused) {
                    XSetICFocus(window.ic);
                    window.ic_focused = true;
                }
            }
            return receipt(EventKind::focus);
        }
        case Expose: return receipt(EventKind::exposed);
        case KeyPress: case KeyRelease: {
            const auto result = key(window, event.xkey, event.type == KeyPress);
            if (!result) return std::unexpected(result.error());
            return receipt(EventKind::input, *result);
        }
        case ButtonPress: case ButtonRelease: case MotionNotify: {
            const auto state = common->state(handle);
            if (!state) return std::unexpected(state.error());
            if (state->metrics.minimized) return receipt(EventKind::input, false);
            const bool motion = event.type == MotionNotify;
            const auto x = motion ? event.xmotion.x : event.xbutton.x;
            const auto y = motion ? event.xmotion.y : event.xbutton.y;
            const auto mods = modifiers(motion ? event.xmotion.state : event.xbutton.state);
            const auto button = motion ? 0u : event.xbutton.button;
            if (button >= 4 && button <= 7) {
                if (event.type == ButtonRelease) return receipt(EventKind::input, false);
                const auto result = common->scroll(handle, {{double(x), double(y)},
                    button == 6 ? -1. : button == 7 ? 1. : 0., button == 4 ? -1. : button == 5 ? 1. : 0.,
                    core::HostScrollUnit::line, mods});
                if (!result) return std::unexpected(result.error());
                return receipt(EventKind::input, *result);
            }
            const auto mapped = motion ? std::optional{PointerButton::none} : pointerButton(button);
            if (!mapped) return receipt(EventKind::input, false);
            const auto action = motion ? core::PointerAction::move :
                event.type == ButtonPress ? core::PointerAction::down : core::PointerAction::up;
            auto result = common->pointer(handle, {action, 1, double(x), double(y), *mapped, mods});
            if (!result) return std::unexpected(result.error());
            const auto captured = syncGrab(window);
            if (!captured) return std::unexpected(captured.error());
            return receipt(EventKind::input, result->handled);
        }
        default: return std::optional<WindowEvent>{};
        }
    }

    const std::thread::id thread = std::this_thread::get_id();
    Options options;
    std::unique_ptr<core::ApplicationHost> common;
    Display* display{};
    xcb_connection_t* connection{};
    xcb_screen_t* screen{};
    XIM im{};
    XIMStyle im_style{}, inline_style{};
    std::optional<WindowEvent> callback_event;
    std::optional<ErrorCode> callback_error;
    xcb_atom_t wm_protocols{}, wm_delete{}, clipboard{}, utf8{}, targets{}, transfer{};
    xcb_window_t grabbed{}, clipboard_owner{};
    std::string clipboard_text;
    unsigned alt_mask{}, meta_mask{};
    bool detectable_repeat{}, busy{}, closed{};
    std::map<xcb_window_t, std::unique_ptr<NativeWindow>> windows;
};

Host::Host(std::unique_ptr<Impl> impl) noexcept : impl_(std::move(impl)) {}

Result<std::unique_ptr<Host>> Host::create(Options options) {
    if (options.display.contains('\0') || options.clipboard_timeout.count() <= 0 ||
        options.clipboard_timeout > std::chrono::seconds(5)) return std::unexpected(ErrorCode::invalid_argument);
    try {
        auto impl = std::make_unique<Impl>(std::move(options));
        auto common = core::ApplicationHost::create();
        if (!common) return std::unexpected(common.error());
        impl->common = std::move(*common);
        impl->display = XOpenDisplay(impl->options.display.empty() ? nullptr : impl->options.display.c_str());
        if (!impl->display) return std::unexpected(ErrorCode::evaluation_failed);
        impl->connection = XGetXCBConnection(impl->display);
        if (!impl->connection || xcb_connection_has_error(impl->connection)) return std::unexpected(ErrorCode::evaluation_failed);
        XSetEventQueueOwner(impl->display, XlibOwnsEventQueue);
        auto screen = xcb_setup_roots_iterator(xcb_get_setup(impl->connection));
        int index = DefaultScreen(impl->display);
        while (index-- > 0 && screen.rem) xcb_screen_next(&screen);
        if (!screen.rem) return std::unexpected(ErrorCode::evaluation_failed);
        impl->screen = screen.data;
        const auto atom = [&](const char* name) { return static_cast<xcb_atom_t>(XInternAtom(impl->display, name, False)); };
        impl->wm_protocols = atom("WM_PROTOCOLS");
        impl->wm_delete = atom("WM_DELETE_WINDOW");
        impl->clipboard = atom("CLIPBOARD");
        impl->utf8 = atom("UTF8_STRING");
        impl->targets = atom("TARGETS");
        impl->transfer = atom("GRAPHICSUI_SELECTION");
        if (!impl->wm_protocols || !impl->wm_delete || !impl->clipboard || !impl->utf8 || !impl->targets || !impl->transfer)
            return std::unexpected(ErrorCode::evaluation_failed);
        impl->updateModifiers();
        Bool supported{};
        impl->detectable_repeat = XkbSetDetectableAutoRepeat(impl->display, True, &supported) && supported;
        if (XSupportsLocale()) impl->im = XOpenIM(impl->display, nullptr, nullptr, nullptr);
        if (impl->im) {
            XIMStyles* styles{};
            if (!XGetIMValues(impl->im, XNQueryInputStyle, &styles, nullptr) && styles) {
                for (const auto candidate : std::array<XIMStyle, 2>{XIMPreeditNothing | XIMStatusNothing, XIMPreeditNone | XIMStatusNone}) {
                    for (unsigned short i = 0; i < styles->count_styles; ++i)
                        if (styles->supported_styles[i] == candidate) { impl->im_style = candidate; break; }
                    if (impl->im_style) break;
                }
                for (const auto candidate : std::array<XIMStyle, 2>{XIMPreeditCallbacks | XIMStatusNothing, XIMPreeditCallbacks | XIMStatusNone}) {
                    for (unsigned short i = 0; i < styles->count_styles; ++i)
                        if (styles->supported_styles[i] == candidate) { impl->inline_style = candidate; break; }
                    if (impl->inline_style) break;
                }
                XFree(styles);
            }
        }
        if (impl->options.require_inline_preedit && !impl->inline_style) return std::unexpected(ErrorCode::evaluation_failed);
        if (impl->options.require_xim && !impl->im_style && !impl->inline_style) return std::unexpected(ErrorCode::evaluation_failed);
        return std::unique_ptr<Host>(new Host(std::move(impl)));
    } catch (const std::bad_alloc&) {
        return std::unexpected(ErrorCode::out_of_memory);
    }
}
Host::~Host() noexcept {
    if (impl_->thread != std::this_thread::get_id() || impl_->busy) std::terminate();
}
core::ApplicationHost& Host::application() noexcept { return *impl_->common; }

Result<HostWindowHandle> Host::openWindow(WindowDesc desc, core::HostWindowCallbacks callbacks) {
    if (auto error = impl_->access()) return std::unexpected(*error);
    if (!desc.width || !desc.height || !std::isfinite(desc.dpi_scale) || desc.dpi_scale <= 0 ||
        !std::isfinite(desc.width / desc.dpi_scale) || !std::isfinite(desc.height / desc.dpi_scale) ||
        desc.title.contains('\0') || desc.title.size() > 4096) return std::unexpected(ErrorCode::invalid_argument);
    auto boundaries = core::textBoundaries(desc.title);
    if (!boundaries) return std::unexpected(boundaries.error());
    Impl::Operation operation(*impl_);
    try {
        auto window = std::make_unique<Impl::NativeWindow>(impl_->connection);
        const auto id = xcb_generate_id(impl_->connection);
        const std::uint32_t base_mask = XCB_EVENT_MASK_STRUCTURE_NOTIFY | XCB_EVENT_MASK_EXPOSURE |
            XCB_EVENT_MASK_FOCUS_CHANGE | XCB_EVENT_MASK_KEY_PRESS | XCB_EVENT_MASK_KEY_RELEASE |
            XCB_EVENT_MASK_BUTTON_PRESS | XCB_EVENT_MASK_BUTTON_RELEASE | XCB_EVENT_MASK_POINTER_MOTION;
        if (!id || !checked(impl_->connection, xcb_create_window_checked(impl_->connection, XCB_COPY_FROM_PARENT,
            id, impl_->screen->root, desc.x, desc.y, desc.width, desc.height, 0, XCB_WINDOW_CLASS_INPUT_OUTPUT,
            impl_->screen->root_visual, XCB_CW_EVENT_MASK, &base_mask)))
            return std::unexpected(ErrorCode::evaluation_failed);
        window->id = id;
        window->owner = impl_.get();
        window->text_enabled = bool(callbacks.text);
        if (!checked(impl_->connection, xcb_change_property_checked(impl_->connection, XCB_PROP_MODE_REPLACE, id,
            impl_->wm_protocols, XCB_ATOM_ATOM, 32, 1, &impl_->wm_delete)))
            return std::unexpected(ErrorCode::evaluation_failed);
        const auto name = static_cast<xcb_atom_t>(XInternAtom(impl_->display, "_NET_WM_NAME", False));
        if (!name || !checked(impl_->connection, xcb_change_property_checked(impl_->connection, XCB_PROP_MODE_REPLACE,
            id, name, impl_->utf8, 8, static_cast<std::uint32_t>(desc.title.size()), desc.title.data())))
            return std::unexpected(ErrorCode::evaluation_failed);
        if (impl_->inline_style && window->text_enabled) {
            const auto data = reinterpret_cast<XPointer>(window.get());
            // Xlib's XIMProc typedef returns void, but PREEDIT_START's
            // specified callback ABI returns an int maximum length.
            XIMCallback start{data, reinterpret_cast<XIMProc>(&Impl::ximStart)};
            XIMCallback draw{data, &Impl::ximDraw};
            XIMCallback caret{data, &Impl::ximCaret};
            XIMCallback done{data, &Impl::ximDone};
            auto* attributes = XVaCreateNestedList(0, XNPreeditStartCallback, &start,
                XNPreeditDrawCallback, &draw, XNPreeditCaretCallback, &caret, XNPreeditDoneCallback, &done, nullptr);
            if (!attributes) return std::unexpected(ErrorCode::out_of_memory);
            window->ic = XCreateIC(impl_->im, XNInputStyle, impl_->inline_style, XNClientWindow,
                static_cast<Window>(id), XNFocusWindow, static_cast<Window>(id), XNPreeditAttributes, attributes, nullptr);
            XFree(attributes);
            window->inline_preedit = window->ic != nullptr;
        }
        if (impl_->options.require_inline_preedit && window->text_enabled && !window->inline_preedit)
            return std::unexpected(ErrorCode::evaluation_failed);
        if (!window->ic && impl_->im && impl_->im_style) {
            window->ic = XCreateIC(impl_->im, XNInputStyle, impl_->im_style, XNClientWindow,
                static_cast<Window>(id), XNFocusWindow, static_cast<Window>(id), nullptr);
        }
        if (window->ic) {
            long mask{};
            if (XGetICValues(window->ic, XNFilterEvents, &mask, nullptr)) return std::unexpected(ErrorCode::evaluation_failed);
            const auto selected = base_mask | static_cast<std::uint32_t>(mask);
            if (!checked(impl_->connection, xcb_change_window_attributes_checked(impl_->connection, id, XCB_CW_EVENT_MASK, &selected)))
                return std::unexpected(ErrorCode::evaluation_failed);
        }
        if (impl_->options.require_xim && !window->ic) return std::unexpected(ErrorCode::evaluation_failed);
        // Core callbacks may be reached through the borrowed application()
        // as well as dispatchNext. Preserve the native reentry guard in both.
        const auto state = impl_.get();
        if (callbacks.hit_test) {
            callbacks.hit_test = [state, callback = std::move(callbacks.hit_test)](core::LayoutPoint point) {
                Impl::Operation active(*state);
                return callback(point);
            };
        }
        if (callbacks.scroll) {
            callbacks.scroll = [state, callback = std::move(callbacks.scroll)](const core::HostScrollEvent& event) {
                Impl::Operation active(*state);
                return callback(event);
            };
        }
        if (callbacks.text) {
            callbacks.text = [state, native = window.get(), callback = std::move(callbacks.text)](const core::HostTextEvent& event) {
                Impl::Operation active(*state);
                if (event.action == core::HostTextAction::cancel && native->composition == event.composition)
                    state->invalidatePreedit(*native);
                return callback(event);
            };
        }
        callbacks.read_clipboard = [state = impl_.get()] { return state->readClipboard(); };
        callbacks.write_clipboard = [state = impl_.get(), id](std::string_view value) { return state->writeClipboard(id, value); };
        // Allocate map storage before publishing the common generation.
        auto [position, inserted] = impl_->windows.emplace(id, std::move(window));
        if (!inserted) return std::unexpected(ErrorCode::evaluation_failed);
        const auto handle = impl_->common->openWindow({desc.width, desc.height, desc.dpi_scale, false}, std::move(callbacks));
        if (!handle) {
            impl_->windows.erase(position);
            return std::unexpected(handle.error());
        }
        position->second->handle = *handle;
        if (!checked(impl_->connection, xcb_map_window_checked(impl_->connection, id))) {
            (void)impl_->common->closeWindow(*handle);
            impl_->windows.erase(position);
            return std::unexpected(ErrorCode::evaluation_failed);
        }
        return *handle;
    } catch (const std::bad_alloc&) {
        return std::unexpected(ErrorCode::out_of_memory);
    }
}

Result<void> Host::resizeWindow(HostWindowHandle handle, std::uint16_t width, std::uint16_t height) {
    const auto window = impl_->find(handle);
    if (!window) return std::unexpected(window.error());
    if (!width || !height) return std::unexpected(ErrorCode::invalid_argument);
    const std::array<std::uint32_t, 2> values{width, height};
    if (!checked(impl_->connection, xcb_configure_window_checked(impl_->connection, (*window)->id,
        XCB_CONFIG_WINDOW_WIDTH | XCB_CONFIG_WINDOW_HEIGHT, values.data()))) return std::unexpected(ErrorCode::evaluation_failed);
    return {};
}
Result<void> Host::setDpiScale(HostWindowHandle handle, double scale) {
    const auto window = impl_->find(handle);
    if (!window) return std::unexpected(window.error());
    auto state = impl_->common->state(handle);
    if (!state) return std::unexpected(state.error());
    state->metrics.dpi_scale = scale;
    Impl::Operation operation(*impl_);
    return impl_->common->setMetrics(handle, state->metrics);
}
Result<void> Host::setImeSpot(HostWindowHandle handle, core::ComponentHandle target, core::LayoutPoint baseline) {
    const auto found = impl_->find(handle);
    if (!found) return std::unexpected(found.error());
    auto& window = **found;
    if (!callback_spot_supported || !window.inline_preedit) return std::unexpected(ErrorCode::invalid_argument);
    const auto state = impl_->common->state(handle);
    if (!state) return std::unexpected(state.error());
    if (!state->focused || state->metrics.minimized || !window.ic_focused) return std::unexpected(ErrorCode::busy);
    const auto context = impl_->common->context(handle);
    if (!context) return std::unexpected(context.error());
    const auto focus = context->input.focus();
    if (!focus) return std::unexpected(focus.error());
    if (!*focus || **focus != target) return std::unexpected(ErrorCode::stale_handle);

    // XIM uses a signed 16-bit client-relative baseline, not root/screen
    // coordinates. Check the rounded value before narrowing to XPoint.
    const double x = std::round(baseline.x * state->metrics.dpi_scale);
    const double y = std::round(baseline.y * state->metrics.dpi_scale);
    const auto valid = [](double value) {
        return std::isfinite(value) && value >= std::numeric_limits<std::int16_t>::min() &&
            value <= std::numeric_limits<std::int16_t>::max();
    };
    if (!valid(x) || !valid(y)) return std::unexpected(ErrorCode::invalid_argument);
    XPoint spot{static_cast<short>(x), static_cast<short>(y)};
    if (window.last_ime_spot && window.last_ime_spot->x == spot.x && window.last_ime_spot->y == spot.y)
        return {};
    Impl::Operation operation(*impl_);
    auto* attributes = XVaCreateNestedList(0, XNSpotLocation, &spot, nullptr);
    if (!attributes) return std::unexpected(ErrorCode::out_of_memory);
    const bool rejected = XSetICValues(window.ic, XNPreeditAttributes, attributes, nullptr) != nullptr;
    XFree(attributes);
    if (rejected) return std::unexpected(ErrorCode::evaluation_failed);
    XFlush(impl_->display);
    window.last_ime_spot = spot;
    return {};
}
Result<NativeSurface> Host::nativeSurface(HostWindowHandle handle) const noexcept {
    const auto window = impl_->find(handle, false);
    if (!window) return std::unexpected(window.error());
    return NativeSurface{impl_->connection, (*window)->id};
}
Result<WindowCapabilities> Host::capabilities(HostWindowHandle handle) const noexcept {
    const auto window = impl_->find(handle, false);
    if (!window) return std::unexpected(window.error());
    return WindowCapabilities{(*window)->ic != nullptr, (*window)->inline_preedit,
        callback_spot_supported && (*window)->inline_preedit};
}
Result<std::optional<WindowEvent>> Host::dispatchNext(std::chrono::milliseconds timeout) {
    if (auto error = impl_->access()) return std::unexpected(*error);
    if (timeout.count() < 0 || timeout > std::chrono::seconds(30)) return std::unexpected(ErrorCode::invalid_argument);
    Impl::Operation operation(*impl_);
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    try {
        // Bound ignored/internal events per call; Xlib exclusively owns the queue.
        for (unsigned attempts = 0; attempts < 1024; ++attempts) {
            if (!XPending(impl_->display)) {
                const auto ready = waitReadable(impl_->display, deadline);
                if (!ready) {
                    if (ready.error() == ErrorCode::busy) return std::optional<WindowEvent>{};
                    return std::unexpected(ready.error());
                }
                continue;
            }
            XEvent event{};
            XNextEvent(impl_->display, &event);
            // A new physical key renews the native input lease even when the
            // external server filters it and later sends a standalone commit.
            if (event.type == KeyPress && event.xkey.keycode != 0) {
                const auto found = impl_->windows.find(static_cast<xcb_window_t>(event.xkey.window));
                if (found != impl_->windows.end() && found->second->ic_focused)
                    found->second->discard_orphan = false;
            }
            const bool filtered = XFilterEvent(&event, None);
            if (impl_->callback_error) return std::unexpected(*std::exchange(impl_->callback_error, std::nullopt));
            if (filtered) {
                if (impl_->callback_event) return std::exchange(impl_->callback_event, std::nullopt);
                continue;
            }
            auto result = impl_->route(event);
            if (impl_->callback_error) return std::unexpected(*std::exchange(impl_->callback_error, std::nullopt));
            if (!result || *result) {
                impl_->callback_event.reset();
                return result;
            }
            if (impl_->callback_event) return std::exchange(impl_->callback_event, std::nullopt);
        }
        return std::optional<WindowEvent>{};
    } catch (const std::bad_alloc&) {
        return std::unexpected(ErrorCode::out_of_memory);
    }
}
Result<void> Host::closeWindow(HostWindowHandle handle) {
    const auto window = impl_->find(handle);
    if (!window) return std::unexpected(window.error());
    Impl::Operation operation(*impl_);
    return impl_->retire((*window)->id);
}
Result<void> Host::close() {
    if (impl_->thread != std::this_thread::get_id()) return std::unexpected(ErrorCode::wrong_thread);
    if (impl_->busy) return std::unexpected(ErrorCode::busy);
    if (impl_->closed) return {};
    Impl::Operation operation(*impl_);
    std::optional<ErrorCode> error;
    while (!impl_->windows.empty()) {
        const auto count = impl_->windows.size();
        auto retired = impl_->retire(impl_->windows.begin()->first);
        if (!retired && !error) error = retired.error();
        if (impl_->windows.size() == count) return std::unexpected(retired.error());
    }
    auto closed = impl_->common->close();
    if (!closed && !error) error = closed.error();
    impl_->closed = true;
    if (error) return std::unexpected(*error);
    return {};
}

} // namespace graphics_ui::x11

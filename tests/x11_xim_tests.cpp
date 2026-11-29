#include <graphics-ui/platform/x11_host.hpp>

#include <X11/Xlib.h>
#include <xcb-imdkit/encoding.h>
#include <xcb-imdkit/imdkit.h>
#include <xcb/xcb.h>

#include <array>
#include <atomic>
#include <clocale>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <mutex>
#include <poll.h>
#include <source_location>
#include <stdexcept>
#include <thread>

namespace {
namespace ui = graphics_ui::core;
namespace native = graphics_ui::x11;
using namespace std::chrono_literals;
unsigned checks{};
void check(bool condition, const char* reason) {
    ++checks;
    if (!condition) throw std::runtime_error(reason);
}
template<class T> T must(ui::Result<T> result, std::source_location loc = std::source_location::current()) {
    if (!result) throw std::runtime_error("Host error " + std::to_string(static_cast<int>(result.error())) +
        " at line " + std::to_string(loc.line()));
    return std::move(*result);
}
void must(ui::Result<void> result, std::source_location loc = std::source_location::current()) {
    if (!result) throw std::runtime_error("Host error " + std::to_string(static_cast<int>(result.error())) +
        " at line " + std::to_string(loc.line()));
}

enum class Command { idle, start, replace, restyle, no_string, neutral, caret, done_commit, start_cancel,
    late_commit, invalid, commit_done, deletion };

// Real external XIM server, on its own XCB connection. No direct access to
// the Host or its callbacks; all interaction uses Xlib's XIM transport.
struct Server {
    struct SpotReceipt {
        xcb_window_t window{};
        std::int16_t x{}, y{};
        unsigned count{};
    };
    std::atomic<Command> command{Command::idle};
    std::atomic<bool> ready{}, failed{}, focused{};
    xcb_im_input_context_t* ic{};
    std::mutex spot_mutex;
    SpotReceipt spot;
    std::jthread worker;

    Server() : worker([this](std::stop_token stop) { run(stop); }) {}
    SpotReceipt spotReceipt() {
        std::scoped_lock lock(spot_mutex);
        return spot;
    }
    static void protocol(xcb_im_t*, xcb_im_client_t*, xcb_im_input_context_t* context,
        const xcb_im_packet_header_fr_t* header, void*, void*, void* user) {
        auto& self = *static_cast<Server*>(user);
        if (context && (header->major_opcode == XCB_XIM_SET_IC_VALUES ||
            (header->major_opcode == XCB_XIM_EXTENSION && header->minor_opcode == XCB_XIM_EXT_MOVE)) &&
            (xcb_im_input_context_get_preedit_attr_mask(context) & XCB_XIM_XNSpotLocation_MASK)) {
            const auto point = xcb_im_input_context_get_preedit_attr(context)->spot_location;
            std::scoped_lock lock(self.spot_mutex);
            self.spot = {xcb_im_input_context_get_client_window(context), point.x, point.y, self.spot.count + 1};
        }
        if (header->major_opcode == XCB_XIM_SET_IC_FOCUS) {
            self.ic = context;
            self.focused = true;
        } else if (header->major_opcode == XCB_XIM_UNSET_IC_FOCUS || header->major_opcode == XCB_XIM_DESTROY_IC) {
            if (self.ic == context) {
                self.focused = false;
                if (header->major_opcode == XCB_XIM_DESTROY_IC) self.ic = nullptr;
            }
        }
    }
    bool draw(xcb_im_t* im, unsigned first, unsigned length, unsigned caret,
        std::string_view text, std::initializer_list<uint32_t> styles) {
        size_t encoded_size{};
        char* encoded = xcb_utf8_to_compound_text(text.data(), text.size(), &encoded_size);
        if (!encoded || encoded_size > UINT16_MAX) { std::free(encoded); return false; }
        std::vector<uint32_t> feedback(styles);
        xcb_im_preedit_draw_fr_t frame{};
        frame.chg_first = first; frame.chg_length = length; frame.caret = caret;
        frame.length_of_preedit_string = static_cast<uint16_t>(encoded_size);
        frame.preedit_string = reinterpret_cast<uint8_t*>(encoded);
        frame.status = feedback.empty() ? 2 : 0;
        frame.feedback_array.size = static_cast<uint32_t>(feedback.size()); frame.feedback_array.items = feedback.data();
        xcb_im_preedit_draw_callback(im, ic, &frame);
        std::free(encoded);
        return true;
    }
    bool commit(xcb_im_t* im, std::string_view text) {
        size_t size{};
        char* encoded = xcb_utf8_to_compound_text(text.data(), text.size(), &size);
        if (!encoded) return false;
        xcb_im_commit_string(im, ic, XCB_XIM_LOOKUP_CHARS, encoded, static_cast<uint32_t>(size), 0);
        std::free(encoded);
        return true;
    }
    bool send(xcb_im_t* im, Command action) {
        if (!ic) return false;
        switch (action) {
        case Command::start:
        case Command::start_cancel:
            xcb_im_preedit_start_callback(im, ic);
            return draw(im, 0, 0, 2, "A\xe3\x81\x82" "B",
                {XCB_XIM_UNDERLINE, XCB_XIM_REVERSE | XCB_XIM_PRIMARY, XCB_XIM_TERTIARY});
        case Command::deletion: {
            xcb_im_preedit_draw_fr_t frame{};
            frame.chg_first = 2; frame.chg_length = 1; frame.caret = 1;
            frame.status = 3; // no string and no feedback
            xcb_im_preedit_draw_callback(im, ic, &frame);
            return true;
        }
        case Command::replace:
            return draw(im, 1, 1, 2, "\xe6\xbc\xa2", {XCB_XIM_HIGHLIGHT | XCB_XIM_SECONDARY});
        case Command::restyle:
            // Xlib transports style changes when the server repeats the
            // affected text unchanged together with its feedback array.
            return draw(im, 1, 2, 2, "\xe6\xbc\xa2" "B",
                {XCB_XIM_UNDERLINE, XCB_XIM_UNDERLINE | XCB_XIM_VISIBLE_TO_CENTER});
        case Command::no_string: {
            std::array<uint32_t, 2> feedback{XCB_XIM_UNDERLINE, XCB_XIM_UNDERLINE | XCB_XIM_VISIBLE_TO_CENTER};
            xcb_im_preedit_draw_fr_t frame{};
            frame.chg_first = 1; frame.chg_length = 2; frame.caret = 2;
            frame.status = 1; // no string, feedback-only update
            frame.feedback_array.size = static_cast<uint32_t>(feedback.size());
            frame.feedback_array.items = feedback.data();
            xcb_im_preedit_draw_callback(im, ic, &frame);
            return true;
        }
        case Command::neutral:
            return draw(im, 1, 1, 2, "\xe6\xbc\xa2", {});
        case Command::caret: {
            xcb_im_preedit_caret_fr_t frame{};
            frame.position = 1; frame.direction = XIMAbsolutePosition; frame.style = XIMIsPrimary;
            xcb_im_preedit_caret_callback(im, ic, &frame);
            return true;
        }
        case Command::done_commit:
            xcb_im_preedit_done_callback(im, ic);
            return commit(im, "\xe6\xbc\xa2");
        case Command::commit_done:
            if (!commit(im, "\xe3\x81\x82")) return false;
            xcb_im_preedit_done_callback(im, ic);
            return true;
        case Command::late_commit: return commit(im, "stale");
        case Command::invalid: return draw(im, 50, 1, 0, "X", {XCB_XIM_UNDERLINE});
        default: return true;
        }
    }
    void run(std::stop_token stop) {
        int screen{};
        auto* connection = xcb_connect(nullptr, &screen);
        if (!connection || xcb_connection_has_error(connection)) {
            if (connection) xcb_disconnect(connection);
            failed = true; return;
        }
        auto root = xcb_setup_roots_iterator(xcb_get_setup(connection));
        for (int i = 0; i < screen; ++i) xcb_screen_next(&root);
        const auto window = xcb_generate_id(connection);
        xcb_create_window(connection, XCB_COPY_FROM_PARENT, window, root.data->root,
            0, 0, 1, 1, 0, XCB_WINDOW_CLASS_INPUT_OUTPUT, root.data->root_visual, 0, nullptr);
        uint32_t styles[]{XCB_IM_PreeditCallbacks | XCB_IM_StatusNothing, XCB_IM_PreeditNothing | XCB_IM_StatusNothing};
        xcb_im_styles_t style_list{2, styles};
        char compound[] = "COMPOUND_TEXT";
        char* encodings[]{compound};
        xcb_im_encodings_t encoding_list{1, encodings};
        xcb_compound_text_init();
        auto* im = xcb_im_create(connection, screen, window, "graphicsui_fixture",
            XCB_IM_ALL_LOCALES ",C.UTF-8", &style_list, nullptr, nullptr, &encoding_list,
            XCB_EVENT_MASK_KEY_PRESS, &protocol, this);
        if (!im || !xcb_im_open_im(im)) {
            if (im) xcb_im_destroy(im);
            xcb_disconnect(connection);
            failed = true; return;
        }
        xcb_flush(connection);
        ready = true;
        while (!stop.stop_requested() && !xcb_connection_has_error(connection)) {
            while (auto* event = xcb_poll_for_event(connection)) {
                xcb_im_filter_event(im, event);
                std::free(event);
            }
            auto action = command.exchange(Command::idle);
            if (action != Command::idle && !send(im, action)) { failed = true; break; }
            xcb_flush(connection);
            pollfd fd{xcb_get_file_descriptor(connection), POLLIN, 0};
            (void)poll(&fd, 1, 2);
        }
        xcb_im_close_im(im);
        xcb_im_destroy(im);
        xcb_disconnect(connection);
    }
};

template<class Predicate>
void until(native::Host& host, Server& server, Predicate predicate, const char* reason) {
    const auto deadline = std::chrono::steady_clock::now() + 3s;
    while (!predicate() && !server.failed && std::chrono::steady_clock::now() < deadline)
        (void)must(host.dispatchNext(10ms));
    check(!server.failed && predicate(), reason);
}
void settle(native::Host& host) {
    const auto deadline = std::chrono::steady_clock::now() + 100ms;
    while (std::chrono::steady_clock::now() < deadline) (void)must(host.dispatchNext(5ms));
}

struct TextWindow {
    ui::HostWindowHandle handle;
    native::NativeSurface surface;
    ui::ComponentHandle target;
    ui::InputDispatcher* input{};
    std::string preview, committed;
    std::vector<ui::TextFeedbackSpan> feedback;
    std::unique_ptr<ui::TextInput> model;
    ui::TextSelection selection{};
    std::optional<ui::HostCompositionHandle> token;
    unsigned starts{}, updates{}, commits{}, cancels{};
    bool token_mismatch{}, reentry_blocked{}, spot_reentry_blocked{};
    TextWindow(native::Host& host, const char* title, std::int16_t x, std::int16_t y) {
        ui::HostWindowCallbacks callbacks;
        callbacks.text = [&](const ui::HostTextEvent& event) -> ui::Result<void> {
            if (event.target != target) return std::unexpected(ui::ErrorCode::invalid_argument);
            if (event.action == ui::HostTextAction::start) {
                ++starts; token = event.composition; feedback.clear(); return {};
            }
            if (event.composition != token) token_mismatch = true;
            if (event.action == ui::HostTextAction::update) {
                ++updates; preview = event.utf8; selection = event.selection;
                feedback.assign(event.feedback.begin(), event.feedback.end());
                reentry_blocked = host.closeWindow(handle) == std::unexpected(ui::ErrorCode::busy);
                spot_reentry_blocked = host.setImeSpot(handle, target, {1, 2}) == std::unexpected(ui::ErrorCode::busy);
            } else if (event.action == ui::HostTextAction::commit) {
                auto lease = model->beginInput();
                if (!lease || !*lease) return std::unexpected(ui::ErrorCode::stale_handle);
                const auto result = model->edit(**lease, {ui::TextEditAction::replace_selection, event.utf8});
                if (!result) return std::unexpected(result.error());
                ++commits; committed = model->text(); preview.clear(); feedback.clear(); token.reset();
            } else {
                ++cancels; preview.clear(); feedback.clear(); token.reset();
            }
            return {};
        };
        handle = must(host.openWindow({title, 160, 100, x, y}, std::move(callbacks)));
        surface = must(host.nativeSurface(handle));
        auto context = must(host.application().context(handle));
        input = &context.input;
        must(context.tree.commit(std::array<ui::ComponentSpec, 1>{{{std::nullopt, 1, 1}}}));
        target = must(context.tree.snapshot()).components[0].handle;
        model = std::make_unique<ui::TextInput>(*input, target);
        must(model->setEnabled(true));
        must(model->setText(""));
    }
};
} // namespace

int main() try {
    check(std::getenv("GRAPHICSUI_TEST_X11_ISOLATED") != nullptr, "private Xvfb required");
    check(std::setlocale(LC_CTYPE, "C.UTF-8") != nullptr, "UTF-8 locale unavailable");
    check(XSupportsLocale(), "Xlib locale unsupported");
    Server server;
    const auto deadline = std::chrono::steady_clock::now() + 3s;
    while (!server.ready && !server.failed && std::chrono::steady_clock::now() < deadline) std::this_thread::sleep_for(2ms);
    check(server.ready && !server.failed, "External XIM server failed");
    check(XSetLocaleModifiers("@im=graphicsui_fixture") != nullptr, "XIM locale modifier rejected");
    native::Options options;
    options.require_xim = true; options.require_inline_preedit = true;
    auto host = must(native::Host::create(options));
    std::unique_ptr<Display, decltype(&XCloseDisplay)> display(XOpenDisplay(nullptr), &XCloseDisplay);
    check(display != nullptr, "X11 focus peer failed");
    TextWindow first(*host, "XIM protocol one", 80, 100), second(*host, "XIM protocol two", 320, 220);
    check(must(host->capabilities(first.handle)).inline_preedit, "callback XIC not negotiated");
    check(must(host->capabilities(second.handle)).inline_preedit, "second callback XIC not negotiated");
    auto focus = [&](TextWindow& window) {
        XSetInputFocus(display.get(), window.surface.window, RevertToPointerRoot, CurrentTime);
        XSync(display.get(), False);
        until(*host, server, [&] { return must(host->application().state(window.handle)).focused && server.focused; }, "native focus missing");
        must(window.input->setFocus(window.target));
        settle(*host);
    };
    auto send = [&](Command action) { server.command = action; };
    const bool spot_supported = must(host->capabilities(first.handle)).ime_spot_request;
    check(must(host->capabilities(second.handle)).ime_spot_request == spot_supported,
        "XIM spot eligibility differs between equivalent XICs");
    auto expectSpot = [&](TextWindow& window, ui::LayoutPoint logical, std::int16_t x, std::int16_t y) {
        const auto before = server.spotReceipt().count;
        must(host->setImeSpot(window.handle, window.target, logical));
        until(*host, server, [&] { return server.spotReceipt().count > before; }, "XIM server spot receipt missing");
        const auto receipt = server.spotReceipt();
        check(receipt.count == before + 1 && receipt.window == window.surface.window && receipt.x == x && receipt.y == y,
            "XIM server received wrong physical client spot or IC");
        std::cout << "spot_receipt=" << receipt.count << " xid=" << receipt.window
            << " logical=(" << logical.x << ',' << logical.y << ") expected=(" << x << ',' << y
            << ") received=(" << receipt.x << ',' << receipt.y << ")\n";
    };
    settle(*host);
    focus(first);
    if (spot_supported) {
        expectSpot(first, {17.4, 21.6}, 17, 22);
        const auto count = server.spotReceipt().count;
        must(host->setImeSpot(first.handle, first.target, {17.1, 22.1}));
        check(host->setImeSpot(second.handle, second.target, {1, 2}) == std::unexpected(ui::ErrorCode::busy),
            "Unfocused XIC accepted a spot");
        check(host->setImeSpot(first.handle, second.target, {1, 2}) == std::unexpected(ui::ErrorCode::stale_handle),
            "Foreign focus target accepted a spot");
        must(first.input->setFocus(std::nullopt));
        check(host->setImeSpot(first.handle, first.target, {17.4, 21.6}) == std::unexpected(ui::ErrorCode::stale_handle),
            "Unfocused component reused cached spot");
        must(first.input->setFocus(first.target));
        const auto nan = std::numeric_limits<double>::quiet_NaN();
        const auto inf = std::numeric_limits<double>::infinity();
        check(host->setImeSpot(first.handle, first.target, {nan, 1}) == std::unexpected(ui::ErrorCode::invalid_argument) &&
            host->setImeSpot(first.handle, first.target, {1, inf}) == std::unexpected(ui::ErrorCode::invalid_argument) &&
            host->setImeSpot(first.handle, first.target, {32767.5, 0}) == std::unexpected(ui::ErrorCode::invalid_argument) &&
            host->setImeSpot(first.handle, first.target, {0, -32768.5}) == std::unexpected(ui::ErrorCode::invalid_argument),
            "Invalid/overflowing XPoint accepted");
        bool wrong_thread = false;
        std::thread other([&] {
            wrong_thread = host->setImeSpot(first.handle, first.target, {1, 2}) == std::unexpected(ui::ErrorCode::wrong_thread);
        });
        other.join();
        check(wrong_thread, "Foreign thread accepted a spot");
        settle(*host);
        check(server.spotReceipt().count == count, "Duplicate or rejected spot reached server");
        expectSpot(first, {-0.5, -1.5}, -1, -2);
        expectSpot(first, {-32768, 32767}, -32768, 32767);
        must(host->setDpiScale(first.handle, 1.5));
        expectSpot(first, {17.4, 21.6}, 26, 32);
        const auto scaled_count = server.spotReceipt().count;
        check(host->setImeSpot(first.handle, first.target, {std::numeric_limits<double>::max(), 1}) ==
            std::unexpected(ui::ErrorCode::invalid_argument), "Overflow during DPI multiplication accepted");
        settle(*host);
        check(server.spotReceipt().count == scaled_count, "Rejected scaled coordinate reached server");
    } else {
        check(host->setImeSpot(first.handle, first.target, {1, 2}) == std::unexpected(ui::ErrorCode::invalid_argument),
            "Unsupported libX11 spot submission succeeded");
    }
    send(Command::start);
    until(*host, server, [&] { return first.preview == "A\xe3\x81\x82" "B"; }, "START/DRAW preview missing");
    check(first.starts == 1 && first.updates == 1 && first.committed.empty() && first.model->text().empty(), "preview mutated committed content");
    check(first.selection == ui::TextSelection{4, 4} && first.reentry_blocked, "UTF-8 caret or reentry failed");
    using Style = ui::TextFeedbackStyle;
    check(first.feedback == std::vector<ui::TextFeedbackSpan>{{0, 1, Style::underline},
        {1, 4, Style::reverse | Style::primary}, {4, 5, Style::tertiary}}, "Mixed XIM feedback ranges incorrect");
    check(first.spot_reentry_blocked, "Text callback reentered spot submission");
    const auto token = first.token;
    if (spot_supported) expectSpot(first, {40, 30}, 60, 45);
    send(Command::replace);
    until(*host, server, [&] { return first.preview == "A\xe6\xbc\xa2" "B"; }, "incremental replacement failed");
    check(first.token == token && first.selection == ui::TextSelection{4, 4}, "replacement invalidated token/offset");
    check(first.feedback == std::vector<ui::TextFeedbackSpan>{{0, 1, Style::underline},
        {1, 4, Style::highlight | Style::secondary}, {4, 5, Style::tertiary}}, "Replacement lost adjacent feedback");
    const auto restyle_updates = first.updates;
    send(Command::restyle);
    until(*host, server, [&] { return first.updates > restyle_updates; }, "Same-text restyle draw did not publish");
    check(first.preview == "A\xe6\xbc\xa2" "B" && first.token == token &&
        first.feedback == std::vector<ui::TextFeedbackSpan>{{0, 5, Style::underline}},
        "Same-text restyle changed text or failed to coalesce styles");
    const auto neutral_updates = first.updates;
    send(Command::neutral);
    until(*host, server, [&] { return first.updates > neutral_updates; }, "No-feedback replacement did not publish");
    check(first.preview == "A\xe6\xbc\xa2" "B" &&
        first.feedback == std::vector<ui::TextFeedbackSpan>{{0, 1, Style::underline}, {4, 5, Style::underline}},
        "No-feedback replacement did not reset only its range");
    send(Command::caret);
    until(*host, server, [&] { return first.selection == ui::TextSelection{1, 1}; }, "CARET message failed");
    check(first.feedback == std::vector<ui::TextFeedbackSpan>{{0, 1, Style::underline}, {4, 5, Style::underline}},
        "Caret-only update lost feedback");
    send(Command::deletion);
    until(*host, server, [&] { return first.preview == "A\xe6\xbc\xa2"; }, "DRAW deletion failed");
    check(first.selection == ui::TextSelection{1, 1} && first.token == token, "deletion caret or token changed");
    check(first.feedback == std::vector<ui::TextFeedbackSpan>{{0, 1, Style::underline}}, "Deletion retained retired feedback");
    send(Command::done_commit);
    until(*host, server, [&] { return first.commits == 1; }, "DONE then COMMIT missing");
    check(first.preview.empty() && first.feedback.empty() && first.committed == "\xe6\xbc\xa2" && !first.token_mismatch,
        "commit token/text/feedback mismatch");
    auto edit_lease = must(first.model->beginInput());
    check(edit_lease.has_value(), "TextInput edit lease missing");
    check(must(first.model->edit(*edit_lease, {ui::TextEditAction::undo})) && first.model->text().empty(),
        "one undo did not remove the entire composition");
    check(must(first.model->edit(*edit_lease, {ui::TextEditAction::redo})) && first.model->text() == first.committed,
        "redo did not restore one composition");
    send(Command::start_cancel);
    until(*host, server, [&] { return first.starts == 2 && !first.preview.empty(); }, "second preedit missing");
    focus(second);
    check(first.cancels == 1 && first.preview.empty() && first.feedback.empty(), "focus lost with active composition");
    if (spot_supported) {
        must(host->setDpiScale(second.handle, 2.0));
        expectSpot(second, {12.25, 18.25}, 25, 37);
        check(host->setImeSpot(first.handle, first.target, {40, 30}) == std::unexpected(ui::ErrorCode::busy),
            "Old window accepted spot after focus transfer");
    }
    focus(first);
    if (spot_supported) expectSpot(first, {40, 30}, 60, 45); // cache invalidated on native focus loss
    send(Command::late_commit);
    settle(*host);
    check(first.commits == 1 && second.commits == 0, "late commit crossed focus lease");
    send(Command::start);
    until(*host, server, [&] { return first.starts == 3 && !first.preview.empty(); }, "new composition after stale commit missing");
    send(Command::invalid);
    until(*host, server, [&] { return first.cancels == 2; }, "invalid preedit did not cancel");
    send(Command::late_commit);
    settle(*host);
    check(first.commits == 1, "invalid preedit committed stale text");
    send(Command::start);
    until(*host, server, [&] { return first.starts == 4 && !first.preview.empty(); }, "recovery composition missing");
    send(Command::commit_done);
    until(*host, server, [&] { return first.commits == 2; }, "COMMIT then DONE missing");
    settle(*host);
    check(first.committed == "\xe6\xbc\xa2\xe3\x81\x82" && first.preview.empty() && !first.token_mismatch,
        "recovering commit text or token mismatch");
    // libX11 1.8.7 discards feedback on the wire's no-string bit, leaving
    // the same callback shape as a deletion. The resulting impossible caret
    // must cancel rather than interpreting missing data or committing text.
    send(Command::start);
    until(*host, server, [&] { return first.starts == 5 && !first.preview.empty(); }, "No-string limitation fixture missing");
    const auto no_string_updates = first.updates;
    send(Command::no_string);
    until(*host, server, [&] { return first.cancels == 3 || first.updates > no_string_updates; },
        "No-string draw did not reach callback");
    const bool no_string_delivered = first.cancels != 3;
    if (no_string_delivered) {
        check(first.preview == "A\xe3\x81\x82" "B" && first.commits == 2 &&
            first.feedback == std::vector<ui::TextFeedbackSpan>{{0, 5, Style::underline}},
            "Native feedback-only callback changed text or styles incorrectly");
    } else {
        check(first.preview.empty() && first.feedback.empty() && first.commits == 2,
            "Undeliverable feedback mutated committed content");
        send(Command::late_commit);
        settle(*host);
        check(first.commits == 2, "No-string cancellation accepted stale commit");
    }
    if (spot_supported) {
        XUnmapWindow(display.get(), first.surface.window);
        XSync(display.get(), False);
        until(*host, server, [&] { return must(host->application().state(first.handle)).metrics.minimized; }, "Unmap missing");
        check(host->setImeSpot(first.handle, first.target, {40, 30}) == std::unexpected(ui::ErrorCode::busy),
            "Unmapped XIC accepted a spot");
        XMapWindow(display.get(), first.surface.window);
        XSync(display.get(), False);
        until(*host, server, [&] { return !must(host->application().state(first.handle)).metrics.minimized; }, "Remap missing");
        focus(first);
        expectSpot(first, {40, 30}, 60, 45);
    }
    must(host->closeWindow(second.handle));
    must(host->closeWindow(first.handle));
    check(host->setImeSpot(first.handle, first.target, {1, 2}) == std::unexpected(ui::ErrorCode::stale_handle),
        "Retired window accepted spot");
    must(host->close());
    std::cout << "external XIM protocol checks=" << checks
        << " feedback=pass mixed_flags=pass same_text_restyle=pass neutral_replacement=pass"
        << " no_string_wire=" << (no_string_delivered ? "delivered" : "libx11_limitation_cancelled")
        << " candidate_spot=" << (spot_supported ? "pass" : "unavailable")
        << " spot_receipts=" << server.spotReceipt().count << '\n';
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}

#include <graphics-ui/platform/x11_host.hpp>
#include <graphics-ui/core/text.hpp>

#include <X11/Xlib.h>
#include <X11/Xatom.h>
#include <X11/keysym.h>
#include <X11/extensions/XTest.h>
#include <xcb/xcb.h>

#include <array>
#include <clocale>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <poll.h>
#include <stdexcept>
#include <source_location>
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
    if (!result) throw std::runtime_error("Unexpected Host error " + std::to_string(static_cast<int>(result.error())) + " at line " + std::to_string(loc.line()));
    return std::move(*result);
}
void must(ui::Result<void> result, std::source_location loc = std::source_location::current()) {
    if (!result) throw std::runtime_error("Unexpected Host error " + std::to_string(static_cast<int>(result.error())) + " at line " + std::to_string(loc.line()));
}

struct Client {
    Client() : display(XOpenDisplay(nullptr)) { check(display != nullptr, "Independent X11 client failed"); }
    ~Client() { XCloseDisplay(display); }
    Display* display;
};

template<class Predicate>
void until(native::Host& host, Predicate done, const char* failure) {
    const auto deadline = std::chrono::steady_clock::now() + 2s;
    while (!done() && std::chrono::steady_clock::now() < deadline) (void)must(host.dispatchNext(10ms));
    check(done(), failure);
}
void drain(native::Host& host) {
    for (unsigned i = 0; i < 1024; ++i)
        if (!must(host.dispatchNext(3ms))) return;
    throw std::runtime_error("X11 queue did not drain");
}

struct Fixture {
    Fixture(native::Host& owner, native::WindowDesc desc) : host(owner) {
        ui::HostWindowCallbacks callbacks;
        callbacks.hit_test = [this](ui::LayoutPoint point) {
            last_hit = point;
            if (point.x < 0 || point.y < 0 || point.x >= 140 || point.y >= 100)
                return std::optional<ui::ComponentHandle>{};
            return std::optional{point.x < 70 ? text_handle : button_handle};
        };
        callbacks.scroll = [this](const ui::HostScrollEvent& event) -> ui::Result<bool> {
            scroll = event;
            ++scrolls;
            busy_callback = host.resizeWindow(handle, 50, 50) == std::unexpected(ui::ErrorCode::busy);
            return true;
        };
        callbacks.text = [this](const ui::HostTextEvent& event) -> ui::Result<void> {
            ++text_events;
            if (event.action == ui::HostTextAction::cancel) { ++cancels; preview.clear(); return {}; }
            if (event.target != text_handle) return std::unexpected(ui::ErrorCode::invalid_argument);
            if (event.action == ui::HostTextAction::start) return {};
            if (event.action == ui::HostTextAction::update) {
                text_reentry_blocked = host.closeWindow(handle) == std::unexpected(ui::ErrorCode::busy) &&
                    host.resizeWindow(handle, 50, 50) == std::unexpected(ui::ErrorCode::busy);
                preview = event.utf8;
                return {};
            }
            const auto session = text->beginInput();
            if (!session || !*session) return std::unexpected(ui::ErrorCode::stale_handle);
            const auto edit = text->edit(**session, {ui::TextEditAction::replace_selection, event.utf8});
            if (!edit) return std::unexpected(edit.error());
            ++commits;
            preview.clear();
            return {};
        };
        handle = must(host.openWindow(std::move(desc), std::move(callbacks)));
        surface = must(host.nativeSurface(handle));
        auto context = must(host.application().context(handle));
        input = &context.input;
        must(context.tree.commit(std::array<ui::ComponentSpec, 3>{{{std::nullopt, 1, 1},{0, 2, 2},{0, 3, 3}}}));
        const auto snapshot = must(context.tree.snapshot());
        root = snapshot.components[0].handle;
        text_handle = snapshot.components[1].handle;
        button_handle = snapshot.components[2].handle;
        text = std::make_unique<ui::TextInput>(*input, text_handle);
        must(text->setEnabled(true));
        must(text->setText(""));
        must(input->setFocusable(button_handle, true));
        must(input->setHandler(text_handle, [this](const ui::RoutedEvent& event) noexcept {
            ui::TextEditCallbacks callbacks;
            callbacks.read_clipboard = [this] { return host.application().readClipboard(handle); };
            callbacks.write_clipboard = [this](std::string_view s) { return host.application().writeClipboard(handle, s); };
            const auto reply = text->handle(event, callbacks);
            if (!reply) { callback_error = true; return ui::EventReply{}; }
            return *reply;
        }));
        must(input->setHandler(button_handle, [this](const ui::RoutedEvent& event) noexcept {
            if (const auto* pointer = std::get_if<ui::PointerEvent>(&event.input)) {
                last_pointer = *pointer;
                if (pointer->action == ui::PointerAction::down) {
                    if (!input->setFocus(button_handle) || !input->capturePointer(pointer->pointer, button_handle)) callback_error = true;
                    ++downs;
                } else if (pointer->action == ui::PointerAction::up) ++ups;
                else if (pointer->action == ui::PointerAction::cancel) ++pointer_cancels;
                return ui::EventReply{true, true};
            }
            if (const auto* key = std::get_if<ui::KeyEvent>(&event.input)) {
                last_key = *key;
                if (key->repeat) ++repeats;
                if (key->chord.key == ui::keyCode(ui::LogicalKey::f2)) {
                    direct_key_reentry_blocked = host.closeWindow(handle) == std::unexpected(ui::ErrorCode::busy) &&
                        host.close() == std::unexpected(ui::ErrorCode::busy);
                }
            }
            return ui::EventReply{};
        }));
        must(input->setShortcut(root, {ui::keyCode(ui::LogicalKey::s), ui::KeyModifiers::control},
            [this](const ui::KeyEvent&) noexcept { ++shortcuts; return true; }));
    }
    native::Host& host;
    ui::HostWindowHandle handle;
    native::NativeSurface surface;
    ui::InputDispatcher* input{};
    ui::ComponentHandle root, text_handle, button_handle;
    std::unique_ptr<ui::TextInput> text;
    ui::LayoutPoint last_hit;
    ui::HostScrollEvent scroll;
    ui::PointerEvent last_pointer;
    ui::KeyEvent last_key;
    std::string preview;
    unsigned scrolls{}, downs{}, ups{}, pointer_cancels{}, text_events{}, commits{}, cancels{}, shortcuts{}, repeats{};
    bool callback_error{}, busy_callback{}, text_reentry_blocked{}, direct_key_reentry_blocked{};
};

void focus(Client& client, Fixture& fixture) {
    XSetInputFocus(client.display, fixture.surface.window, RevertToPointerRoot, CurrentTime);
    XSync(client.display, False);
    until(fixture.host, [&] { return must(fixture.host.application().state(fixture.handle)).focused; }, "Native FocusIn missing");
    must(fixture.input->setFocus(fixture.text_handle));
}
void key(Client& client, native::Host& host, KeySym symbol, bool down, bool up) {
    const auto code = XKeysymToKeycode(client.display, symbol);
    check(code != 0, "Missing isolated X11 fixture keycode");
    if (down) check(XTestFakeKeyEvent(client.display, code, True, CurrentTime), "XTest KeyPress failed");
    if (up) check(XTestFakeKeyEvent(client.display, code, False, CurrentTime), "XTest KeyRelease failed");
    XSync(client.display, False);
    drain(host);
}
void button(Client& client, native::Host& host, unsigned number, bool down, bool up) {
    if (down) check(XTestFakeButtonEvent(client.display, number, True, CurrentTime), "XTest ButtonPress failed");
    if (up) check(XTestFakeButtonEvent(client.display, number, False, CurrentTime), "XTest ButtonRelease failed");
    XSync(client.display, False);
    drain(host);
}
void motion(Client& client, native::Host& host, int x, int y) {
    check(XTestFakeMotionEvent(client.display, DefaultScreen(client.display), x, y, CurrentTime), "XTest motion failed");
    XSync(client.display, False);
    drain(host);
}

// An independent XCB connection acts as a real CLIPBOARD selection owner.
// It responds in another thread while Core performs the bounded synchronous
// read; no Xlib calls are made from the worker.
struct ExternalOffer {
    ExternalOffer() {
        connection = xcb_connect(nullptr, nullptr);
        check(connection && !xcb_connection_has_error(connection), "External clipboard XCB connection failed");
        auto screen = xcb_setup_roots_iterator(xcb_get_setup(connection)).data;
        window = xcb_generate_id(connection);
        xcb_create_window(connection, 0, window, screen->root, 0, 0, 1, 1, 0, XCB_WINDOW_CLASS_INPUT_ONLY, 0, 0, nullptr);
        const auto atom = [&](const char* name) {
            std::unique_ptr<xcb_intern_atom_reply_t, decltype(&std::free)> value(
                xcb_intern_atom_reply(connection, xcb_intern_atom(connection, 0, std::strlen(name), name), nullptr), &std::free);
            check(bool(value), "External clipboard atom failed");
            return value->atom;
        };
        clipboard = atom("CLIPBOARD");
        utf8 = atom("UTF8_STRING");
        xcb_set_selection_owner(connection, window, clipboard, XCB_CURRENT_TIME);
        std::unique_ptr<xcb_get_selection_owner_reply_t, decltype(&std::free)> owner(
            xcb_get_selection_owner_reply(connection, xcb_get_selection_owner(connection, clipboard), nullptr), &std::free);
        check(owner && owner->owner == window, "External clipboard acquisition failed");
    }
    ~ExternalOffer() { xcb_disconnect(connection); }
    bool respond(std::string_view value, bool reject = false) const noexcept {
        const auto deadline = std::chrono::steady_clock::now() + 2s;
        while (std::chrono::steady_clock::now() < deadline) {
            std::unique_ptr<xcb_generic_event_t, decltype(&std::free)> event(xcb_poll_for_event(connection), &std::free);
            if (!event) {
                pollfd fd{xcb_get_file_descriptor(connection), POLLIN, 0};
                (void)poll(&fd, 1, 20);
                continue;
            }
            if ((event->response_type & 0x7f) != XCB_SELECTION_REQUEST) continue;
            const auto& request = *reinterpret_cast<const xcb_selection_request_event_t*>(event.get());
            if (request.selection != clipboard || request.target != utf8) return false;
            xcb_selection_notify_event_t response{};
            response.response_type = XCB_SELECTION_NOTIFY;
            response.time = request.time;
            response.requestor = request.requestor;
            response.selection = request.selection;
            response.target = request.target;
            if (!reject) {
                response.property = request.property;
                xcb_change_property(connection, XCB_PROP_MODE_REPLACE, request.requestor, request.property,
                    utf8, 8, static_cast<uint32_t>(value.size()), value.data());
            }
            std::array<char, 32> wire{};
            std::memcpy(wire.data(), &response, sizeof(response));
            xcb_send_event(connection, 0, request.requestor, XCB_EVENT_MASK_NO_EVENT, wire.data());
            return xcb_flush(connection) > 0;
        }
        return false;
    }
    xcb_connection_t* connection{};
    xcb_window_t window{};
    xcb_atom_t clipboard{}, utf8{};
};

void verify() {
    check(std::getenv("GRAPHICSUI_TEST_X11_ISOLATED") &&
          std::string_view(std::getenv("GRAPHICSUI_TEST_X11_ISOLATED")) == "1",
          "XTest requires freshly allocated private Xvfb (use CTest)");
    check(std::setlocale(LC_CTYPE, "C.UTF-8") != nullptr && XSupportsLocale() &&
          XSetLocaleModifiers("@im=none") != nullptr, "Local XIM UTF-8 locale unavailable");
    Client client;
    int event_base{}, error_base{}, major{}, minor{};
    check(XTestQueryExtension(client.display, &event_base, &error_base, &major, &minor), "XTest unavailable in private Xvfb");
    check(native::Host::create({{}, true, 200ms, true}) == std::unexpected(ui::ErrorCode::evaluation_failed),
        "Local commit-only XIM satisfied mandatory inline preedit");
    auto host = must(native::Host::create({{}, true, 200ms}));
    auto& application = host->application();
    check(native::Host::create({{}, false, 0ms}) == std::unexpected(ui::ErrorCode::invalid_argument),
        "Invalid timeout accepted");
    check(host->openWindow({"bad", 0, 200}) == std::unexpected(ui::ErrorCode::invalid_argument),
        "Zero extent accepted");

    std::cerr << "stage: create windows\n";
    Fixture first(*host, {"First X11 Settings", 280, 200, 20, 20, 2.0});
    Fixture second(*host, {"Second X11 Settings", 220, 160, 340, 20, 1.25});
    drain(*host);
    check(first.handle != second.handle && first.surface.window != second.surface.window &&
        first.surface.connection && first.surface.connection == second.surface.connection,
        "Native window generation/shared XCB connection incorrect");
    check(must(host->capabilities(first.handle)).xim_utf8_commit && must(host->capabilities(second.handle)).xim_utf8_commit &&
        !must(host->capabilities(first.handle)).inline_preedit && !must(host->capabilities(first.handle)).ime_spot_request,
        "XIM profile advertised incorrectly");
    XWindowAttributes attributes{};
    check(XGetWindowAttributes(client.display, first.surface.window, &attributes) && attributes.map_state == IsViewable,
        "Actual X11 window not mapped");

    std::cerr << "stage: ASCII\n";
    focus(client, first);
    check(host->setImeSpot(first.handle, first.text_handle, {20, 30}) == std::unexpected(ui::ErrorCode::invalid_argument),
        "Local commit-only XIM accepted a candidate spot");
    key(client, *host, XK_a, true, true);
    check(first.text->text() == "a" && second.text->text().empty() && first.commits == 1, "Native ASCII commit did not isolate windows");
    // A local XIM Compose sequence, not injected UTF-8 and not an external
    // language IME. Add a Compose key only on this disposable Xvfb if absent.
    std::cerr << "stage: XIM compose\n";
    if (!XKeysymToKeycode(client.display, XK_Multi_key)) {
        int first_code{}, last_code{};
        XDisplayKeycodes(client.display, &first_code, &last_code);
        KeySym compose = XK_Multi_key;
        XChangeKeyboardMapping(client.display, last_code, 1, &compose, 1);
        XSync(client.display, False);
        XEvent mapping{};
        while (XCheckTypedEvent(client.display, MappingNotify, &mapping)) XRefreshKeyboardMapping(&mapping.xmapping);
        drain(*host);
    }
    key(client, *host, XK_Multi_key, true, true);
    key(client, *host, XK_apostrophe, true, true);
    check(first.text->text() == "a", "Compose prefix escaped XIM into committed text");
    key(client, *host, XK_e, true, true);
    check(first.text->text() == "aé" && first.commits == 2, "Actual XIM compose did not produce one UTF-8 character");

    std::cerr << "stage: canonical key\n";
    key(client, *host, XK_Tab, true, true);
    check(must(first.input->focus()) == first.button_handle, "Native Tab traversal failed");
    (void)must(application.key(first.handle, {ui::KeyAction::down, {ui::keyCode(ui::LogicalKey::f2)}}));
    check(first.direct_key_reentry_blocked && host->nativeSurface(first.handle).has_value() &&
        host->nativeSurface(second.handle).has_value(), "Direct Core handler closed a native window during dispatch");
    key(client, *host, XK_Control_L, true, false);
    key(client, *host, XK_s, true, true);
    key(client, *host, XK_Control_L, false, true);
    check(first.shortcuts == 1 && first.text->text() == "aé", "Native Ctrl+S compatibility failed");
    key(client, *host, XK_minus, true, true);
    check(first.last_key.chord.key == ui::keyCode(ui::LogicalKey::minus) && first.last_key.action == ui::KeyAction::up,
        "Native punctuation logical mapping failed");
    // Native server delivery of a repeated KeyPress, with explicit release.
    std::cerr << "stage: repeat\n";
    XEvent repeated{};
    repeated.xkey.type = KeyPress;
    repeated.xkey.display = client.display;
    repeated.xkey.window = first.surface.window;
    repeated.xkey.root = DefaultRootWindow(client.display);
    repeated.xkey.keycode = XKeysymToKeycode(client.display, XK_Left);
    repeated.xkey.same_screen = True;
    XSendEvent(client.display, first.surface.window, False, KeyPressMask, &repeated);
    XSendEvent(client.display, first.surface.window, False, KeyPressMask, &repeated);
    repeated.xkey.type = KeyRelease;
    XSendEvent(client.display, first.surface.window, False, KeyReleaseMask, &repeated);
    XSync(client.display, False);
    drain(*host);
    check(first.repeats == 1 && first.last_key.action == ui::KeyAction::up && !first.last_key.repeat,
        "Repeated KeyPress or release contract failed");

    // Native server pointer grab across two physical window extents.
    std::cerr << "stage: grab\n";
    motion(client, *host, 220, 60);
    button(client, *host, 1, true, false);
    check(first.last_hit == ui::LayoutPoint{100, 20} && first.downs == 1 &&
        must(first.input->capturedPointer(1)) == first.button_handle, "Native DPI-scaled pointer did not capture");
    motion(client, *host, 400, 65);
    check(first.last_pointer.action == ui::PointerAction::move && first.last_pointer.x == 190 &&
        second.downs == 0, "Native grab did not keep out-of-window motion on the owner");
    button(client, *host, 1, false, true);
    check(first.ups == 1 && !must(first.input->capturedPointer(1)), "Native pointer release did not retire capture");
    motion(client, *host, 220, 60);
    button(client, *host, 1, true, false);
    check(must(first.input->capturedPointer(1)) == first.button_handle, "Second native capture missing");
    focus(client, second);
    check(first.pointer_cancels == 1 && !must(first.input->capturedPointer(1)), "Native focus loss retained pointer capture");
    button(client, *host, 1, false, true);
    focus(client, first);
    std::cerr << "stage: wheel\n";
    motion(client, *host, 80, 80);
    button(client, *host, 4, true, true);
    check(first.scrolls == 1 && first.scroll.position == ui::LayoutPoint{30, 30} &&
        first.scroll.delta_y == -1 && first.scroll.unit == ui::HostScrollUnit::line && first.scroll.hit == first.text_handle &&
        first.busy_callback, "Native scroll or reentry guard incorrect");
    button(client, *host, 7, true, true);
    check(first.scrolls == 2 && first.scroll.delta_x == 1 && first.scroll.delta_y == 0, "Horizontal wheel mapping failed");

    std::cerr << "stage: resize\n";
    const auto sibling = must(application.state(second.handle)).metrics;
    must(host->resizeWindow(first.handle, 300, 220));
    until(*host, [&] { return must(application.state(first.handle)).metrics.physical_width == 300; }, "ConfigureNotify resize missing");
    check(must(application.state(first.handle)).metrics.physical_height == 220 &&
        must(application.state(second.handle)).metrics == sibling, "Native resize leaked to sibling");
    must(host->setDpiScale(first.handle, 1.5));
    check(must(application.toLogical(first.handle, {150, 90})) == ui::LayoutPoint{100, 60} &&
        host->setDpiScale(first.handle, 0) == std::unexpected(ui::ErrorCode::invalid_argument), "Per-window explicit DPI boundary failed");

    // The native XIM commit-only profile cannot supply inline preedit.
    // Independently exercise the portable IME protocol against these real
    // native focus/unmap transitions; never count this as an external XIM.
    focus(client, first);
    std::cerr << "stage: common preedit\n";
    const auto token = must(application.beginComposition(first.handle));
    must(application.updateComposition(first.handle, token, "한글", {3, 6}));
    check(first.preview == "한글" && first.text->text() == "aé", "Common preedit entered the actual text value");
    check(first.text_reentry_blocked && host->nativeSurface(first.handle).has_value(),
        "Direct Core text callback retired the native window");
    focus(client, second);
    check(first.preview.empty() && first.cancels == 1 && !must(application.state(first.handle)).focused &&
        application.commitComposition(first.handle, token, "stale") == std::unexpected(ui::ErrorCode::stale_handle),
        "Native focus transfer did not retire common IME token");
    // Reset partial local XIM Compose on FocusOut as well.
    focus(client, first);
    key(client, *host, XK_Multi_key, true, true);
    key(client, *host, XK_apostrophe, true, true);
    focus(client, second);
    key(client, *host, XK_e, true, true);
    check(first.text->text() == "aé" && second.text->text() == "e", "Partial XIM Compose crossed native focus");

    std::cerr << "stage: clipboard\n";
    const std::string unicode = "한글🙂";
    focus(client, first);
    must(first.text->setText(unicode));
    key(client, *host, XK_Control_L, true, false);
    key(client, *host, XK_a, true, true);
    key(client, *host, XK_c, true, true);
    key(client, *host, XK_Control_L, false, true);
    const auto clipboard = XInternAtom(client.display, "CLIPBOARD", False);
    const auto utf8 = XInternAtom(client.display, "UTF8_STRING", False);
    const auto targets = XInternAtom(client.display, "TARGETS", False);
    const auto property = XInternAtom(client.display, "GRAPHICSUI_TEST_PEER", False);
    const auto peer = XCreateSimpleWindow(client.display, DefaultRootWindow(client.display), 0, 0, 1, 1, 0, 0, 0);
    check(XGetSelectionOwner(client.display, clipboard) == first.surface.window, "Native clipboard ownership missing");
    auto request = [&](Atom target) {
        XConvertSelection(client.display, clipboard, target, property, peer, CurrentTime);
        XSync(client.display, False);
        XEvent reply{};
        const auto deadline = std::chrono::steady_clock::now() + 2s;
        while (!XCheckTypedEvent(client.display, SelectionNotify, &reply) && std::chrono::steady_clock::now() < deadline)
            (void)must(host->dispatchNext(10ms));
        check(reply.type == SelectionNotify && reply.xselection.requestor == peer, "Peer SelectionNotify missing");
        return reply.xselection.property;
    };
    check(request(utf8) == property, "UTF8_STRING selection conversion failed");
    Atom type{};
    int format{};
    unsigned long count{}, after{};
    unsigned char* bytes{};
    check(XGetWindowProperty(client.display, peer, property, 0, 128, True, utf8, &type, &format, &count, &after, &bytes)
         == Success && type == utf8 && format == 8 && !after && bytes &&
        std::string_view(reinterpret_cast<char*>(bytes), count) == unicode, "External client clipboard bytes differed");
    XFree(bytes);
    check(request(targets) == property, "TARGETS conversion failed");
    bytes = nullptr;
    check(XGetWindowProperty(client.display, peer, property, 0, 8, True, XA_ATOM, &type, &format, &count, &after, &bytes)
        == Success && type == XA_ATOM && format == 32 && count == 2 && bytes &&
        reinterpret_cast<Atom*>(bytes)[0] == targets && reinterpret_cast<Atom*>(bytes)[1] == utf8,
        "Advertised clipboard targets incorrect");
    XFree(bytes);
    check(request(XInternAtom(client.display, "GRAPHICSUI_UNSUPPORTED", False)) == None, "Unsupported clipboard target succeeded");
    XDestroyWindow(client.display, peer);

    focus(client, second);
    key(client, *host, XK_Control_L, true, false);
    key(client, *host, XK_a, true, true);
    key(client, *host, XK_v, true, true);
    key(client, *host, XK_Control_L, false, true);
    check(second.text->text() == unicode && !second.callback_error && !first.callback_error,
        "Common routed copy/paste across native windows failed");
    check(application.writeClipboard(first.handle, "wrong") == std::unexpected(ui::ErrorCode::invalid_argument) &&
        application.writeClipboard(second.handle, std::string(native::clipboard_byte_limit + 1, 'a')) ==
        std::unexpected(ui::ErrorCode::limit_exceeded), "Clipboard focus/size boundary not enforced");

    {
        ExternalOffer offer;
        bool served{};
        std::jthread worker([&] { served = offer.respond("外部🙂"); });
        const auto received = application.readClipboard(second.handle);
        worker.join();
        check(served && received == "外部🙂", "Independent XCB owner did not roundtrip UTF-8");
    }
    {
        ExternalOffer offer;
        bool served{};
        std::jthread worker([&] { served = offer.respond("\xff"); });
        const auto received = application.readClipboard(second.handle);
        worker.join();
        check(served && received == std::unexpected(ui::ErrorCode::invalid_argument), "Invalid external UTF-8 accepted");
    }
    {
        ExternalOffer offer;
        bool served{};
        std::jthread worker([&] { served = offer.respond(std::string(native::clipboard_byte_limit + 1, 'x')); });
        const auto received = application.readClipboard(second.handle);
        worker.join();
        check(served && received == std::unexpected(ui::ErrorCode::limit_exceeded), "Oversize external transfer accepted");
    }
    {
        ExternalOffer silent;
        const auto start = std::chrono::steady_clock::now();
        check(application.readClipboard(second.handle) == std::unexpected(ui::ErrorCode::busy) &&
            std::chrono::steady_clock::now() - start < 2s, "Silent peer did not time out");
    }

    std::cerr << "stage: unmap\n";
    const auto pending = must(application.beginComposition(second.handle));
    must(application.updateComposition(second.handle, pending, "x", {1, 1}));
    XUnmapWindow(client.display, second.surface.window);
    XSync(client.display, False);
    until(*host, [&] { return must(application.state(second.handle)).metrics.minimized; }, "Native UnmapNotify missing");
    check(!must(application.state(second.handle)).focused && second.preview.empty() &&
        application.commitComposition(second.handle, pending, "stale") == std::unexpected(ui::ErrorCode::stale_handle),
        "Native unmap did not retire text/focus");
    XMapWindow(client.display, second.surface.window);
    XSync(client.display, False);
    until(*host, [&] { return !must(application.state(second.handle)).metrics.minimized; }, "Native MapNotify missing");
    check(!must(second.input->focus()), "Remap restored old component focus");
    focus(client, second);
    must(application.writeClipboard(second.handle, "closing"));
    bool wrong_thread{};
    std::thread worker([&] { wrong_thread = host->nativeSurface(second.handle) == std::unexpected(ui::ErrorCode::wrong_thread); });
    worker.join();
    check(wrong_thread, "Foreign UI thread entered X11 host");

    std::cerr << "stage: close\n";
    XEvent close_event{};
    close_event.xclient.type = ClientMessage;
    close_event.xclient.window = second.surface.window;
    close_event.xclient.message_type = XInternAtom(client.display, "WM_PROTOCOLS", False);
    close_event.xclient.format = 32;
    close_event.xclient.data.l[0] = XInternAtom(client.display, "WM_DELETE_WINDOW", False);
    XSendEvent(client.display, second.surface.window, False, NoEventMask, &close_event);
    XSync(client.display, False);
    bool close_requested{};
    const auto until_close = std::chrono::steady_clock::now() + 2s;
    while (!close_requested && std::chrono::steady_clock::now() < until_close) {
        const auto event = must(host->dispatchNext(10ms));
        close_requested = event && event->kind == native::EventKind::close_requested && event->window == second.handle;
    }
    check(close_requested && host->nativeSurface(second.handle).has_value(), "WM_DELETE did not preserve the native window for orderly close");
    must(host->closeWindow(second.handle));
    check(host->nativeSurface(second.handle) == std::unexpected(ui::ErrorCode::stale_handle) &&
        application.state(second.handle) == std::unexpected(ui::ErrorCode::stale_handle) &&
        XGetSelectionOwner(client.display, clipboard) == None && host->nativeSurface(first.handle).has_value(),
        "Closing owner retained an X11/common session or cleared sibling");
    XDestroyWindow(client.display, first.surface.window);
    XSync(client.display, False);
    bool destroyed{};
    const auto until_destroy = std::chrono::steady_clock::now() + 2s;
    while (!destroyed && std::chrono::steady_clock::now() < until_destroy) {
        const auto event = must(host->dispatchNext(10ms));
        destroyed = event && event->kind == native::EventKind::destroyed && event->window == first.handle;
    }
    check(destroyed && host->nativeSurface(first.handle) == std::unexpected(ui::ErrorCode::stale_handle) &&
        application.state(first.handle) == std::unexpected(ui::ErrorCode::stale_handle), "External DestroyNotify retained native/common state");
    must(host->close());
    check(host->dispatchNext() == std::unexpected(ui::ErrorCode::closed), "Host remained open after close");
}
} // namespace

int main() {
    try {
        verify();
        std::cout << "x11_host_checks=" << checks << " native_windows=2 xcb_shared=pass native_key=pass xim_local_compose=pass "
                     "inline_preedit=false native_grab=pass dpi_scroll=pass common_ime_retirement=pass external_clipboard=pass "
                     "clipboard_limits_timeout=pass lifecycle=pass\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}

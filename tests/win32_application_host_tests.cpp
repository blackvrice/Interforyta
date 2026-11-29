#include <graphics-ui/core/application_host.hpp>

#include <windows.h>
#include <windowsx.h>
#include <imm.h>

#include <array>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <utility>

using namespace graphics_ui::core;

namespace {
unsigned checks{};
void check(bool condition, const char* reason) {
    ++checks;
    if (!condition) throw std::runtime_error(reason);
}
template<class T> T require(Result<T> result) {
    if (!result) throw std::runtime_error("Unexpected Host error");
    return std::move(*result);
}
void require(Result<void> result) {
    if (!result) throw std::runtime_error("Unexpected Host error");
}

std::optional<LogicalKey> win32LogicalKey(WPARAM key) noexcept {
    // Only canonical key IDs are forwarded. OEM virtual key values are not
    // portable logical IDs, and text comes through WM_CHAR/IME separately.
    if ((key >= 'A' && key <= 'Z') || (key >= '0' && key <= '9') || (key >= VK_F1 && key <= VK_F24))
        return static_cast<LogicalKey>(key);
    switch (key) {
    case VK_BACK: return LogicalKey::backspace;
    case VK_TAB: return LogicalKey::tab;
    case VK_RETURN: return LogicalKey::enter;
    case VK_SHIFT: case VK_LSHIFT: case VK_RSHIFT: return LogicalKey::shift;
    case VK_CONTROL: case VK_LCONTROL: case VK_RCONTROL: return LogicalKey::control;
    case VK_MENU: case VK_LMENU: case VK_RMENU: return LogicalKey::alt;
    case VK_LWIN: case VK_RWIN: return LogicalKey::meta;
    case VK_ESCAPE: return LogicalKey::escape;
    case VK_SPACE: return LogicalKey::space;
    case VK_PRIOR: return LogicalKey::page_up;
    case VK_NEXT: return LogicalKey::page_down;
    case VK_HOME: return LogicalKey::home;
    case VK_END: return LogicalKey::end;
    case VK_LEFT: return LogicalKey::left;
    case VK_RIGHT: return LogicalKey::right;
    case VK_UP: return LogicalKey::up;
    case VK_DOWN: return LogicalKey::down;
    case VK_INSERT: return LogicalKey::insert;
    case VK_DELETE: return LogicalKey::delete_key;
    case VK_OEM_MINUS: return LogicalKey::minus;
    case VK_OEM_PLUS: return LogicalKey::equal;
    case VK_OEM_4: return LogicalKey::left_bracket;
    case VK_OEM_6: return LogicalKey::right_bracket;
    case VK_OEM_5: return LogicalKey::backslash;
    case VK_OEM_1: return LogicalKey::semicolon;
    case VK_OEM_7: return LogicalKey::apostrophe;
    case VK_OEM_3: return LogicalKey::grave;
    case VK_OEM_COMMA: return LogicalKey::comma;
    case VK_OEM_PERIOD: return LogicalKey::period;
    case VK_OEM_2: return LogicalKey::slash;
    default: return {};
    }
}

struct NativeWindow {
    explicit NativeWindow(ApplicationHost& host) : host(host) {
        HostWindowCallbacks callbacks;
        callbacks.hit_test = [this](LayoutPoint p) {
            last_hit = p;
            return target;
        };
        callbacks.scroll = [this](const HostScrollEvent& event) -> Result<bool> {
            scroll = event;
            ++scroll_count;
            return true;
        };
        callbacks.text = [this](const HostTextEvent& event) -> Result<void> {
            if (event.target != target) return std::unexpected(ErrorCode::stale_handle);
            if (event.action == HostTextAction::start) ++starts;
            if (event.action == HostTextAction::update) {
                preview.assign(event.utf8);
                selection = event.selection;
            }
            if (event.action == HostTextAction::commit) {
                text.append(event.utf8);
                preview.clear();
                ++commits;
            }
            if (event.action == HostTextAction::cancel) {
                preview.clear();
                ++cancels;
            }
            return {};
        };
        // Do not read or overwrite the user's OS clipboard in a hidden fixture.
        callbacks.read_clipboard = [this]() -> Result<std::string> { return clipboard; };
        callbacks.write_clipboard = [this](std::string_view value) -> Result<void> { clipboard.assign(value); return {}; };
        handle = require(host.openWindow({320, 240, 1, false}, std::move(callbacks)));
        auto context = require(host.context(handle));
        input = &context.input;
        require(context.tree.commit(std::array<ComponentSpec, 1>{{{std::nullopt, 1, 1}}}));
        target = require(context.tree.snapshot()).components.front().handle;
        require(input->setFocusable(*target, true));
        require(input->setHandler(*target, [this](const RoutedEvent& event) noexcept {
            if (const auto* key = std::get_if<KeyEvent>(&event.input)) {
                last_key = *key;
                ++keys;
            } else if (const auto* pointer = std::get_if<PointerEvent>(&event.input)) {
                last_pointer = *pointer;
                if (pointer->action == PointerAction::down) {
                    if (!input->capturePointer(pointer->pointer, *target)) callback_error = true;
                }
                if (pointer->action == PointerAction::cancel) ++pointer_cancels;
            }
            return EventReply{true, true};
        }));
        hwnd = CreateWindowExW(0, L"GraphicsUIHostProtocolFixture", L"Hidden protocol fixture",
            WS_OVERLAPPEDWINDOW, 0, 0, 320, 240, nullptr, nullptr, GetModuleHandleW(nullptr), this);
        check(hwnd != nullptr && !IsWindowVisible(hwnd), "Hidden HWND not created");
        const auto client = clientExtent();
        require(host.setMetrics(handle, {client.first, client.second, 1, false}));
    }

    ~NativeWindow() {
        if (hwnd) DestroyWindow(hwnd);
    }
    NativeWindow(const NativeWindow&) = delete;
    NativeWindow& operator=(const NativeWindow&) = delete;

    std::pair<std::uint32_t, std::uint32_t> clientExtent() const {
        RECT rect{};
        if (!GetClientRect(hwnd, &rect)) throw std::runtime_error("GetClientRect failed");
        return {static_cast<std::uint32_t>(rect.right - rect.left), static_cast<std::uint32_t>(rect.bottom - rect.top)};
    }

    void send(UINT message, WPARAM wparam = 0, LPARAM lparam = 0) {
        SendMessageW(hwnd, message, wparam, lparam);
        if (failure) std::rethrow_exception(failure);
    }

    void character(wchar_t code) {
        if (composition) return;
        if (code >= 0xd800 && code <= 0xdbff) {
            high_surrogate = code;
            return;
        }
        const auto high = std::exchange(high_surrogate, wchar_t{});
        if (code < 32 || code == 127) return;
        const bool low = code >= 0xdc00 && code <= 0xdfff;
        if (low && !high) return;
        const wchar_t source[]{high, code};
        char utf8[4]{};
        const auto count = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS,
            low ? source : source + 1, low ? 2 : 1, utf8, sizeof(utf8), nullptr, nullptr);
        if (count) require(host.commitText(handle, {utf8, static_cast<std::size_t>(count)}));
    }

    void changedFocus(bool focused) {
        require(host.setFocused(handle, focused));
        if (focused) require(input->setFocus(target));
        else {
            composition.reset();
            high_surrogate = 0;
        }
    }

    LRESULT route(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
        switch (message) {
        case WM_SETFOCUS: changedFocus(true); return 0;
        case WM_KILLFOCUS: changedFocus(false); return 0;
        case WM_SIZE: {
            const auto metrics = require(host.state(handle)).metrics;
            const bool minimized = wparam == SIZE_MINIMIZED;
            require(host.setMetrics(handle, {LOWORD(lparam), HIWORD(lparam), metrics.dpi_scale, minimized}));
            if (minimized) { composition.reset(); high_surrogate = 0; }
            return 0;
        }
        case WM_DPICHANGED: {
            auto metrics = require(host.state(handle)).metrics;
            metrics.dpi_scale = HIWORD(wparam) / 96.;
            require(host.setMetrics(handle, metrics));
            return 0;
        }
        case WM_KEYDOWN: case WM_KEYUP: case WM_SYSKEYDOWN: case WM_SYSKEYUP:
            if (!composition) {
                const auto key = win32LogicalKey(wparam);
                if (key) {
                    const bool down = message == WM_KEYDOWN || message == WM_SYSKEYDOWN;
                    require(host.key(handle, {down ? KeyAction::down : KeyAction::up, {keyCode(*key), modifiers},
                        down && (static_cast<std::uintptr_t>(lparam) & (std::uintptr_t{1} << 30)) != 0}));
                }
            }
            return 0;
        case WM_CHAR: character(static_cast<wchar_t>(wparam)); return 0;
        case WM_LBUTTONDOWN: case WM_LBUTTONUP: case WM_MOUSEMOVE: {
            auto action = PointerAction::move;
            if (message == WM_LBUTTONDOWN) action = PointerAction::down;
            if (message == WM_LBUTTONUP) action = PointerAction::up;
            require(host.pointer(handle, {action, 1, static_cast<double>(GET_X_LPARAM(lparam)),
                static_cast<double>(GET_Y_LPARAM(lparam)), action == PointerAction::move ? PointerButton::none : PointerButton::primary,
                modifiers}));
            return 0;
        }
        case WM_CAPTURECHANGED: case WM_CANCELMODE: require(host.cancelPointers(handle)); return 0;
        case WM_MOUSEWHEEL: case WM_MOUSEHWHEEL: {
            POINT point{GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam)};
            if (!ScreenToClient(window, &point)) throw std::runtime_error("ScreenToClient failed");
            const auto steps = static_cast<double>(GET_WHEEL_DELTA_WPARAM(wparam)) / WHEEL_DELTA;
            require(host.scroll(handle, {{static_cast<double>(point.x), static_cast<double>(point.y)},
                message == WM_MOUSEHWHEEL ? steps : 0., message == WM_MOUSEWHEEL ? -steps : 0., HostScrollUnit::line, modifiers}));
            return 0;
        }
        // Real Win32 IME message IDs/order, injected deterministic payload
        // instead of a foreground IMM32 candidate session. The existing native
        // Settings IME bridge stays unchanged and full OS acceptance is P11-11.
        case WM_IME_STARTCOMPOSITION:
            high_surrogate = 0;
            composition = require(host.beginComposition(handle));
            return 0;
        case WM_IME_COMPOSITION:
            if (composition) {
                if (lparam & GCS_RESULTSTR) {
                    require(host.commitComposition(handle, *composition, ime_result));
                    composition.reset();
                } else if (lparam & GCS_COMPSTR) {
                    require(host.updateComposition(handle, *composition, ime_preview, ime_selection));
                }
            }
            return 0;
        case WM_IME_ENDCOMPOSITION:
            if (composition) {
                require(host.cancelComposition(handle, *composition));
                composition.reset();
            }
            return 0;
        case WM_IME_CHAR: return 0; // Do not duplicate committed IME result.
        case WM_NCDESTROY:
            require(host.closeWindow(handle));
            hwnd = nullptr;
            SetWindowLongPtrW(window, GWLP_USERDATA, 0);
            return DefWindowProcW(window, message, wparam, lparam);
        default: return DefWindowProcW(window, message, wparam, lparam);
        }
    }

    static LRESULT CALLBACK procedure(HWND window, UINT message, WPARAM wparam, LPARAM lparam) noexcept {
        if (message == WM_NCCREATE) {
            const auto* create = reinterpret_cast<const CREATESTRUCTW*>(lparam);
            SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(create->lpCreateParams));
        }
        auto* self = reinterpret_cast<NativeWindow*>(GetWindowLongPtrW(window, GWLP_USERDATA));
        if (!self) return DefWindowProcW(window, message, wparam, lparam);
        try {
            return self->route(window, message, wparam, lparam);
        } catch (...) {
            self->failure = std::current_exception();
            return 0;
        }
    }

    ApplicationHost& host;
    HostWindowHandle handle;
    InputDispatcher* input{};
    std::optional<ComponentHandle> target;
    HWND hwnd{};
    std::exception_ptr failure;
    KeyModifiers modifiers = KeyModifiers::none;
    std::optional<HostCompositionHandle> composition;
    wchar_t high_surrogate{};
    std::string text, preview, ime_preview, ime_result, clipboard;
    TextSelection selection, ime_selection;
    LayoutPoint last_hit;
    HostScrollEvent scroll;
    KeyEvent last_key;
    PointerEvent last_pointer;
    unsigned keys{}, starts{}, commits{}, cancels{}, pointer_cancels{}, scroll_count{};
    bool callback_error{};
};

void verify() {
    WNDCLASSW cls{};
    cls.lpfnWndProc = NativeWindow::procedure;
    cls.hInstance = GetModuleHandleW(nullptr);
    cls.lpszClassName = L"GraphicsUIHostProtocolFixture";
    check(RegisterClassW(&cls) != 0, "RegisterClassW failed");
    auto host = require(ApplicationHost::create());
    {
        NativeWindow first(*host), second(*host);
        check(first.hwnd != second.hwnd && first.handle != second.handle && first.target != second.target,
            "Native window session identity alias");
        first.send(WM_SETFOCUS);
        first.send(WM_DPICHANGED, MAKEWPARAM(144, 144));
        second.send(WM_DPICHANGED, MAKEWPARAM(192, 192));
        first.send(WM_SIZE, SIZE_RESTORED, MAKELPARAM(300, 180));
        check(require(host->state(first.handle)).metrics == HostWindowMetrics{300, 180, 1.5, false} &&
            require(host->state(second.handle)).metrics.dpi_scale == 2, "Independent native metrics not updated");
        first.send(WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(150, 90));
        check(first.last_pointer.x == 100 && first.last_pointer.y == 60 && require(first.input->capturedPointer(1)) == first.target,
            "Native physical pointer not normalized");
        first.send(WM_CAPTURECHANGED);
        check(first.pointer_cancels == 1 && !require(first.input->capturedPointer(1)), "Native capture cancellation failed");
        first.modifiers = KeyModifiers::control;
        first.send(WM_KEYDOWN, 'S');
        check(first.last_key.chord == KeyChord{keyCode(LogicalKey::s), KeyModifiers::control} && !first.last_key.repeat,
            "Native legacy shortcut key mapping failed");
        first.send(WM_KEYDOWN, VK_LEFT, 1L << 30);
        check(first.last_key.chord.key == left_key && first.last_key.repeat, "Native key repeat mapping failed");
        first.send(WM_KEYUP, VK_LEFT, 1L << 30);
        check(first.last_key.action == KeyAction::up && !first.last_key.repeat, "Native key release mapping failed");
        first.send(WM_KEYDOWN, VK_OEM_MINUS);
        check(first.last_key.chord.key == keyCode(LogicalKey::minus), "OEM native value leaked");
        first.modifiers = KeyModifiers::none;
        first.send(WM_CHAR, 0xd83d);
        first.send(WM_CHAR, 0xde42);
        check(first.text == "🙂", "UTF-16 surrogate pair did not become UTF-8");
        first.send(WM_IME_STARTCOMPOSITION);
        first.ime_preview = "ㅎ";
        first.ime_selection = {3, 3};
        first.send(WM_IME_COMPOSITION, 0, GCS_COMPSTR);
        check(first.preview == "ㅎ" && first.text == "🙂" && first.selection == TextSelection{3, 3}, "Native preview committed early");
        first.ime_result = "한";
        first.send(WM_IME_COMPOSITION, 0, GCS_RESULTSTR);
        first.send(WM_IME_CHAR, L'한');
        first.send(WM_IME_ENDCOMPOSITION);
        check(first.text == "🙂한" && first.commits == 2 && first.preview.empty(), "Native IME result duplicated or lost");
        first.send(WM_IME_STARTCOMPOSITION);
        first.send(WM_IME_COMPOSITION, 0, GCS_COMPSTR);
        first.send(WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(150, 90));
        first.send(WM_KILLFOCUS);
        second.send(WM_SETFOCUS);
        first.send(WM_IME_COMPOSITION, 0, GCS_RESULTSTR);
        first.send(WM_IME_ENDCOMPOSITION);
        check(first.preview.empty() && first.cancels == 1 && first.text == "🙂한" && first.pointer_cancels == 2 &&
            !require(host->state(first.handle)).focused && require(host->state(second.handle)).focused,
            "Native cross-window focus transition leaked input");
        second.send(WM_CHAR, 0xde42);
        check(second.text.empty(), "Surrogate from previous window transferred");
        second.send(WM_CHAR, L'A');
        check(second.text == "A", "Second window text did not route independently");
        POINT screen{80, 60};
        check(ClientToScreen(second.hwnd, &screen) != FALSE, "ClientToScreen failed");
        second.send(WM_MOUSEWHEEL, MAKEWPARAM(0, WHEEL_DELTA),
            MAKELPARAM(static_cast<short>(screen.x), static_cast<short>(screen.y)));
        check(second.scroll_count == 1 && second.scroll.position == LayoutPoint{40, 30} && second.scroll.delta_y == -1,
            "Native wheel screen-to-client/DPI conversion failed");
        require(host->writeClipboard(second.handle, "clipboard fixture"));
        check(require(host->readClipboard(second.handle)) == "clipboard fixture" && first.clipboard.empty(),
            "Native fixture clipboard routing failed");
        second.send(WM_SIZE, SIZE_MINIMIZED, MAKELPARAM(0, 0));
        check(require(host->state(second.handle)).metrics.minimized && !require(host->state(second.handle)).focused,
            "Native minimize preserved focus");
        second.send(WM_SIZE, SIZE_RESTORED, MAKELPARAM(400, 300));
        second.send(WM_SETFOCUS);
        check(require(host->state(second.handle)).metrics == HostWindowMetrics{400, 300, 2, false},
            "Native restore metrics mismatch");
        auto old = first.handle;
        check(DestroyWindow(first.hwnd) != FALSE && !first.hwnd && !first.failure, "Native teardown failed");
        check(host->state(old) == std::unexpected(ErrorCode::stale_handle) && require(host->state(second.handle)).focused &&
            !first.callback_error && !second.callback_error, "Native destroy retained old state or affected second window");
    }
    require(host->close());
    check(UnregisterClassW(cls.lpszClassName, cls.hInstance) != FALSE, "UnregisterClassW failed");
}
} // namespace

int main() {
    try {
        verify();
        std::cout << "win32_application_host_checks=" << checks << " hidden_hwnds=2 message_protocol=pass "
            "dpi=pass key=pass pointer=pass scroll=pass utf16=pass ime_fixture=pass clipboard_fixture=pass lifecycle=pass\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}

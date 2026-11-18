#include "win32.hpp"
#include <imm.h>
#include <windowsx.h>
#include <stdexcept>
#include <wrl/client.h>

namespace graphics_ui::platform_input {
namespace {
constexpr auto window_class = L"GraphicsUI.PlatformInputStudy";
constexpr DWORD composition_bits = GCS_COMPSTR | GCS_COMPATTR | GCS_COMPCLAUSE | GCS_COMPREADSTR
    | GCS_COMPREADATTR | GCS_COMPREADCLAUSE | GCS_CURSORPOS | GCS_DELTASTART
    | GCS_RESULTSTR | GCS_RESULTCLAUSE | GCS_RESULTREADSTR | GCS_RESULTREADCLAUSE;

struct ImmContext {
    HWND hwnd;
    HIMC context;
    ~ImmContext() { if (context) ImmReleaseContext(hwnd, context); }
};
}

std::optional<std::u16string> read_imm_text(HWND hwnd, DWORD index) {
    if (index != GCS_COMPSTR && index != GCS_RESULTSTR) return {};
    const ImmContext owned{hwnd, ImmGetContext(hwnd)};
    if (!owned.context) return {};
    const LONG bytes = ImmGetCompositionStringW(owned.context, index, nullptr, 0);
    if (bytes < 0 || bytes > 8192 || bytes % sizeof(wchar_t) != 0) return {};
    if (!bytes) return std::u16string{};
    std::wstring buffer(bytes / sizeof(wchar_t), L'\0');
    if (ImmGetCompositionStringW(owned.context, index, buffer.data(), bytes) != bytes) return {};
    std::u16string decoded(buffer.begin(), buffer.end());
    if (!valid_text(decoded)) return {};
    return decoded;
}

Window::Window(std::vector<Node> nodes, ImeReader reader) : reader_(std::move(reader)) {
    if (!reader_) throw std::invalid_argument("Missing IME reader");
    model_.replace(std::move(nodes));
    const auto instance = GetModuleHandleW(nullptr);
    WNDCLASSW wc{};
    wc.lpfnWndProc = procedure;
    wc.hInstance = instance;
    wc.lpszClassName = window_class;
    if (!RegisterClassW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
        throw std::runtime_error("RegisterClassW failed");
    if (!CreateWindowExW(WS_EX_TOOLWINDOW, window_class, L"GraphicsUI input research", WS_POPUP,
                        32, 45, 240, 160, nullptr, nullptr, instance, this))
        throw std::runtime_error("CreateWindowExW failed");
    try {
        publish(automation_, hwnd_, model_);
    } catch (...) {
        DestroyWindow(hwnd_);
        throw;
    }
}
Window::~Window() {
    if (hwnd_) {
        if (GetCapture() == hwnd_) ReleaseCapture();
        DestroyWindow(hwnd_);
    }
}

void Window::sync_capture() {
    if (model_.capture()) {
        if (GetCapture() != hwnd_) SetCapture(hwnd_);
        if (GetCapture() != hwnd_) model_.capture_lost();
    } else if (GetCapture() == hwnd_) {
        ReleaseCapture();
    }
}
void Window::sync_input() {
    if (!model_.composition()) ticket_.reset();
    sync_capture();
    publish(automation_, hwnd_, model_);
}
void Window::replace(std::vector<Node> nodes) {
    model_.replace(std::move(nodes));
    high_surrogate_ = 0;
    sync_input();
}

void Window::ime_change(LPARAM flags) {
    if (!(flags & composition_bits)) {
        if (ticket_) model_.end(*ticket_);
        ticket_.reset();
        return;
    }
    if (!ticket_) {
        ++counts_.ime_rejected;
        return;
    }
    if (flags & GCS_RESULTSTR) {
        const auto text = reader_(hwnd_, GCS_RESULTSTR);
        if (!text || !model_.commit(*ticket_, *text)) {
            ++counts_.ime_rejected;
            return;
        }
        ++counts_.ime_result;
        ticket_.reset();
        if (flags & GCS_COMPSTR) ticket_ = model_.start();
    }
    if ((flags & GCS_COMPSTR) && ticket_) {
        const auto text = reader_(hwnd_, GCS_COMPSTR);
        if (text && model_.update(*ticket_, *text)) ++counts_.ime_update;
        else ++counts_.ime_rejected;
    }
}

void Window::character(char16_t value) {
    if (0xd800 <= value && value <= 0xdbff) {
        high_surrogate_ = value;
        return;
    }
    if (0xdc00 <= value && value <= 0xdfff) {
        if (high_surrogate_) {
            const char16_t text[] = {high_surrogate_, value};
            model_.type(std::u16string_view(text, 2));
        }
    } else if (value >= 32 && value != 127) {
        model_.type(std::u16string_view(&value, 1));
    }
    high_surrogate_ = 0;
}

LRESULT Window::handle(UINT msg, WPARAM w, LPARAM l) {
    switch (msg) {
    case WM_SETFOCUS:
        ++counts_.gained_focus;
        model_.activate(true);
        break;
    case WM_KILLFOCUS:
        ++counts_.lost_focus;
        model_.activate(false);
        high_surrogate_ = 0;
        break;
    case WM_LBUTTONDOWN:
        if (GetFocus() != hwnd_) SetFocus(hwnd_);
        model_.pointer(Event::press, GET_X_LPARAM(l), GET_Y_LPARAM(l));
        high_surrogate_ = 0;
        break;
    case WM_MOUSEMOVE:
        model_.pointer(Event::move, GET_X_LPARAM(l), GET_Y_LPARAM(l));
        break;
    case WM_LBUTTONUP:
        model_.pointer(Event::release, GET_X_LPARAM(l), GET_Y_LPARAM(l));
        break;
    case WM_CAPTURECHANGED:
        ++counts_.capture_changed;
        model_.capture_lost();
        // The new capture belongs to the indicated HWND. Never reclaim it here.
        publish(automation_, hwnd_, model_);
        return 0;
    case WM_CANCELMODE:
        model_.cancel_mode();
        high_surrogate_ = 0;
        break;
    case WM_KEYDOWN:
        if (w == VK_TAB && !model_.composition()) {
            model_.key(VK_TAB);
            model_.tab((GetKeyState(VK_SHIFT) & 0x8000) != 0);
            high_surrogate_ = 0;
        } else {
            model_.key(static_cast<int>(w));
        }
        break;
    case WM_CHAR:
        character(static_cast<char16_t>(w));
        break;
    case WM_IME_STARTCOMPOSITION:
        ++counts_.ime_start;
        ticket_ = model_.start();
        high_surrogate_ = 0;
        break;
    case WM_IME_COMPOSITION:
        ime_change(l);
        break;
    case WM_IME_ENDCOMPOSITION:
        ++counts_.ime_end;
        if (ticket_) model_.end(*ticket_);
        ticket_.reset();
        break;
    case WM_IME_CHAR:
        // The result string is committed on WM_IME_COMPOSITION.
        return 0;
    case WM_GETOBJECT:
        if (static_cast<LONG>(l) == UiaRootObjectId) {
            ++counts_.automation_requests;
            Microsoft::WRL::ComPtr<IRawElementProviderSimple> provider;
            if (SUCCEEDED(automation_root(automation_, provider.GetAddressOf())))
                return UiaReturnRawElementProvider(hwnd_, w, l, provider.Get());
            return 0;
        }
        return DefWindowProcW(hwnd_, msg, w, l);
    case WM_MOVE:
    case WM_SHOWWINDOW:
        publish(automation_, hwnd_, model_);
        return DefWindowProcW(hwnd_, msg, w, l);
    case WM_NCDESTROY: {
        const auto native = hwnd_;
        automation_->current.store(nullptr);
        model_.activate(false);
        SetWindowLongPtrW(native, GWLP_USERDATA, 0);
        hwnd_ = nullptr;
        return DefWindowProcW(native, msg, w, l);
    }
    default: return DefWindowProcW(hwnd_, msg, w, l);
    }
    sync_input();
    return 0;
}

LRESULT CALLBACK Window::procedure(HWND hwnd, UINT msg, WPARAM w, LPARAM l) noexcept {
    auto* owner = reinterpret_cast<Window*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (msg == WM_NCCREATE) {
        owner = static_cast<Window*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);
        owner->hwnd_ = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(owner));
    }
    if (!owner) return DefWindowProcW(hwnd, msg, w, l);
    try {
        return owner->handle(msg, w, l);
    } catch (...) {
        owner->dispatch_failed_ = true;
        return msg == WM_NCCREATE ? FALSE : 0;
    }
}
} // namespace graphics_ui::platform_input

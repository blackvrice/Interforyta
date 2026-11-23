#pragma once

#include "runtime_components_frame.hpp"
#include "runtime_components_phases.hpp"
#include <windows.h>
#include <optional>
#include <string_view>
#include <utility>

namespace r4 {
enum class PreviewAction { none, space, enter, right, escape, close, quit };

struct PreviewInput {
    PreviewAction action = PreviewAction::none;
    PhaseClock::time_point accepted{};
};

inline std::string_view action_name(PreviewAction action) {
    switch (action) {
    case PreviewAction::space: return "space";
    case PreviewAction::enter: return "enter";
    case PreviewAction::right: return "right";
    case PreviewAction::escape: return "escape";
    case PreviewAction::close: return "close";
    case PreviewAction::quit: return "quit";
    case PreviewAction::none: return "none";
    }
    return "none";
}

inline bool advances(PreviewAction action) {
    return action == PreviewAction::space || action == PreviewAction::enter || action == PreviewAction::right;
}

class PreviewBitmap {
    BITMAPINFO info_{};
    std::vector<unsigned char> bgra_;

public:
    explicit PreviewBitmap(const RgbFrame& frame) {
        if (frame.width <= 0 || frame.pixels.size() != static_cast<std::size_t>(frame.width) * frame_height * 3)
            throw std::runtime_error("R4 invalid preview frame");
        info_.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        info_.bmiHeader.biWidth = frame.width;
        info_.bmiHeader.biHeight = -frame_height;
        info_.bmiHeader.biPlanes = 1;
        info_.bmiHeader.biBitCount = 32;
        info_.bmiHeader.biCompression = BI_RGB;
        bgra_.resize(frame.pixels.size() / 3 * 4);
        for (std::size_t i = 0, j = 0; i < frame.pixels.size(); i += 3, j += 4) {
            bgra_[j] = frame.pixels[i + 2];
            bgra_[j + 1] = frame.pixels[i + 1];
            bgra_[j + 2] = frame.pixels[i];
        }
    }

    bool paint(HDC dc, int x, int y, int width, int height) const {
        SetStretchBltMode(dc, COLORONCOLOR);
        const int result = StretchDIBits(dc, x, y, width, height,
            0, 0, info_.bmiHeader.biWidth, frame_height,
            bgra_.data(), &info_, DIB_RGB_COLORS, SRCCOPY);
        return result > 0;
    }

    int width() const { return info_.bmiHeader.biWidth; }

    template<class Paint>
    RgbFrame memory_readback(Paint paint_target) const {
        struct Surface {
            HDC dc = CreateCompatibleDC(nullptr);
            HBITMAP bitmap = nullptr;
            HGDIOBJ original = nullptr;
            ~Surface() {
                if (original && original != HGDI_ERROR)
                    SelectObject(dc, original);
                if (bitmap)
                    DeleteObject(bitmap);
                if (dc)
                    DeleteDC(dc);
            }
        } surface;
        if (!surface.dc)
            throw std::runtime_error("R4 memory preview DC unavailable");
        void* bits = nullptr;
        surface.bitmap = CreateDIBSection(surface.dc, &info_, DIB_RGB_COLORS, &bits, nullptr, 0);
        if (!surface.bitmap || !bits)
            throw std::runtime_error("R4 memory preview bitmap unavailable");
        surface.original = SelectObject(surface.dc, surface.bitmap);
        if (!surface.original || surface.original == HGDI_ERROR ||
            !paint_target(surface.dc) || !GdiFlush())
            throw std::runtime_error("R4 memory preview paint failed");

        const auto* bgr = static_cast<const unsigned char*>(bits);
        RgbFrame result{width(), std::vector<unsigned char>(bgra_.size() / 4 * 3)};
        for (std::size_t i = 0, j = 0; i < result.pixels.size(); i += 3, j += 4) {
            result.pixels[i] = bgr[j + 2];
            result.pixels[i + 1] = bgr[j + 1];
            result.pixels[i + 2] = bgr[j];
        }
        return result;
    }
};

class PreviewWindow {
    static constexpr wchar_t class_name_[] = L"GraphicsUIR4Preview";
    static constexpr LPARAM previous_key_down_ = LPARAM{1} << 30;
    HINSTANCE instance_ = GetModuleHandleW(nullptr);
    HWND window_ = nullptr;
    std::optional<PreviewBitmap> bitmap_;
    PreviewInput input_;
    bool painted_ = false;

    static PreviewAction advance_key(WPARAM key) {
        switch (key) {
        case VK_SPACE: return PreviewAction::space;
        case VK_RETURN: return PreviewAction::enter;
        case VK_RIGHT: return PreviewAction::right;
        default: return PreviewAction::none;
        }
    }

    static void dispatch(const MSG& message) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }

    static LRESULT CALLBACK procedure(HWND hwnd, UINT message, WPARAM key, LPARAM data) {
        if (message == WM_NCCREATE) {
            const auto* create = reinterpret_cast<const CREATESTRUCTW*>(data);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(create->lpCreateParams));
        }
        auto* self = reinterpret_cast<PreviewWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (!self)
            return DefWindowProcW(hwnd, message, key, data);

        switch (message) {
        case WM_PAINT:
            self->paint(hwnd);
            return 0;
        case WM_PRINTCLIENT:
            return self->paint_client(hwnd, reinterpret_cast<HDC>(key));
        case WM_KEYDOWN: {
            if (key == VK_ESCAPE) {
                self->input_ = {PreviewAction::escape};
                DestroyWindow(hwnd);
                return 0;
            }
            const auto advance = advance_key(key);
            if (advance != PreviewAction::none) {
                if ((data & previous_key_down_) == 0 && self->input_.action == PreviewAction::none)
                    self->input_ = {advance, PhaseClock::now()};
                return 0;
            }
            break;
        }
        case WM_DESTROY:
            if (self->input_.action != PreviewAction::escape)
                self->input_ = {PreviewAction::close};
            self->window_ = nullptr;
            return 0;
        }
        return DefWindowProcW(hwnd, message, key, data);
    }

    bool paint_client(HWND hwnd, HDC dc) {
        RECT client{};
        if (!dc || !GetClientRect(hwnd, &client))
            return false;
        FillRect(dc, &client, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
        if (!bitmap_ || client.right <= 0 || client.bottom <= 0)
            return false;
        const double scale = std::min(static_cast<double>(client.right) / bitmap_->width(),
                                      static_cast<double>(client.bottom) / frame_height);
        const int width = std::max(1, static_cast<int>(bitmap_->width() * scale));
        const int height = std::max(1, static_cast<int>(frame_height * scale));
        return bitmap_->paint(dc, (client.right - width) / 2,
                              (client.bottom - height) / 2, width, height);
    }

    void paint(HWND hwnd) {
        PAINTSTRUCT update{};
        auto dc = BeginPaint(hwnd, &update);
        painted_ = paint_client(hwnd, dc);
        EndPaint(hwnd, &update);
    }

    void create(const wchar_t* title, DWORD style, int width, int height) {
        window_ = CreateWindowExW(0, class_name_, title, style, CW_USEDEFAULT, CW_USEDEFAULT,
                                  width, height, nullptr, nullptr, instance_, this);
        if (!window_)
            throw std::runtime_error("R4 preview window creation failed");
    }

public:
    PreviewWindow() {
        WNDCLASSW wc{};
        wc.style = CS_HREDRAW | CS_VREDRAW;
        wc.lpfnWndProc = procedure;
        wc.hInstance = instance_;
        wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
        wc.lpszClassName = class_name_;
        if (!RegisterClassW(&wc))
            throw std::runtime_error("R4 preview class registration failed");
    }
    PreviewWindow(const PreviewWindow&) = delete;
    PreviewWindow& operator=(const PreviewWindow&) = delete;
    ~PreviewWindow() {
        if (window_)
            DestroyWindow(window_);
        UnregisterClassW(class_name_, instance_);
    }

    PhaseClock::time_point show(const RgbFrame& frame, std::string_view framework, std::string_view operation, int count) {
        bitmap_.emplace(frame);
        painted_ = false;
        std::wstring title = L"GraphicsUI R4 | ";
        title.append(framework.begin(), framework.end());
        title += L" | ";
        title.append(operation.begin(), operation.end());
        title += L" | " + std::to_wstring(count) + L" cards | Space: next  Esc: close";
        if (!window_) {
            create(title.c_str(), WS_OVERLAPPEDWINDOW, 1000, 700);
            if (!SetWindowPos(window_, nullptr, 0, 0, 0, 0,
                              SWP_SHOWWINDOW | SWP_NOACTIVATE | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER))
                throw std::runtime_error("R4 preview window could not be shown");
        } else {
            SetWindowTextW(window_, title.c_str());
        }
        if (!InvalidateRect(window_, nullptr, FALSE) || !UpdateWindow(window_) || !painted_ || !GdiFlush())
            throw std::runtime_error("R4 preview window paint failed");
        const auto completed = PhaseClock::now();
        if (!IsWindowVisible(window_) || IsIconic(window_))
            throw std::runtime_error("R4 preview window is hidden or minimized");
        return completed;
    }

    RgbFrame hidden_readback(const RgbFrame& frame) {
        bitmap_.emplace(frame);
        if (!window_)
            create(L"GraphicsUI R4 hidden paint check", WS_POPUP, frame.width, frame_height);
        else if (!SetWindowPos(window_, nullptr, 0, 0, frame.width, frame_height,
                               SWP_NOACTIVATE | SWP_NOMOVE | SWP_NOZORDER))
            throw std::runtime_error("R4 hidden preview resize failed");
        RECT client{};
        if (IsWindowVisible(window_) || !GetClientRect(window_, &client) ||
            client.right != frame.width || client.bottom != frame_height)
            throw std::runtime_error("R4 hidden preview client bounds differ");
        return bitmap_->memory_readback([&](HDC dc) {
            return SendMessageW(window_, WM_PRINTCLIENT, reinterpret_cast<WPARAM>(dc), PRF_CLIENT) != 0;
        });
    }

    std::vector<std::string_view> verify_hidden_input() {
        std::vector<std::string_view> checks;
        const auto probe = [&](std::string_view name, UINT message, WPARAM key, LPARAM flags, PreviewAction expected) {
            MSG posted{};
            if (!window_ || IsWindowVisible(window_) || GetForegroundWindow() == window_ ||
                !PostMessageW(window_, message, key, flags) ||
                !PeekMessageW(&posted, window_, message, message, PM_REMOVE) ||
                posted.hwnd != window_ || posted.message != message || posted.wParam != key || posted.lParam != flags)
                throw std::runtime_error("R4 hidden input delivery failed: " + std::string(name));
            dispatch(posted);
            const auto input = std::exchange(input_, PreviewInput{});
            if (input.action != expected || advances(expected) != (input.accepted != PhaseClock::time_point{}) ||
                ((expected == PreviewAction::escape || expected == PreviewAction::close) != (window_ == nullptr)))
                throw std::runtime_error("R4 hidden input behavior differs: " + std::string(name));
            checks.push_back(name);
        };
        probe("unrelated-key", WM_KEYDOWN, 'A', 1, PreviewAction::none);
        probe("repeat-space", WM_KEYDOWN, VK_SPACE, previous_key_down_ | 1, PreviewAction::none);
        probe("repeat-enter", WM_KEYDOWN, VK_RETURN, previous_key_down_ | 1, PreviewAction::none);
        probe("repeat-right", WM_KEYDOWN, VK_RIGHT, previous_key_down_ | 1, PreviewAction::none);
        probe("space", WM_KEYDOWN, VK_SPACE, 1, PreviewAction::space);
        probe("enter", WM_KEYDOWN, VK_RETURN, 1, PreviewAction::enter);
        probe("right", WM_KEYDOWN, VK_RIGHT, 1, PreviewAction::right);
        probe("escape", WM_KEYDOWN, VK_ESCAPE, 1, PreviewAction::escape);
        create(L"GraphicsUI R4 hidden input check", WS_POPUP, 1, 1);
        probe("close", WM_CLOSE, 0, 0, PreviewAction::close);
        return checks;
    }

    PreviewInput wait_for_action() {
        MSG message{};
        while (window_ && input_.action == PreviewAction::none) {
            const int status = GetMessageW(&message, nullptr, 0, 0);
            if (status < 0)
                throw std::runtime_error("R4 preview message retrieval failed");
            if (status == 0)
                return {PreviewAction::quit};
            dispatch(message);
        }
        return std::exchange(input_, PreviewInput{});
    }
};
}

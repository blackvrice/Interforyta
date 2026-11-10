#pragma once

#include "runtime_components_frame.hpp"
#include <windows.h>
#include <optional>
#include <string_view>

namespace r4 {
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
    HINSTANCE instance_ = GetModuleHandleW(nullptr);
    HWND window_ = nullptr;
    std::optional<PreviewBitmap> bitmap_;
    bool next_ = false;
    bool painted_ = false;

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
        case WM_KEYDOWN:
            if (key == VK_ESCAPE) {
                DestroyWindow(hwnd);
                return 0;
            }
            if (key == VK_SPACE || key == VK_RETURN || key == VK_RIGHT) {
                if ((data & (LPARAM{1} << 30)) == 0)
                    self->next_ = true;
                return 0;
            }
            break;
        case WM_DESTROY:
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

    void show(const RgbFrame& frame, std::string_view framework, std::string_view operation, int count) {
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
        InvalidateRect(window_, nullptr, FALSE);
        UpdateWindow(window_);
        if (!painted_)
            throw std::runtime_error("R4 preview window paint failed");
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

    bool wait_for_next() {
        next_ = false;
        MSG message{};
        while (window_ && !next_) {
            const int status = GetMessageW(&message, nullptr, 0, 0);
            if (status <= 0)
                return false;
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        return window_ && next_;
    }
};
}

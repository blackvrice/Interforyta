#pragma once

#include "../headless/settings_inspection.hpp"

#include <windows.h>

#include <locale>
#include <sstream>

namespace graphics_ui::example::win32 {

struct DestroyWindowOnExit {
    void operator()(HWND window) const { if (IsWindow(window)) DestroyWindow(window); }
};
using SettingsHwnd = std::unique_ptr<std::remove_pointer_t<HWND>, DestroyWindowOnExit>;

class SettingsToolPanel {
public:
    SettingsToolPanel(HWND owner, const wchar_t* title) {
        constexpr auto class_name = L"GraphicsUISettingsInspector";
        const auto instance = GetModuleHandleW(nullptr);
        static const ATOM registered = [instance, class_name] {
            WNDCLASSW kind{};
            kind.lpfnWndProc = windowProcedure;
            kind.hInstance = instance;
            kind.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
            kind.lpszClassName = class_name;
            return RegisterClassW(&kind);
        }();
        require(registered != 0, "Register Settings inspector panel");

        RECT host{};
        MONITORINFO monitor{};
        monitor.cbSize = sizeof(monitor);
        require(GetWindowRect(owner, &host) && GetMonitorInfoW(MonitorFromWindow(owner, MONITOR_DEFAULTTONEAREST), &monitor),
            "Locate Settings inspector panel");
        const auto dpi = GetDpiForWindow(owner);
        const auto& work = monitor.rcWork;
        const auto width = std::min<LONG>(MulDiv(390, dpi, 96), work.right - work.left);
        const auto height = std::min<LONG>(MulDiv(400, dpi, 96), work.bottom - work.top);
        require(width > 0 && height > 0, "Size Settings inspector panel");
        const auto right = host.right + 8;
        const auto x = std::clamp(right + width <= work.right ? right : host.left - width - 8, work.left, work.right - width);
        const auto y = std::clamp(host.top, work.top, work.bottom - height);
        window_.reset(CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, class_name, title,
            WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME, x, y, width, height, owner, nullptr, instance, this));
        require(bool(window_), "Create Settings inspector panel");
        RECT client{};
        require(GetClientRect(window(), &client), "Read Settings inspector client rectangle");
        text_ = CreateWindowExW(0, L"EDIT", nullptr, WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL,
            0, 0, client.right, client.bottom, window(), nullptr, instance, nullptr);
        require(text_ != nullptr, "Create Settings inspector report control");
        SendMessageW(text_, WM_SETFONT, reinterpret_cast<WPARAM>(GetStockObject(DEFAULT_GUI_FONT)), FALSE);
    }
    SettingsToolPanel(const SettingsToolPanel&) = delete;
    SettingsToolPanel& operator=(const SettingsToolPanel&) = delete;

    HWND window() const noexcept { return window_.get(); }
    bool visible() const noexcept { return IsWindowVisible(window()) != FALSE; }
    void show() { ShowWindow(window(), SW_SHOWNOACTIVATE); }
    void writeReport(std::string_view report) {
        std::wstring next;
        // Built-in report labels, identifiers and classic-locale values are ASCII.
        for (const auto byte : report) {
            if (byte == '\n') next.push_back(L'\r');
            next.push_back(static_cast<wchar_t>(byte));
        }
        if (next == report_) return;
        require(SetWindowTextW(text_, next.c_str()), "Publish Settings tool report");
        report_ = std::move(next);
    }

private:
    static LRESULT CALLBACK windowProcedure(HWND window, UINT message, WPARAM key, LPARAM detail) noexcept {
        if (message == WM_NCCREATE) {
            const auto* create = reinterpret_cast<const CREATESTRUCTW*>(detail);
            SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(create->lpCreateParams));
        }
        const auto self = reinterpret_cast<SettingsToolPanel*>(GetWindowLongPtrW(window, GWLP_USERDATA));
        if (message == WM_CLOSE) { ShowWindow(window, SW_HIDE); return 0; }
        if (message == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
        if (message == WM_SIZE && self && self->text_) {
            RECT client{};
            if (GetClientRect(window, &client)) MoveWindow(self->text_, 0, 0, client.right, client.bottom, TRUE);
            return 0;
        }
        if (message == WM_DPICHANGED && detail) {
            const auto& suggested = *reinterpret_cast<const RECT*>(detail);
            SetWindowPos(window, nullptr, suggested.left, suggested.top, suggested.right - suggested.left,
                suggested.bottom - suggested.top, SWP_NOACTIVATE | SWP_NOZORDER);
            return 0;
        }
        return DefWindowProcW(window, message, key, detail);
    }

    std::wstring report_;
    HWND text_{};
    SettingsHwnd window_;
};

class SettingsInspectorPanel {
public:
    explicit SettingsInspectorPanel(HWND owner) : panel_(owner, L"GraphicsUI Component Inspector") {}

    HWND window() const noexcept { return panel_.window(); }
    bool visible() const noexcept { return panel_.visible(); }
    void show(const Settings& settings) {
        refresh(settings);
        panel_.show();
    }
    void refresh(const Settings& settings) {
        checked(inspector_.refresh(settings.tree(), &settings.frame()), "refresh native Settings inspector");
        updateReport(settings);
    }
    bool pick(const Settings& settings, LayoutPoint point) {
        const auto capture = inspector_.refresh(settings.tree(), &settings.frame());
        if (capture == std::unexpected(ErrorCode::stale_handle)) return false;
        checked(capture, "capture live Settings for picking");
        checked(inspector_.pick(point), "pick native Settings component");
        updateReport(settings);
        return true;
    }

private:
    void updateReport(const Settings& settings) {
        std::ostringstream output;
        output.imbue(std::locale::classic());
        output << "Ctrl+click a Settings control to inspect it.\n\n";
        writeSettingsInspection(output, inspector_, settings);
        panel_.writeReport(output.str());
    }

    ComponentInspector inspector_;
    SettingsToolPanel panel_;
};

} // namespace graphics_ui::example::win32

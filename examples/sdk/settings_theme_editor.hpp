#pragma once

#include "settings_inspector.hpp"
#include "../headless/settings_theme_draft.hpp"

namespace graphics_ui::example::win32 {

class SettingsThemeEditor {
public:
    SettingsThemeEditor(HWND owner, Settings& settings) : owner_(owner), settings_(settings) {
        constexpr auto name = L"GraphicsUISettingsThemeEditor";
        const auto instance = GetModuleHandleW(nullptr);
        static const ATOM registered = [name, instance] {
            WNDCLASSW kind{};
            kind.lpfnWndProc = windowProcedure;
            kind.hInstance = instance;
            kind.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
            kind.hbrBackground = GetSysColorBrush(COLOR_WINDOW);
            kind.lpszClassName = name;
            return RegisterClassW(&kind);
        }();
        require(registered != 0, "Register Settings theme editor");
        dpi_ = GetDpiForWindow(owner);
        require(dpi_ != 0, "Read Settings theme editor DPI");
        const auto theme = settings.editableTheme();
        const auto height = 100 + static_cast<int>(theme.tokens.size()) * 28;
        constexpr DWORD style = WS_CAPTION | WS_SYSMENU;
        RECT frame{0, 0, scale(418), scale(height)};
        RECT host{};
        MONITORINFO monitor{sizeof(MONITORINFO)};
        require(AdjustWindowRectExForDpi(&frame, style, FALSE, WS_EX_TOOLWINDOW, dpi_) && GetWindowRect(owner, &host) &&
            GetMonitorInfoW(MonitorFromWindow(owner, MONITOR_DEFAULTTONEAREST), &monitor), "Place Settings theme editor");
        const auto width = frame.right - frame.left, outer_height = frame.bottom - frame.top;
        const auto& work = monitor.rcWork;
        const auto x = host.right + width <= work.right ? host.right : host.left - width;
        window_.reset(CreateWindowExW(WS_EX_TOOLWINDOW, name, L"GraphicsUI Theme Editor", style,
            std::clamp(x, work.left, std::max(work.left, work.right - width)),
            std::clamp(host.top, work.top, std::max(work.top, work.bottom - outer_height)), width, outer_height,
            owner, nullptr, instance, this));
        require(bool(window_), "Create Settings theme editor");
        heading_ = create(L"STATIC", L"", 0, 0);
        fields_.reserve(theme.tokens.size());
        for (const auto& token : theme.tokens) {
            const auto label = widen(token.name);
            const auto caption = create(L"STATIC", label.c_str(), 0, 0);
            const auto edit = create(L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP | WS_BORDER,
                field_id + static_cast<int>(fields_.size()));
            SendMessageW(edit, EM_SETLIMITTEXT, 128, 0);
            fields_.push_back({caption, edit});
        }
        reset_ = create(L"BUTTON", L"Reset theme", WS_TABSTOP | BS_PUSHBUTTON, reset_id);
        status_ = create(L"STATIC", L"", 0, status_id);
        positionFields();
        sync();
        ShowWindow(window(), SW_SHOWNOACTIVATE);
    }

    HWND window() const noexcept { return window_.get(); }
    bool visible() const noexcept { return IsWindowVisible(window()) != FALSE; }

    bool routeMessage(MSG& message) {
        if (!message.hwnd || (message.hwnd != window() && !IsChild(window(), message.hwnd))) return false;
        if (message.message == WM_KEYDOWN && (message.wParam == VK_F9 || message.wParam == VK_ESCAPE)) {
            ShowWindow(window(), SW_HIDE);
            return true;
        }
        return IsDialogMessageW(window(), &message) != FALSE;
    }

    void sync() {
        const auto mode = settings_.dark();
        if (mode_ == mode) return;
        const auto theme = settings_.editableTheme();
        require(theme.tokens.size() == fields_.size(), "Theme token schema changed during preview");
        struct Publishing { bool& flag; ~Publishing() { flag = false; } } posting{populating_};
        populating_ = true;
        for (std::size_t index = 0; index < fields_.size(); ++index) {
            const auto value = widen(formatThemeToken(theme.tokens[index]));
            require(SetWindowTextW(fields_[index].edit, value.c_str()), "Show accepted theme token");
        }
        require(SetWindowTextW(heading_, mode ? L"Dark theme | Changes appear in Settings" : L"Light theme | Changes appear in Settings"),
            "Show the theme variant being edited");
        require(SetWindowTextW(status_, L""), "Clear theme editor status");
        mode_ = mode;
    }

    void rethrow() {
        if (const auto failure = std::exchange(failure_, {})) std::rethrow_exception(failure);
    }

    static constexpr int field_id = 100;
    static constexpr int reset_id = 200;
    static constexpr int status_id = 201;

private:
    struct Field { HWND caption, edit; };

    static std::wstring widen(std::string_view text) { return {text.begin(), text.end()}; }

    int scale(int dip) const noexcept { return MulDiv(dip, static_cast<int>(dpi_), 96); }

    HWND create(const wchar_t* name, const wchar_t* label, DWORD style, int id) {
        const auto control = CreateWindowExW(0, name, label, WS_CHILD | WS_VISIBLE | style, 0, 0, 0, 0,
            window(), reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), GetModuleHandleW(nullptr), nullptr);
        require(control != nullptr, "Create a Settings theme field");
        SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(GetStockObject(DEFAULT_GUI_FONT)), FALSE);
        return control;
    }

    void positionFields() const noexcept {
        const auto place = [&](HWND field, int x, int y, int width, int height) {
            if (field) MoveWindow(field, scale(x), scale(y), scale(width), scale(height), TRUE);
        };
        place(heading_, 12, 10, 390, 20);
        int y = 35;
        for (const auto& field : fields_) {
            place(field.caption, 12, y + 3, 126, 20);
            place(field.edit, 144, y, 260, 24);
            y += 28;
        }
        place(reset_, 12, y + 2, 110, 25);
        place(status_, 12, y + 30, 392, 33);
    }

    void publish(const std::expected<void, ThemeDraftError>& applied) {
        const auto diagnostic = applied ? L"Applied to Settings" : widen(applied.error().field + " - " + applied.error().message);
        require(SetWindowTextW(status_, diagnostic.c_str()), "Show Settings theme validation result");
        if (applied) InvalidateRect(owner_, nullptr, FALSE);
    }

    void edit() {
        if (populating_) return;
        if (mode_ != settings_.dark()) { sync(); return; }
        std::vector<std::string> values;
        values.reserve(fields_.size());
        for (const auto& field : fields_) {
            const auto length = GetWindowTextLengthW(field.edit);
            std::wstring text(static_cast<std::size_t>(length) + 1, L'\0');
            const auto copied = GetWindowTextW(field.edit, text.data(), length + 1);
            require(copied == length, "Read Settings theme field");
            auto& value = values.emplace_back();
            for (int index = 0; index < copied; ++index) value.push_back(text[index] <= 127 ? static_cast<char>(text[index]) : '?');
        }
        publish(applyThemeDraft(settings_, values));
    }

    void reset() {
        const auto result = settings_.reloadThemePreview(std::nullopt);
        if (!result) { publish(std::unexpected(ThemeDraftError{result.error().name, "Could not restore the default theme"})); return; }
        mode_.reset();
        sync();
        publish({});
    }

    static LRESULT CALLBACK windowProcedure(HWND window, UINT message, WPARAM key, LPARAM detail) noexcept {
        if (message == WM_NCCREATE) {
            const auto* creation = reinterpret_cast<const CREATESTRUCTW*>(detail);
            SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(creation->lpCreateParams));
        }
        const auto self = reinterpret_cast<SettingsThemeEditor*>(GetWindowLongPtrW(window, GWLP_USERDATA));
        if (self) {
            try {
                if (message == WM_CLOSE) { ShowWindow(window, SW_HIDE); return 0; }
                if (message == WM_COMMAND) {
                    if (HIWORD(key) == EN_CHANGE && LOWORD(key) >= field_id && LOWORD(key) < reset_id) self->edit();
                    else if (HIWORD(key) == BN_CLICKED && LOWORD(key) == reset_id) self->reset();
                }
                if (message == WM_DPICHANGED && detail) {
                    self->dpi_ = HIWORD(key);
                    const auto& suggested = *reinterpret_cast<const RECT*>(detail);
                    SetWindowPos(window, nullptr, suggested.left, suggested.top, suggested.right - suggested.left,
                        suggested.bottom - suggested.top, SWP_NOZORDER | SWP_NOACTIVATE);
                    self->positionFields();
                    return 0;
                }
            } catch (...) { self->failure_ = std::current_exception(); }
        }
        return DefWindowProcW(window, message, key, detail);
    }

    HWND owner_;
    Settings& settings_;
    UINT dpi_{};
    std::optional<bool> mode_;
    bool populating_ = true;
    std::exception_ptr failure_;
    std::vector<Field> fields_;
    HWND heading_{}, reset_{}, status_{};
    SettingsHwnd window_;
};

} // namespace graphics_ui::example::win32

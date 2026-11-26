#pragma once

#include "win32_content.hpp"

#include <windowsx.h>

#include <filesystem>
#include <fstream>
#include <map>

namespace graphics_ui::example::docking::win32 {
inline constexpr wchar_t window_class[] = L"GraphicsUIDockWorkspace";
inline constexpr UINT synchronize = WM_APP + 1;

inline int pixel(double logical, UINT dpi) {
    return static_cast<int>(std::lround(logical * dpi / 96.));
}

inline double logical(int value, UINT dpi) { return value * 96. / dpi; }

inline RECT pixels(LayoutRect bounds, UINT dpi) {
    return {pixel(bounds.x, dpi), pixel(bounds.y, dpi), pixel(bounds.x + bounds.width, dpi), pixel(bounds.y + bounds.height, dpi)};
}

inline void fill(HDC dc, RECT bounds, COLORREF color) {
    SetDCBrushColor(dc, color);
    ::FillRect(dc, &bounds, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
}

inline std::vector<std::byte> readLayout(const std::filesystem::path& path) {
    std::ifstream stream(path, std::ios::binary);
    require(bool(stream), "Could not open layout");
    std::vector<std::byte> bytes(dock_layout_byte_limit + 1);
    stream.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    require(stream.eof() && !stream.bad(), "Could not read bounded layout");
    bytes.resize(static_cast<std::size_t>(stream.gcount()));
    return bytes;
}

inline void writeLayout(const std::filesystem::path& path, std::span<const std::byte> bytes) {
    auto temporary = path;
    temporary += L".tmp-" + std::to_wstring(GetCurrentProcessId());
    const HANDLE file = CreateFileW(temporary.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    require(file != INVALID_HANDLE_VALUE, "Could not create staged layout file");
    DWORD written{};
    const auto saved = WriteFile(file, bytes.data(), static_cast<DWORD>(bytes.size()), &written, nullptr) &&
        written == bytes.size() && FlushFileBuffers(file);
    CloseHandle(file);
    if (!saved || !MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(temporary.c_str());
        throw std::runtime_error("Could not publish the staged layout");
    }
}

class App;
struct Surface {
    App& app;
    DockPaneId pane{};
    HWND handle{};
    HFONT font{};
    UINT dpi = 96;

    explicit Surface(App& owner, DockPaneId id = 0) : app(owner), pane(id) {}
    ~Surface() {
        if (handle) DestroyWindow(handle);
        if (font) DeleteObject(font);
    }

    void setDpi(UINT value) {
        dpi = value;
        if (font) DeleteObject(font);
        font = CreateFontW(-pixel(14, dpi), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                          OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    }
};

class App {
public:
    explicit App(bool testing, std::filesystem::path file, Workspace layout = Workspace{},
                 std::span<const wchar_t* const> titles = labels, const wchar_t* caption = L"GraphicsUI Docking",
                 Content* panels = nullptr)
        : workspace(std::move(layout)), main{*this}, test(testing), layout_path(std::move(file)),
          titles(titles), caption(caption), panels(panels) {
        WNDCLASSW definition{};
        definition.hInstance = GetModuleHandleW(nullptr);
        definition.lpszClassName = window_class;
        definition.lpfnWndProc = procedure;
        definition.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        require(RegisterClassW(&definition) != 0, "Register Dock host window");
        create(main, caption, CW_USEDEFAULT, CW_USEDEFAULT, panels ? 1120 : 820, panels ? 760 : 530);
        if (!test && !layout_path.empty() && std::filesystem::exists(layout_path)) {
            try { load(); }
            catch (const std::exception&) { report(L" · layout restore failed"); }
        }
        if (!test) ShowWindow(main.handle, SW_SHOWNORMAL);
    }

    ~App() {
        for (const auto& [pane, window] : detached) {
            if (window->handle) DestroyWindow(window->handle);
        }
        if (main.handle) DestroyWindow(main.handle);
    }

    Workspace workspace;
    Surface main;
    std::map<DockPaneId, std::unique_ptr<Surface>> detached;
    std::string failure;

    void sync(bool reposition = false) {
        syncing = true;
        try {
            const auto anchor = origin();
            for (const auto& pane : workspace.frame.floating) {
                auto found = detached.find(pane.pane);
                const auto bounds = pane.bounds;
                const auto x = anchor.x + pixel(bounds.x, main.dpi), y = anchor.y + pixel(bounds.y, main.dpi);
                if (found == detached.end()) {
                    auto window = std::make_unique<Surface>(*this, pane.pane);
                    create(*window, titles[pane.pane - 1], x, y, pixel(bounds.width, main.dpi), pixel(bounds.height, main.dpi));
                    require(SetWindowPos(window->handle, nullptr, x, y, pixel(bounds.width, window->dpi), pixel(bounds.height, window->dpi),
                                         SWP_NOZORDER | SWP_NOACTIVATE) != 0, "Place the new floating window");
                    if (!test) ShowWindow(window->handle, SW_SHOWNOACTIVATE);
                    detached.emplace(pane.pane, std::move(window));
                } else if (reposition) {
                    auto& window = *found->second;
                    require(SetWindowPos(window.handle, nullptr, x, y, pixel(bounds.width, window.dpi), pixel(bounds.height, window.dpi),
                                         SWP_NOZORDER | SWP_NOACTIVATE) != 0, "Restore floating window position");
                }
            }
            for (auto iterator = detached.begin(); iterator != detached.end();) {
                if (std::ranges::find(workspace.frame.floating, iterator->first, &DockFloatingPane::pane) == workspace.frame.floating.end()) {
                    if (iterator->second->handle) DestroyWindow(iterator->second->handle);
                    iterator = detached.erase(iterator);
                } else {
                    ++iterator;
                }
            }
        } catch (...) {
            syncing = false;
            throw;
        }
        syncing = false;
        redraw();
    }

    POINT origin() const {
        POINT point{};
        ClientToScreen(main.handle, &point);
        return point;
    }

    void addProbeMessage(Surface& surface, UINT message, LayoutPoint at, WPARAM buttons = 0) {
        const auto anchor = origin();
        POINT point{anchor.x + pixel(at.x, main.dpi), anchor.y + pixel(at.y, main.dpi)};
        ScreenToClient(surface.handle, &point);
        SendMessageW(surface.handle, message, buttons, MAKELPARAM(point.x, point.y));
        require(failure.empty(), failure);
    }

private:
    const bool test;
    const std::filesystem::path layout_path;
    const std::span<const wchar_t* const> titles;
    const wchar_t* const caption;
    Content* const panels;
    Surface* pressed{};
    bool syncing{};
    std::optional<std::vector<std::byte>> pending_rollback;

    static LRESULT CALLBACK procedure(HWND hwnd, UINT message, WPARAM key, LPARAM data) {
        if (message == WM_NCCREATE) {
            auto* surface = static_cast<Surface*>(reinterpret_cast<CREATESTRUCTW*>(data)->lpCreateParams);
            surface->handle = hwnd;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(surface));
        }
        auto* surface = reinterpret_cast<Surface*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (!surface) return DefWindowProcW(hwnd, message, key, data);
        try {
            return surface->app.message(*surface, message, key, data);
        } catch (const std::exception& error) {
            surface->app.failure = error.what();
            if (!surface->app.test) surface->app.report(L" · operation failed");
            return 0;
        }
    }

    void report(const wchar_t* suffix) const {
        const auto title = std::wstring(caption) + suffix;
        SetWindowTextW(main.handle, title.c_str());
    }

    void create(Surface& surface, const wchar_t* title, int x, int y, int width, int height) {
        const DWORD style = WS_OVERLAPPEDWINDOW | (panels && panels->nativePane() ? WS_CLIPCHILDREN : 0);
        const auto hwnd = CreateWindowExW(0, window_class, title, style,
            x, y, width, height, surface.pane ? main.handle : nullptr, nullptr, GetModuleHandleW(nullptr), &surface);
        require(hwnd != nullptr, "Create Dock host window");
    }

    void redraw() {
        // A queued Dock change can describe a floating panel before its HWND exists.
        if (panels && main.handle && !syncing && !pending_rollback) {
            if (const auto pane = panels->nativePane()) {
                std::optional<NativePane> visible;
                if (!IsIconic(main.handle)) {
                    if (const auto floating = detached.find(pane); floating != detached.end()) {
                        auto& surface = *floating->second;
                        if (!IsIconic(surface.handle)) visible = NativePane{surface.handle, floatingContent(surface), surface.dpi};
                    } else {
                        const auto found = std::ranges::find(workspace.frame.groups, pane, &DockGroupBox::active);
                        if (found != workspace.frame.groups.end()) visible = NativePane{main.handle, found->content, main.dpi};
                    }
                }
                panels->refreshNativePane(main.handle, visible);
            }
        }
        if (main.handle) InvalidateRect(main.handle, nullptr, FALSE);
        for (const auto& [pane, window] : detached) InvalidateRect(window->handle, nullptr, FALSE);
    }

    void resized(Surface& surface) {
        if (pressed && (!surface.pane || pressed == &surface)) cancel();
        if (!surface.pane) {
            RECT rect{};
            GetClientRect(surface.handle, &rect);
            workspace.resizeViewport({logical(rect.right, surface.dpi), logical(rect.bottom, surface.dpi)});
        }
    }

    void positioned(Surface& surface) {
        if (syncing) return;
        if (!surface.pane) {
            for (const auto& [pane, window] : detached) positioned(*window);
            return;
        }
        if (!detached.contains(surface.pane) ||
            std::ranges::find(workspace.frame.floating, surface.pane, &DockFloatingPane::pane) == workspace.frame.floating.end())
            return;
        RECT outer{};
        if (!GetWindowRect(surface.handle, &outer) || IsIconic(surface.handle) || IsZoomed(surface.handle)) return;
        const auto anchor = origin();
        workspace.moveFloating(surface.pane,
            {MulDiv(outer.left - anchor.x, 96, main.dpi), MulDiv(outer.top - anchor.y, 96, main.dpi),
             MulDiv(outer.right - outer.left, 96, surface.dpi), MulDiv(outer.bottom - outer.top, 96, surface.dpi)});
    }

    void cancel() {
        auto* prior = pressed;
        pressed = nullptr;
        workspace.cancel();
        if (panels) panels->cancel();
        if (prior && GetCapture() == prior->handle) ReleaseCapture();
        redraw();
    }

    void enqueueSync(std::vector<std::byte> before) {
        if (!pending_rollback) pending_rollback = std::move(before);
        if (!PostMessageW(main.handle, synchronize, 0, 0)) {
            const auto rollback = std::exchange(pending_rollback, std::nullopt);
            checked(workspace.restore(*rollback), "rollback unposted Dock change");
            throw std::runtime_error("Could not queue the Dock window update");
        }
    }

    void syncOrRollback(std::span<const std::byte> before, bool reposition) {
        try {
            sync(reposition);
        } catch (...) {
            checked(workspace.restore(before), "rollback an unavailable Dock window");
            sync(true);
            throw;
        }
    }

    LayoutRect floatingContent(const Surface& surface) const {
        RECT area{};
        GetClientRect(surface.handle, &area);
        return {0, 28, logical(area.right, surface.dpi), std::max(0., logical(area.bottom, surface.dpi) - 28)};
    }

    std::optional<std::pair<DockPaneId, LayoutRect>> contentAt(const Surface& surface, LayoutPoint point) const {
        if (surface.pane) {
            const auto area = floatingContent(surface);
            if (contains(area, point)) return std::pair{surface.pane, area};
        } else {
            for (const auto& group : workspace.frame.groups) {
                if (contains(group.content, point)) return std::pair{group.active, group.content};
            }
        }
        return {};
    }

    void capture(Surface& surface) {
        pressed = &surface;
        if (!test) {
            SetCapture(surface.handle);
            if (GetCapture() != surface.handle) cancel();
        }
    }

    void pointer(Surface& surface, UINT action, WPARAM buttons, LPARAM data) {
        POINT point{GET_X_LPARAM(data), GET_Y_LPARAM(data)};
        const LayoutPoint local{logical(point.x, surface.dpi), logical(point.y, surface.dpi)};
        ClientToScreen(surface.handle, &point);
        ScreenToClient(main.handle, &point);
        const LayoutPoint in_main{logical(point.x, main.dpi), logical(point.y, main.dpi)};
        if (action == WM_LBUTTONDOWN) {
            if (pressed) return;
            if (!test) SetFocus(surface.handle);
            if (const auto content = contentAt(surface, local); content && (panels || surface.pane)) {
                workspace.select(content->first);
                if (panels && panels->press(content->first, content->second, local, (buttons & MK_SHIFT) != 0)) capture(surface);
            } else if (workspace.press(in_main, surface.pane)) {
                capture(surface);
            }
        } else if (pressed == &surface) {
            if (action == WM_MOUSEMOVE) {
                if (workspace.active()) workspace.motion(in_main);
                else if (panels) panels->motion(local);
            } else {
                pressed = nullptr;
                if (GetCapture() == surface.handle) ReleaseCapture();
                if (workspace.active()) {
                    auto before = workspace.save();
                    workspace.release(in_main, {static_cast<int>(in_main.x), static_cast<int>(in_main.y), 340, 240});
                    enqueueSync(std::move(before));
                } else if (panels) {
                    panels->release(local);
                }
            }
        }
        redraw();
    }

    void wheel(Surface& surface, WPARAM buttons, LPARAM data) {
        if (!panels || pressed) return;
        POINT point{GET_X_LPARAM(data), GET_Y_LPARAM(data)};
        ScreenToClient(surface.handle, &point);
        const LayoutPoint local{logical(point.x, surface.dpi), logical(point.y, surface.dpi)};
        if (const auto content = contentAt(surface, local)) {
            const auto state = GET_KEYSTATE_WPARAM(buttons);
            panels->wheel(content->first, content->second, local, GET_WHEEL_DELTA_WPARAM(buttons),
                          (state & MK_CONTROL) != 0, (state & MK_SHIFT) != 0);
            redraw();
        }
    }

    void text(HDC dc, RECT bounds, const wchar_t* value) {
        DrawTextW(dc, value, -1, &bounds, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
    }

    void paint(Surface& surface, HDC dc) {
        struct Restore {
            HDC dc;
            int saved;
            ~Restore() { if (saved) RestoreDC(dc, saved); }
        } state{dc, SaveDC(dc)};
        if (!state.saved) return;
        RECT area{};
        GetClientRect(surface.handle, &area);
        if (surface.font) SelectObject(dc, surface.font);
        fill(dc, area, RGB(20, 25, 35));
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(226, 235, 248));
        const auto label = [&](DockPaneId pane, LayoutRect bounds, bool active) {
            auto rect = pixels(bounds, surface.dpi);
            fill(dc, rect, active ? RGB(52, 68, 97) : RGB(29, 38, 53));
            if (workspace.frame.focused == pane)
                fill(dc, {rect.left, std::max(rect.top, rect.bottom - pixel(2, surface.dpi)), rect.right, rect.bottom}, RGB(92, 209, 232));
            rect.left += pixel(9, surface.dpi);
            text(dc, rect, titles[pane - 1]);
        };
        const auto draw_content = [&](DockPaneId pane, LayoutRect bounds) {
            const auto rect = pixels(bounds, surface.dpi);
            if (rect.left >= rect.right || rect.top >= rect.bottom) return;
            const Restore clip{dc, SaveDC(dc)};
            if (!clip.saved) return;
            IntersectClipRect(dc, rect.left, rect.top, rect.right, rect.bottom);
            panels->paint(pane, bounds, dc, surface.dpi);
        };
        if (surface.pane) {
            if (panels) draw_content(surface.pane, floatingContent(surface));
            label(surface.pane, {0, 0, logical(area.right, surface.dpi), 28}, workspace.frame.focused == surface.pane);
        } else {
            for (const auto& group : workspace.frame.groups) {
                if (panels) {
                    draw_content(group.active, group.content);
                    continue;
                }
                auto rect = pixels(group.content, surface.dpi);
                fill(dc, rect, RGB(25, 33, 48));
                rect.left += pixel(12, surface.dpi);
                rect.bottom = std::min(rect.bottom, rect.top + pixel(48, surface.dpi));
                text(dc, rect, titles[group.active - 1]);
            }
            for (const auto& tab : workspace.frame.tabs) label(tab.pane, tab.bounds, tab.pane == tab.group_active);
            for (const auto& divider : workspace.frame.dividers) fill(dc, pixels(divider.bounds, surface.dpi), RGB(70, 82, 104));
            if (auto guide = workspace.guide()) {
                const auto rect = pixels(*guide, surface.dpi);
                SetDCBrushColor(dc, RGB(92, 209, 232));
                FrameRect(dc, &rect, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
            }
        }
    }

    void load() {
        cancel();
        const auto before = workspace.save();
        checked(workspace.restore(readLayout(layout_path)), "restore layout");
        syncOrRollback(before, true);
    }

    LRESULT message(Surface& surface, UINT message, WPARAM key, LPARAM data) {
        switch (message) {
        case WM_CREATE:
            surface.setDpi(std::max(96U, GetDpiForWindow(surface.handle)));
            return 0;
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: {
            struct Paint {
                HWND window;
                PAINTSTRUCT state{};
                ~Paint() { EndPaint(window, &state); }
            } update{surface.handle};
            if (const auto dc = BeginPaint(surface.handle, &update.state)) paint(surface, dc);
            return 0;
        }
        case refresh_content:
            if (!surface.pane) redraw();
            return 0;
        case WM_PRINTCLIENT:
            if (const auto dc = reinterpret_cast<HDC>(key)) paint(surface, dc);
            return 0;
        case WM_SIZE: resized(surface); positioned(surface); redraw(); return 0;
        case WM_MOVE: positioned(surface); return 0;
        case WM_SETFOCUS:
            if (surface.pane) {
                workspace.select(surface.pane);
                redraw();
            }
            return 0;
        case WM_DPICHANGED:
            if (const auto* rect = reinterpret_cast<const RECT*>(data); rect && HIWORD(key)) {
                cancel();
                surface.setDpi(HIWORD(key));
                const auto was_syncing = syncing;
                syncing = true;
                SetWindowPos(surface.handle, nullptr, rect->left, rect->top, rect->right - rect->left,
                             rect->bottom - rect->top, SWP_NOZORDER | SWP_NOACTIVATE);
                syncing = was_syncing;
                resized(surface);
                positioned(surface);
                redraw();
            }
            return 0;
        case WM_LBUTTONDOWN: case WM_MOUSEMOVE: case WM_LBUTTONUP:
            pointer(surface, message, key, data); return 0;
        case WM_MOUSEWHEEL: wheel(surface, key, data); return 0;
        case WM_CAPTURECHANGED:
            if (pressed == &surface) cancel();
            return 0;
        case WM_KEYDOWN:
            if (key == VK_ESCAPE) cancel();
            else if (key == VK_TAB) workspace.nextTab((GetKeyState(VK_SHIFT) & 0x8000) != 0);
            else if (key == VK_F2 && !layout_path.empty()) writeLayout(layout_path, workspace.save());
            else if (key == VK_F5 && !layout_path.empty()) load();
            else if (panels && !pressed) panels->key(surface.pane ? surface.pane : workspace.frame.focused, key);
            redraw();
            return 0;
        case synchronize:
            if (const auto before = std::exchange(pending_rollback, std::nullopt))
                syncOrRollback(*before, false);
            else
                sync();
            return 0;
        case WM_CLOSE:
            if (surface.pane) {
                cancel();
                auto before = workspace.save();
                workspace.redock(surface.pane);
                enqueueSync(std::move(before));
                return 0;
            }
            break;
        case WM_DESTROY:
            if (panels) panels->releaseNativePane(surface.handle);
            if (!surface.pane) PostQuitMessage(0);
            return 0;
        case WM_NCDESTROY: {
            const auto old = surface.handle;
            SetWindowLongPtrW(old, GWLP_USERDATA, 0);
            surface.handle = nullptr;
            return DefWindowProcW(old, message, key, data);
        }
        }
        return DefWindowProcW(surface.handle, message, key, data);
    }
};

struct Options {
    bool testing;
    std::filesystem::path file;
};

inline Options options(int argc, wchar_t** argv, const char* usage) {
    const bool test = argc == 3 && std::wstring_view(argv[1]) == L"--verify";
    require(argc == 1 || (argc == 3 && (test || std::wstring_view(argv[1]) == L"--layout")), usage);
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    return {test, argc == 3 ? std::filesystem::path(argv[2]) : std::filesystem::path{}};
}

inline int run() {
    MSG message{};
    BOOL received{};
    while ((received = GetMessageW(&message, nullptr, 0, 0)) > 0) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    require(received == 0, "Read the Dock host message queue");
    return static_cast<int>(message.wParam);
}

} // namespace graphics_ui::example::docking::win32

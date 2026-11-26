#include "workspace.hpp"

#include <windows.h>
#include <windowsx.h>

#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>

namespace {
using namespace graphics_ui::example;
using namespace graphics_ui::example::docking;
constexpr wchar_t window_class[] = L"GraphicsUIDockWorkspace";
constexpr UINT synchronize = WM_APP + 1;

int pixel(double logical, UINT dpi) {
    return static_cast<int>(std::lround(logical * dpi / 96.));
}

double logical(int value, UINT dpi) { return value * 96. / dpi; }

RECT pixels(LayoutRect bounds, UINT dpi) {
    return {pixel(bounds.x, dpi), pixel(bounds.y, dpi), pixel(bounds.x + bounds.width, dpi), pixel(bounds.y + bounds.height, dpi)};
}

void fill(HDC dc, RECT bounds, COLORREF color) {
    SetDCBrushColor(dc, color);
    ::FillRect(dc, &bounds, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
}

std::vector<std::byte> readLayout(const std::filesystem::path& path) {
    std::ifstream stream(path, std::ios::binary);
    require(bool(stream), "Could not open layout");
    std::vector<std::byte> bytes(dock_layout_byte_limit + 1);
    stream.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    require(stream.eof() && !stream.bad(), "Could not read bounded layout");
    bytes.resize(static_cast<std::size_t>(stream.gcount()));
    return bytes;
}

void writeLayout(const std::filesystem::path& path, std::span<const std::byte> bytes) {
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
    explicit App(bool testing, std::filesystem::path file)
        : main{*this}, test(testing), layout_path(std::move(file)) {
        WNDCLASSW definition{};
        definition.hInstance = GetModuleHandleW(nullptr);
        definition.lpszClassName = window_class;
        definition.lpfnWndProc = procedure;
        definition.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        require(RegisterClassW(&definition) != 0, "Register Dock host window");
        create(main, L"GraphicsUI Docking", CW_USEDEFAULT, CW_USEDEFAULT, 820, 530);
        if (!test && !layout_path.empty() && std::filesystem::exists(layout_path)) {
            try { load(); }
            catch (const std::exception&) { SetWindowTextW(main.handle, L"GraphicsUI Docking · layout restore failed"); }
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
                    create(*window, labels[pane.pane - 1], x, y, pixel(bounds.width, main.dpi), pixel(bounds.height, main.dpi));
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

    void addProbeMessage(Surface& surface, UINT message, LayoutPoint at) {
        const auto anchor = origin();
        POINT point{anchor.x + pixel(at.x, main.dpi), anchor.y + pixel(at.y, main.dpi)};
        ScreenToClient(surface.handle, &point);
        SendMessageW(surface.handle, message, 0, MAKELPARAM(point.x, point.y));
        require(failure.empty(), failure);
    }

private:
    const bool test;
    const std::filesystem::path layout_path;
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
            if (!surface->app.test) SetWindowTextW(surface->app.main.handle, L"GraphicsUI Docking · operation failed");
            return 0;
        }
    }

    void create(Surface& surface, const wchar_t* title, int x, int y, int width, int height) {
        const auto hwnd = CreateWindowExW(0, window_class, title, WS_OVERLAPPEDWINDOW,
            x, y, width, height, surface.pane ? main.handle : nullptr, nullptr, GetModuleHandleW(nullptr), &surface);
        require(hwnd != nullptr, "Create Dock host window");
    }

    void redraw() {
        if (main.handle) InvalidateRect(main.handle, nullptr, FALSE);
        for (const auto& [pane, window] : detached) InvalidateRect(window->handle, nullptr, FALSE);
    }

    void resized(Surface& surface) {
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

    void pointer(Surface& surface, UINT action, LPARAM data) {
        POINT point{GET_X_LPARAM(data), GET_Y_LPARAM(data)};
        if (surface.pane && action == WM_LBUTTONDOWN && point.y >= pixel(28, surface.dpi)) {
            workspace.select(surface.pane);
            redraw();
            return;
        }
        ClientToScreen(surface.handle, &point);
        ScreenToClient(main.handle, &point);
        const LayoutPoint in_main{logical(point.x, main.dpi), logical(point.y, main.dpi)};
        if (action == WM_LBUTTONDOWN) {
            if (!test) SetFocus(surface.handle);
            if (workspace.press(in_main, surface.pane)) {
                pressed = &surface;
                if (!test) {
                    SetCapture(surface.handle);
                    if (GetCapture() != surface.handle) cancel();
                }
            }
        } else if (pressed == &surface) {
            if (action == WM_MOUSEMOVE) workspace.motion(in_main);
            else {
                pressed = nullptr;
                if (GetCapture() == surface.handle) ReleaseCapture();
                auto before = workspace.save();
                workspace.release(in_main, {static_cast<int>(in_main.x), static_cast<int>(in_main.y), 340, 240});
                enqueueSync(std::move(before));
            }
        }
        redraw();
    }

    void text(HDC dc, RECT bounds, const wchar_t* value) {
        DrawTextW(dc, value, -1, &bounds, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
    }

    void paint(Surface& surface) {
        PAINTSTRUCT paint_state{};
        const HDC dc = BeginPaint(surface.handle, &paint_state);
        RECT area{};
        GetClientRect(surface.handle, &area);
        const auto font = surface.font ? SelectObject(dc, surface.font) : nullptr;
        fill(dc, area, RGB(20, 25, 35));
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(226, 235, 248));
        const auto label = [&](DockPaneId pane, LayoutRect bounds, bool active) {
            auto rect = pixels(bounds, surface.dpi);
            fill(dc, rect, active ? RGB(52, 68, 97) : RGB(29, 38, 53));
            if (workspace.frame.focused == pane)
                fill(dc, {rect.left, std::max(rect.top, rect.bottom - pixel(2, surface.dpi)), rect.right, rect.bottom}, RGB(92, 209, 232));
            rect.left += pixel(9, surface.dpi);
            text(dc, rect, labels[pane - 1]);
        };
        if (surface.pane) {
            label(surface.pane, {0, 0, logical(area.right, surface.dpi), 28}, workspace.frame.focused == surface.pane);
        } else {
            for (const auto& group : workspace.frame.groups) {
                auto rect = pixels(group.content, surface.dpi);
                fill(dc, rect, RGB(25, 33, 48));
                rect.left += pixel(12, surface.dpi);
                rect.bottom = std::min(rect.bottom, rect.top + pixel(48, surface.dpi));
                text(dc, rect, labels[group.active - 1]);
            }
            for (const auto& tab : workspace.frame.tabs) label(tab.pane, tab.bounds, tab.pane == tab.group_active);
            for (const auto& divider : workspace.frame.dividers) fill(dc, pixels(divider.bounds, surface.dpi), RGB(70, 82, 104));
            if (auto guide = workspace.guide()) {
                const auto rect = pixels(*guide, surface.dpi);
                SetDCBrushColor(dc, RGB(92, 209, 232));
                FrameRect(dc, &rect, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
            }
        }
        if (font) SelectObject(dc, font);
        EndPaint(surface.handle, &paint_state);
    }

    void load() {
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
        case WM_PAINT: paint(surface); return 0;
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
            pointer(surface, message, data); return 0;
        case WM_CAPTURECHANGED:
            if (pressed == &surface) cancel();
            return 0;
        case WM_KEYDOWN:
            if (key == VK_ESCAPE) cancel();
            else if (key == VK_TAB) workspace.nextTab((GetKeyState(VK_SHIFT) & 0x8000) != 0);
            else if (key == VK_F2 && !layout_path.empty()) writeLayout(layout_path, workspace.save());
            else if (key == VK_F5 && !layout_path.empty()) load();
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

void selfTest(App& app, const std::filesystem::path& output) {
    auto& workspace = app.workspace;
    const auto original = workspace.save();
    for (const auto dpi : {96U, 120U, 192U}) {
        RECT outer{30, 50, 30 + pixel(760, dpi), 50 + pixel(480, dpi)};
        SendMessageW(app.main.handle, WM_DPICHANGED, MAKEWPARAM(dpi, dpi), reinterpret_cast<LPARAM>(&outer));
        require(app.main.dpi == dpi, "The real window ignored WM_DPICHANGED");
        checked(workspace.restore(original), "restore baseline at each DPI");
        app.sync(true);
        const auto tab = [&](DockPaneId id) {
            const auto found = std::ranges::find(workspace.frame.tabs, id, &DockTabBox::pane);
            require(found != workspace.frame.tabs.end(), "Expected a docked tab");
            return found->bounds;
        };
        const auto send = [&](UINT message, LayoutPoint at) { app.addProbeMessage(app.main, message, at); };
        const auto drag = [&](LayoutPoint from, LayoutPoint to) {
            send(WM_LBUTTONDOWN, from);
            send(WM_MOUSEMOVE, to);
            send(WM_LBUTTONUP, to);
            SendMessageW(app.main.handle, synchronize, 0, 0);
            require(app.failure.empty(), app.failure);
        };
        const auto prior = workspace.frame.dividers.front().fraction;
        const auto grip = center(workspace.frame.dividers.front().bounds);
        drag(grip, {grip.x + 74, grip.y});
        require(workspace.frame.dividers.front().fraction > prior + .07, "DPI-normalized divider drag did not resize");
        const auto viewport_tab = tab(viewport);
        drag(center(tab(console)), {viewport_tab.x + viewport_tab.width / 4, center(viewport_tab).y});
        require(workspace.frame.focused == console && tab(console).x < tab(viewport).x, "DPI-normalized tab reorder failed");
        const auto canceled = workspace.save();
        const auto console_tab = center(tab(console));
        send(WM_LBUTTONDOWN, console_tab);
        send(WM_MOUSEMOVE, {console_tab.x + 35, console_tab.y + 48});
        SendMessageW(app.main.handle, WM_CAPTURECHANGED, 0, 0);
        send(WM_LBUTTONUP, {console_tab.x + 35, console_tab.y + 48});
        require(workspace.save() == canceled, "Capture loss committed a drag");
        drag(center(tab(console)), {workspace.port.width + 46, 65});
        require(workspace.frame.floating.size() == 1 && app.detached.contains(console), "Undock did not create a real floating window");
        auto& floating = *app.detached.at(console);
        require(IsWindow(floating.handle) && GetWindow(floating.handle, GW_OWNER) == app.main.handle, "Floating window has wrong owner");
        const auto moved_before = workspace.frame.floating.front().bounds;
        RECT native{};
        GetWindowRect(floating.handle, &native);
        SetWindowPos(floating.handle, nullptr, native.left - 13, native.top + 9, 0, 0,
                     SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        require(workspace.frame.floating.front().bounds != moved_before, "Real floating-window move did not update persistence");
        GetWindowRect(floating.handle, &native);
        const auto floating_dpi = dpi == 192 ? 96U : 192U;
        native.right = native.left + pixel(338, floating_dpi);
        native.bottom = native.top + pixel(232, floating_dpi);
        SendMessageW(floating.handle, WM_DPICHANGED, MAKEWPARAM(floating_dpi, floating_dpi), reinterpret_cast<LPARAM>(&native));
        const auto at_dpi = workspace.frame.floating.front().bounds;
        require(floating.dpi == floating_dpi && at_dpi.width == 338 && at_dpi.height == 232,
                "Floating DPI transition lost logical window dimensions");
        const auto saved = workspace.save();
        SendMessageW(app.main.handle, WM_KEYDOWN, VK_F2, 0);
        require(readLayout(output) == saved, "Win32 Save did not persist the exact layout");
        SendMessageW(app.main.handle, WM_KEYDOWN, VK_TAB, 0);
        require(workspace.frame.focused != console, "Keyboard tab selection did not change focus");
        SendMessageW(app.main.handle, WM_KEYDOWN, VK_F5, 0);
        require(workspace.save() == saved && workspace.frame.focused == console, "Win32 Restore lost layout or focus");
        if (dpi == 192) {
            auto damaged = saved;
            damaged.back() ^= std::byte{1};
            writeLayout(output, damaged);
            SendMessageW(app.main.handle, WM_KEYDOWN, VK_F5, 0);
            require(app.failure.starts_with("restore layout") && workspace.save() == saved,
                    "Invalid on-disk layout changed the active workspace");
            app.failure.clear();
            writeLayout(output, saved);
        }

        const auto start = [&] {
            POINT point{pixel(14, floating.dpi), pixel(12, floating.dpi)};
            ClientToScreen(floating.handle, &point);
            ScreenToClient(app.main.handle, &point);
            return LayoutPoint{logical(point.x, app.main.dpi), logical(point.y, app.main.dpi)};
        }();
        auto destination = center(tab(viewport));
        destination.x += 6;
        app.addProbeMessage(floating, WM_LBUTTONDOWN, start);
        app.addProbeMessage(floating, WM_MOUSEMOVE, destination);
        app.addProbeMessage(floating, WM_LBUTTONUP, destination);
        SendMessageW(app.main.handle, synchronize, 0, 0);
        require(workspace.frame.floating.empty() && app.detached.empty() && workspace.frame.focused == console,
                "Cross-window redock failed");
        require(app.failure.empty(), app.failure);
    }
    std::cout << "{\"dock_win32\":\"passed\",\"dpi_messages\":[96,120,192],"
                 "\"real_owned_windows\":3,\"native_move_save_restore\":true,\"invalid_file_preserved_layout\":true,"
                 "\"floating_dpi_changes\":3,\"redocked\":3}\n";
}
} // namespace

int wmain(int argc, wchar_t** argv) try {
    const bool test = argc == 3 && std::wstring_view(argv[1]) == L"--verify";
    require(argc == 1 || (argc == 3 && (test || std::wstring_view(argv[1]) == L"--layout")),
            "Usage: gui_docking_win32 [--layout file | --verify file]");
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    const auto file = argc == 3 ? std::filesystem::path(argv[2]) : std::filesystem::path{};
    App app(test, file);
    if (test) {
        selfTest(app, file);
    } else {
        MSG message{};
        while (GetMessageW(&message, nullptr, 0, 0) > 0) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
    }
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}

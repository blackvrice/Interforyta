#include "win32_host.hpp"

#include <iostream>

namespace {
using namespace graphics_ui::example;
using namespace graphics_ui::example::docking;
using namespace graphics_ui::example::docking::win32;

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
    const auto [test, file] = options(argc, argv, "Usage: gui_docking_win32 [--layout file | --verify file]");
    App app(test, file);
    if (!test) return run();
    selfTest(app, file);
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}

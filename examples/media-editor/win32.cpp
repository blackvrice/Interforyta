#include "../docking/win32_host.hpp"
#include "editor.hpp"

#include <iostream>

namespace {
using namespace graphics_ui::example;
using namespace graphics_ui::example::docking;
using namespace graphics_ui::example::docking::win32;
using namespace graphics_ui::example::media_editor;

template<class Read>
auto probeClient(const Surface& surface, Read read) {
    RECT bounds{};
    GetClientRect(surface.handle, &bounds);
    struct Capture {
        HWND window;
        HDC reference, canvas;
        HBITMAP bitmap;
        HGDIOBJ previous{};
        ~Capture() {
            if (previous) SelectObject(canvas, previous);
            if (bitmap) DeleteObject(bitmap);
            if (canvas) DeleteDC(canvas);
            if (reference) ReleaseDC(window, reference);
        }
    } buffer{surface.handle, GetDC(surface.handle), nullptr, nullptr};
    require(buffer.reference != nullptr, "Open the client device context");
    buffer.canvas = CreateCompatibleDC(buffer.reference);
    buffer.bitmap = CreateCompatibleBitmap(buffer.reference, bounds.right, bounds.bottom);
    require(buffer.canvas && buffer.bitmap, "Allocate the offscreen Media Editor surface");
    buffer.previous = SelectObject(buffer.canvas, buffer.bitmap);
    require(buffer.previous != nullptr, "Select the offscreen bitmap");
    SendMessageW(surface.handle, WM_PRINTCLIENT, reinterpret_cast<WPARAM>(buffer.canvas), PRF_CLIENT);
    return read(buffer.canvas);
}

COLORREF probePixel(const Surface& surface, LayoutPoint at) {
    return probeClient(surface, [&](HDC canvas) { return GetPixel(canvas, pixel(at.x, surface.dpi), pixel(at.y, surface.dpi)); });
}

std::vector<COLORREF> probeInspector(const Surface& surface, LayoutRect area) {
    return probeClient(surface, [&](HDC canvas) {
        const auto rect = pixels({area.x + 10, area.y + 63, 125, 48}, surface.dpi);
        std::vector<COLORREF> comparison;
        for (auto y = rect.top; y < rect.bottom; ++y) {
            for (auto x = rect.left; x < rect.right; ++x) comparison.push_back(GetPixel(canvas, x, y));
        }
        return comparison;
    });
}

void selfTest(App& app, const std::filesystem::path& output, const Editor& editor) {
    auto& work = app.workspace;
    auto& main = app.main;
    const auto& project = editor.project();
    constexpr UINT dpi = 120;
    RECT outer{20, 35, 20 + pixel(1100, dpi), 35 + pixel(720, dpi)};
    SendMessageW(main.handle, WM_DPICHANGED, MAKEWPARAM(dpi, dpi), reinterpret_cast<LPARAM>(&outer));
    require(main.dpi == dpi && work.frame.tabs.size() == media_panes.size(), "Native Media Editor did not initialize at 125% DPI");

    const auto tab = [&](DockPaneId pane) {
        const auto found = std::ranges::find(work.frame.tabs, pane, &DockTabBox::pane);
        require(found != work.frame.tabs.end(), "Media pane tab is missing");
        return center(found->bounds);
    };
    const auto body = [&](DockPaneId pane) {
        const auto found = std::ranges::find(work.frame.groups, pane, &DockGroupBox::active);
        require(found != work.frame.groups.end(), "Media pane content is missing");
        return found->content;
    };
    const auto mouse = [&](UINT action, LayoutPoint at, WPARAM flags = 0) { app.addProbeMessage(main, action, at, flags); };
    const auto click = [&](LayoutPoint at, WPARAM flags = 0) {
        mouse(WM_LBUTTONDOWN, at, flags);
        mouse(WM_LBUTTONUP, at, flags);
        SendMessageW(main.handle, synchronize, 0, 0);
        require(app.failure.empty(), app.failure);
    };
    const auto drag = [&](LayoutPoint from, LayoutPoint to) {
        mouse(WM_LBUTTONDOWN, from);
        mouse(WM_MOUSEMOVE, to);
        mouse(WM_LBUTTONUP, to);
        SendMessageW(main.handle, synchronize, 0, 0);
        require(app.failure.empty(), app.failure);
    };
    const auto timeline = body(timeline_pane);
    const auto time = [&](Frame at, int lane = 0) {
        return LayoutPoint{timeline.x + 64.5 + static_cast<double>(at) * 3., timeline.y + 56 + lane * 38.};
    };
    const auto preview = body(preview_pane);
    const auto color_sample = center(preview);
    const auto inspector_area = body(inspector_pane);
    const auto initial_inspector = probeInspector(main, inspector_area);
    require(probePixel(main, color_sample) == RGB(36, 82, 121), "Initial preview placeholder pixel differs");
    require(probePixel(main, time(55)) == RGB(37, 121, 128), "Selected clip did not paint in the timeline");

    drag(time(40), time(60));
    require(project.find(1).value().start == 32, "Win32 clip drag did not move the clip");
    drag(time(32), time(42));
    require(project.find(1) == Clip{1, 1, 0, 42, 68, 30}, "Win32 trim did not preserve source and clip end");
    require(probeInspector(main, inspector_area) != initial_inspector, "Inspector did not repaint its clip timing fields");
    click(time(175, 1), MK_SHIFT);
    require(editor.selected().size() == 2, "Win32 Shift-click did not add selection");
    drag(time(68), time(80));
    require(project.find(1).value().start == 54 && project.find(2).value().start == 162, "Win32 multiselect drag did not move both clips");
    mouse(WM_LBUTTONDOWN, time(75));
    mouse(WM_MOUSEMOVE, time(95));
    SendMessageW(main.handle, WM_CAPTURECHANGED, 0, 0);
    mouse(WM_LBUTTONUP, time(95));
    require(project.find(1).value().start == 54 && project.find(2).value().start == 162, "Capture loss committed a timeline edit");
    auto scrub = time(70);
    scrub.y = timeline.y + 32;
    click(scrub);
    require(editor.cursor() == 70, "Native ruler did not scrub to frame 70");

    click(tab(effects_pane));
    const auto effects = body(effects_pane);
    click({effects.x + 24, effects.y + 119});
    require(project.find(1).value().effect == Effect::warm && probePixel(main, color_sample) == RGB(137, 77, 56),
            "Effect state did not reach the native preview");
    click(tab(audio_pane));
    const auto audio = body(audio_pane);
    const auto mixer = [&](double fraction) { click({audio.x + 10 + (audio.width - 20) * fraction, audio.y + 61}); };
    mixer(.11);
    require(project.tracks()[2].gain == 90 && project.audioLevel(2, editor.cursor()) == 64, "Mixer gain did not update the simulated level");
    mixer(.61);
    require(project.tracks()[2].mute && !project.audioLevel(2, editor.cursor()), "Mixer mute did not silence A1");
    mixer(.61);
    mixer(.89);
    require(project.tracks()[2].solo && !project.audioLevel(3, editor.cursor()), "Mixer solo did not suppress A2");

    const auto library = body(library_pane);
    click({library.x + 25, library.y + 156});
    click({library.x + 25, library.y + 186});
    require(project.find(5) == Clip{5, 5, 1, 70, 90, 0}, "Asset library did not add the selected clip at the playhead");
    const auto effects_tab = tab(effects_pane);
    drag(effects_tab, {work.port.width + 38, 58});
    require(app.detached.contains(effects_pane) && GetWindow(app.detached.at(effects_pane)->handle, GW_OWNER) == main.handle,
            "Floating Effects pane does not own a native surface");
    const auto saved = work.save();
    SendMessageW(main.handle, WM_KEYDOWN, VK_F2, 0);
    require(readLayout(output) == saved, "Media Editor did not save its Dock workspace");
    auto& floating = *app.detached.at(effects_pane);
    SendMessageW(floating.handle, WM_LBUTTONDOWN, 0, MAKELPARAM(pixel(24, floating.dpi), pixel(114, floating.dpi)));
    require(project.find(5).value().effect == Effect::monochrome, "Floating Effects did not edit the selected clip");
    SendMessageW(floating.handle, WM_CLOSE, 0, 0);
    SendMessageW(main.handle, synchronize, 0, 0);
    require(app.detached.empty(), "Close did not redock Effects");
    SendMessageW(main.handle, WM_KEYDOWN, VK_F5, 0);
    require(work.save() == saved && app.detached.contains(effects_pane) && project.find(5).value().effect == Effect::monochrome,
            "Workspace restore did not preserve editor state and floating Effects layout");

    POINT wheel{pixel(scrub.x, dpi), pixel(scrub.y, dpi)};
    ClientToScreen(main.handle, &wheel);
    SendMessageW(main.handle, WM_MOUSEWHEEL, MAKEWPARAM(MK_CONTROL, WHEEL_DELTA), MAKELPARAM(wheel.x, wheel.y));
    require(editor.scale() == 3.75 && editor.visibleStart() == 14, "Ctrl+wheel did not zoom around the native pointer");
    SendMessageW(main.handle, WM_LBUTTONDOWN, 0, MAKELPARAM(pixel(timeline.x + 20, dpi), pixel(timeline.y + 15, dpi)));
    SendMessageW(main.handle, WM_KEYDOWN, VK_DELETE, 0);
    require(project.size() == 4 && !project.find(5) && app.failure.empty(), "Delete did not remove the selected clip");
    std::cout << "{\"media_editor_win32\":\"passed\",\"dpi\":120,\"clip_and_preview_pixels\":true,"
                 "\"move_trim_group_cancel_scrub\":true,\"library_effects_audio\":true,\"inspector_repaint\":true,"
                 "\"floating_layout_roundtrip\":true,\"zoom_delete\":true}\n";
}

} // namespace

int wmain(int argc, wchar_t** argv) try {
    const auto [test, file] = options(argc, argv, "Usage: gui_media_editor_win32 [--layout file | --verify file]");
    Editor editor;
    App app(test, file, makeWorkspace(), media_labels, L"GraphicsUI Media Editor", &editor);
    if (!test) return run();
    selfTest(app, file, editor);
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}

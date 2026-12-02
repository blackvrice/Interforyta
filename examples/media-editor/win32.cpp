#include "../docking/win32_host.hpp"
#include "editor.hpp"

#ifdef GUI_MEDIA_VIDEO
#include "video_fixture.hpp"
#include "video_preview.hpp"
#include "../docking/editor_soak.hpp"
#include <chrono>
#endif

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

#ifdef GUI_MEDIA_VIDEO
namespace core = graphics_ui::core;
namespace sdk = graphics_ui::sdk;

template<class T>
T mustVideo(sdk::Result<T> result) {
    if (!result) throw std::runtime_error(result.error().message);
    return std::move(*result);
}

template<class Ready>
void awaitVideo(const App& app, const VideoPreview& video, const char* phase, Ready ready) {
    const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(15);
    while (!ready()) {
        MSG message{};
        while (PeekMessageW(&message, app.main.handle, refresh_content, refresh_content, PM_REMOVE)) DispatchMessageW(&message);
        require(app.failure.empty(), app.failure);
        const auto status = video.status();
        if (status.starts_with(L"Video unavailable") || std::chrono::steady_clock::now() >= end) {
            std::wcerr << L"Preview status: " << status << L'\n';
            throw std::runtime_error(std::string("Wait for video frame: ") + phase);
        }
        Sleep(3);
    }
}

std::size_t verifyPixels(const sdk::OffscreenImage& image, Frame source, bool validation) {
    const double scale = std::min(static_cast<double>(image.width) / fixture_width,
                                  static_cast<double>(image.height) / fixture_height);
    const double width = fixture_width * scale, height = fixture_height * scale;
    const double left = (image.width - width) / 2, top = (image.height - height) / 2;
    require(!validation || image.validation_errors == 0, "D3D12 validation rejected video composition");
    require(image.pixels.size() == static_cast<std::size_t>(image.width) * image.height, "Incomplete video surface pixels");
    std::size_t checked{};
    for (std::size_t y = 0; y < image.height; ++y) {
        for (std::size_t x = 0; x < image.width; ++x) {
            const double u = (static_cast<double>(x) + .5 - left) / width;
            const double v = (static_cast<double>(y) + .5 - top) / height;
            const auto pixel = image.pixels[y * image.width + x];
            if (u < -.02 || u > 1.02 || v < -.02 || v > 1.02) {
                require(pixel == core::RenderColor{0, 0, 0, 255}, "Letterbox failed to clear uncovered pixels");
                ++checked;
            } else if (u > .09 && u < .91 && v > .09 && v < .91 && std::abs(u - .5) > .07 && std::abs(v - .5) > .07) {
                const auto reference = fixtureColor(source, u > .5, v > .5);
                require(std::abs(pixel.red - reference.red) <= 17 && std::abs(pixel.green - reference.green) <= 17 &&
                        std::abs(pixel.blue - reference.blue) <= 17 && pixel.alpha == 255,
                        "Decoded video color, orientation or timestamp differs from the fixture");
                ++checked;
            }
        }
    }
    require(checked > 500, "Too few video pixels were compared");
    return checked;
}

// Diagnostic control: the same source reader/worker and seek sequence, without
// a Dock host, SDK renderer, swapchain, upload buffers or GPU readback.
void diagnoseDecodeHandles(const std::filesystem::path& folder, unsigned cycles) {
    namespace stress = docking::soak;
    std::filesystem::create_directories(folder);
    const auto file = folder / (L"decode-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(GetTickCount64()) + L".mp4");
    encodeVideoFixture(file);
    struct Sink {
        HWND handle = CreateWindowExW(0, L"STATIC", nullptr, 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, GetModuleHandleW(nullptr), nullptr);
        ~Sink() { if (handle) DestroyWindow(handle); }
    } sink;
    require(sink.handle != nullptr, "Create decoder-only notification sink");
    std::uint64_t checked_pixels{}, decoded_frames{};
    auto report = [&](std::string_view phase, unsigned cycle) {
        std::cout << "{\"decode_handle_probe\":" << std::quoted(phase) << ",\"cycle\":" << cycle
            << ",\"gdi\":" << GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS)
            << ",\"user\":" << GetGuiResources(GetCurrentProcess(), GR_USEROBJECTS)
            << ",\"decoded_frames\":" << decoded_frames << ",\"checked_pixels\":" << checked_pixels << "}\n" << std::flush;
    };
    report("before_worker", 0);
    {
        DecodeWorker worker(file, sink.handle);
        const auto decode = [&](VideoKey key) {
            worker.request(key);
            const auto deadline = stress::Clock::now() + std::chrono::seconds(15);
            while (stress::Clock::now() < deadline) {
                MSG message{};
                while (PeekMessageW(&message, sink.handle, refresh_content, refresh_content, PM_REMOVE)) DispatchMessageW(&message);
                if (auto result = worker.take()) {
                    require(result->key == key && result->frame && result->error.empty(), "Decoder-only source request failed");
                    const auto& frame = *result->frame;
                    require(frame.width == fixture_width && frame.height == fixture_height &&
                        frame.pixels.size() == static_cast<std::size_t>(frame.width) * frame.height * 4, "Decoder-only frame extent differs");
                    sdk::OffscreenImage image;
                    image.width = frame.width; image.height = frame.height;
                    image.pixels.resize(static_cast<std::size_t>(frame.width) * frame.height);
                    std::ranges::copy(frame.pixels, std::as_writable_bytes(std::span(image.pixels)).begin());
                    ++decoded_frames;
                    if (key.effect == Effect::original) checked_pixels += verifyPixels(image, key.source, false);
                    else {
                        require(std::ranges::all_of(image.pixels, [](auto p) { return p.red == p.green && p.green == p.blue && p.alpha == 255; }) &&
                            std::ranges::any_of(image.pixels, [](auto p) { return p.red > 0; }), "Decoder-only monochrome frame differs");
                        checked_pixels += image.pixels.size();
                    }
                    return;
                }
                Sleep(3);
            }
            throw std::runtime_error("Decoder-only source request timed out");
        };
        decode({0, Effect::original});
        const auto cycle = [&] {
            const auto start = stress::Clock::now();
            decode({10, Effect::original});
            worker.request(VideoKey{24, Effect::original});
            decode({41, Effect::original});
            decode({41, Effect::monochrome});
            decode({41, Effect::original});
            decode({0, Effect::original});
            // Include elapsed worker lifetime in this control; do not use its times as a benchmark.
            std::this_thread::sleep_until(start + std::chrono::milliseconds(250));
        };
        for (unsigned i = 0; i < 8; ++i) cycle();
        report("initial", 0);
        stress::reportGuiWindows("decoder_only", "initial", 0);
        for (unsigned i = 1; i <= cycles; ++i) { cycle(); report("checkpoint", i); }
        stress::reportGuiWindows("decoder_only", "final", cycles);
    }
    report("after_worker_join", cycles);
    std::cout << "{\"decode_handle_probe\":\"complete\",\"cycles\":" << cycles << ",\"correctness\":true}\n";
}

void verifyBorrowedUpload(sdk::Renderer& renderer, bool validation) {
    const std::array<core::RenderColor, 2> expected{{{8, 20, 40, 255}, {60, 100, 140, 255}}};
    std::array pixels{expected[0], core::RenderColor{255, 0, 0, 255}, expected[1], core::RenderColor{255, 0, 0, 255}};
    auto bytes = std::as_bytes(std::span(pixels));
    const auto rejected = renderer.uploadViewport({1, 2, sdk::Format::rgba8_unorm, 8, bytes.first(11)});
    require(!rejected && rejected.error().code == sdk::ErrorCode::invalid_argument, "Short padded viewport upload was accepted");
    auto source = mustVideo(renderer.uploadViewport({1, 2, sdk::Format::rgba8_unorm, 8, bytes}));
    constexpr sdk::OffscreenTarget letterbox{17, 13, sdk::Format::rgba8_unorm, {21, 39, 57, 255}};
    const auto direct = mustVideo(renderer.finishFrame(mustVideo(renderer.submitFrame({}, letterbox,
        {1., sdk::ViewportLayer{source, {3, 1, 9, 11}}}))));
    const auto general = mustVideo(renderer.finishFrame(mustVideo(renderer.submitFrame({}, letterbox,
        {2., sdk::ViewportLayer{source, {1.5, .5, 4.5, 5.5}}}))));
    require(direct.pixels == general.pixels && direct.statistics.draw_calls == 1 && general.statistics.draw_calls == 2 &&
        direct.pixels.front() == letterbox.clear && (!validation || (direct.validation_errors == 0 && general.validation_errors == 0)),
        "Opaque letterboxed upload differs from general composition");
    pixels[0].alpha = 128;
    auto translucent = mustVideo(renderer.uploadViewport({1, 2, sdk::Format::rgba8_unorm, 8, bytes}));
    const auto blended = mustVideo(renderer.finishFrame(mustVideo(renderer.submitFrame({}, letterbox,
        {1., sdk::ViewportLayer{translucent, {3, 1, 9, 11}}}))));
    require(blended.statistics.draw_calls == 2 && blended.pixels != direct.pixels,
        "Nonopaque upload bypassed source-over composition");
    pixels.fill({255, 255, 255, 255});
    const auto ticket = mustVideo(renderer.submitFrame({}, {1, 2}, {1., sdk::ViewportLayer{source, {0, 0, 1, 2}}}));
    source = {};
    const auto image = mustVideo(renderer.finishFrame(ticket));
    require(std::ranges::equal(expected, image.pixels) && (!validation || image.validation_errors == 0),
            "Padded viewport upload did not own caller bytes or retain the submitted texture");
}

void verifyVideo(App& app, VideoPreview& video, bool validation) {
    auto& main = app.main;
    const auto scrub = [&](Frame frame) {
        const auto timeline = std::ranges::find(app.workspace.frame.groups, timeline_pane, &DockGroupBox::active);
        require(timeline != app.workspace.frame.groups.end(), "Timeline is not docked");
        const auto area = timeline->content;
        const auto point = LayoutPoint{area.x + 64.5 + 3 * static_cast<double>(frame), area.y + 32};
        app.addProbeMessage(main, WM_LBUTTONDOWN, point);
        app.addProbeMessage(main, WM_LBUTTONUP, point);
    };
    const auto displayed = [&](Frame source) { return video.displayed() == VideoKey{source, Effect::original}; };
    awaitVideo(app, video, "first frame", [&] { return displayed(0); });
    require(video.timestamp() == 0 && GetParent(video.window()) == main.handle, "The first frame was not attached to the docked Preview");
    auto& renderer = video.device();
    require(renderer.selection().route == sdk::Route::d3d12, "Video Preview did not use D3D12");
    verifyBorrowedUpload(renderer, validation);
    const auto first = video.capture();

    scrub(31);
    scrub(47);
    scrub(53);
    require(!video.displayed(), "An obsolete video frame remained active after a seek");
    awaitVideo(app, video, "latest seek", [&] { return displayed(41); });
    require(video.timestamp() / 10'000 >= 1360 && video.timestamp() / 10'000 <= 1370,
            "A stale asynchronous seek returned the wrong video timestamp");
    const auto second = video.capture();
    require(mustVideo(renderer.resourceStatistics()).pending_surface_frames == 2, "Video replacements did not coexist in flight");
    std::size_t compared = verifyPixels(mustVideo(renderer.finishFrame(second)), 41, validation);
    compared += verifyPixels(mustVideo(renderer.finishFrame(first)), 0, validation);

    const auto old_extent = video.capture();
    const auto original_child = video.window();
    RECT window{};
    GetWindowRect(main.handle, &window);
    require(SetWindowPos(main.handle, nullptr, 0, 0, window.right - window.left + 90, window.bottom - window.top + 65,
                         SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE) != 0, "Resize hidden video window");
    const auto stale_extent = renderer.finishFrame(old_extent);
    require(!stale_extent && stale_extent.error().code == sdk::ErrorCode::stale_frame && video.window() == original_child && displayed(41),
            "Resize did not retire only the superseded surface tickets");

    const auto old_surface = video.capture();
    const auto preview_tab = std::ranges::find(app.workspace.frame.tabs, preview_pane, &DockTabBox::pane)->bounds;
    const auto outside = LayoutPoint{app.workspace.port.width + 35, 78};
    app.addProbeMessage(main, WM_LBUTTONDOWN, center(preview_tab));
    app.addProbeMessage(main, WM_MOUSEMOVE, outside);
    app.addProbeMessage(main, WM_LBUTTONUP, outside);
    SendMessageW(main.handle, synchronize, 0, 0);
    require(app.failure.empty(), app.failure);
    require(app.detached.contains(preview_pane), "The Preview tab did not undock");
    if (!video.window() || !displayed(41)) {
        std::wcerr << L"Floating Preview status: " << video.status() << L'\n';
        throw std::runtime_error("Floating Preview did not retain the current video texture");
    }
    const auto floating = app.detached.at(preview_pane)->handle;
    require(GetParent(video.window()) == floating && GetWindow(floating, GW_OWNER) == main.handle,
            "The preview child was not attached to the actual floating window");
    const auto stale_surface = renderer.finishFrame(old_surface);
    require(!stale_surface && stale_surface.error().code == sdk::ErrorCode::stale_frame, "A retired surface ticket remained live after undocking");
    compared += verifyPixels(mustVideo(renderer.finishFrame(video.capture())), 41, validation);
    SendMessageW(floating, WM_CLOSE, 0, 0);
    SendMessageW(main.handle, synchronize, 0, 0);
    require(!IsWindow(floating) && video.window() && GetParent(video.window()) == main.handle && displayed(41), "Re-docking lost the decoded image");
    compared += verifyPixels(mustVideo(renderer.finishFrame(video.capture())), 41, validation);

    scrub(79); // Cursor remains in the project clip, but passes the end of the source file.
    awaitVideo(app, video, "end of source", [&] { return video.status() == L"No frame at this source time"; });
    require(!video.displayed() && (!video.window() || !(GetWindowLongPtrW(video.window(), GWL_STYLE) & WS_VISIBLE)),
            "An expired source reused a stale video frame");
    scrub(22);
    awaitVideo(app, video, "return from end of source", [&] { return displayed(10); });
    const auto live_child = video.window();
    (void)video.capture(); // Teardown also retires an uncollected surface frame.
    const auto adapter = renderer.selection().adapter.value();
    const auto fingerprint = renderer.selection().sdk_fingerprint;
    SendMessageW(main.handle, WM_CLOSE, 0, 0);
    require(!main.handle && !video.window() && !IsWindow(live_child) && app.failure.empty(), "Close leaked the Preview child or swapchain");
    std::cout << "{\"media_video\":\"passed\",\"decoder\":\"Media Foundation H.264\",\"backend\":\"D3D12\",\"adapter\":\""
              << adapter.name << "\",\"sdk_fingerprint\":\"" << fingerprint << "\",\"validation\":" << std::boolalpha << validation
              << ",\"compared_pixels\":" << compared << ",\"two_frames_in_flight\":true,\"latest_seek\":true,"
                 "\"letterboxing\":true,\"padded_upload\":true,\"resize_and_redock\":true,\"end_of_source\":true,\"close\":true}\n";
}

void soakVideo(App& app, VideoPreview& video, const Editor& editor, docking::soak::Settings settings, bool validation) {
    namespace stress = docking::soak;
    const auto initial = editor.project().find(1).value();
    const auto capture = [&] { return mustVideo(video.device().finishFrame(video.capture())); };
    const auto await = [&](Frame source, Effect effect = Effect::original) {
        awaitVideo(app, video, "soak source", [&] { return video.displayed() == VideoKey{source, effect}; });
    };
    const auto at = [&](Frame frame, bool ruler) {
        const auto area = stress::body(app, timeline_pane);
        return LayoutPoint{area.x + 64.5 + 3 * static_cast<double>(frame), area.y + (ruler ? 32 : 56)};
    };
    const auto scrub = [&](Frame frame) { stress::click(app, at(frame, true)); };
    await(0);
    SendMessageW(app.main.handle, WM_KEYDOWN, VK_F2, 0);
    const auto baseline = app.workspace.save();
    unsigned trace_cycle{};
    std::optional<graphics_ui::example::baseline::GuiHandles> prior_handles;
    const auto trace = [&](std::string_view phase) {
        if (!settings.trace_gui_handles) return;
        const graphics_ui::example::baseline::GuiHandles observed{GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS),
            GetGuiResources(GetCurrentProcess(), GR_USEROBJECTS)};
        // Observation only: do not pump messages, sleep, or change the checkpoint gate.
        std::cerr << "{\"gui_handle_trace\":true,\"cycle\":" << trace_cycle
            << ",\"warmup\":" << std::boolalpha << (trace_cycle <= settings.warmup_cycles)
            << ",\"phase\":" << std::quoted(phase)
            << ",\"gdi\":" << observed.gdi << ",\"user\":" << observed.user << "}\n";
        if (!prior_handles || prior_handles->gdi != observed.gdi || prior_handles->user != observed.user) {
            try { stress::reportGuiWindows("trace", phase, trace_cycle); } catch (...) {}
            prior_handles = observed;
        }
    };
    const auto cycle = [&]() -> std::uint64_t {
        ++trace_cycle;
        trace("start");
        stress::drag(app, at(40, false), at(46, false));
        trace("move_clip");
        require(editor.project().find(1)->start == initial.start + 6, "Soak clip move did not commit");
        stress::drag(app, at(46, false), at(40, false));
        trace("restore_clip");
        require(editor.project().find(1) == initial, "Soak clip inverse move did not restore the model");
        scrub(22);
        await(10);
        trace("seek_10");
        const auto first = video.capture();
        scrub(36);
        scrub(53);
        await(41);
        trace("seek_41");
        const auto second = video.capture();
        auto& renderer = video.device();
        std::uint64_t compared = verifyPixels(mustVideo(renderer.finishFrame(second)), 41, validation);
        compared += verifyPixels(mustVideo(renderer.finishFrame(first)), 10, validation);
        trace("readbacks");

        stress::click(app, stress::tab(app, effects_pane));
        const auto effects = stress::body(app, effects_pane);
        stress::click(app, {effects.x + 24, effects.y + 85});
        require(editor.project().find(1)->effect == Effect::monochrome, "Soak effect did not reach the selected clip");
        await(41, Effect::monochrome);
        trace("monochrome");
        const auto mono = capture();
        require(std::ranges::all_of(mono.pixels, [](core::RenderColor color) { return color.red == color.green && color.green == color.blue && color.alpha == 255; }) &&
            std::ranges::any_of(mono.pixels, [](core::RenderColor color) { return color.red > 0; }) &&
            (!validation || mono.validation_errors == 0), "Soak monochrome frame differs");
        compared += mono.pixels.size();
        stress::click(app, {effects.x + 24, effects.y + 54});
        await(41);
        trace("restore_effect");

        stress::click(app, stress::tab(app, audio_pane));
        const auto audio = stress::body(app, audio_pane);
        const LayoutPoint mute{audio.x + 10 + (audio.width - 20) * .61, audio.y + 61};
        stress::click(app, mute);
        require(editor.project().tracks()[2].mute && !editor.project().audioLevel(2, editor.cursor()), "Soak mixer mute did not publish");
        stress::click(app, mute);
        trace("mixer");
        require(!editor.project().tracks()[2].mute && editor.project().audioLevel(2, editor.cursor()) > 0, "Soak mixer restore did not publish");
        compared += verifyPixels(settings.fixed_surface_diagnostic ? stress::exerciseFixedSurface(app, video) : stress::exerciseSurface(app, video, preview_pane), 41, validation);
        trace("restore_layout");
        await(41);
        scrub(12);
        await(0);
        compared += verifyPixels(capture(), 0, validation);
        trace("restore_source");
        require(editor.project().find(1) == initial && editor.project().size() == 4 && editor.cursor() == 12 &&
            app.workspace.save() == baseline, "Media cycle did not restore its initial model and layout");
        return compared;
    };
    stress::run("media", app, video, settings, validation, cycle);
}

int runVideo(int argc, wchar_t** argv) {
    const bool soak = std::wstring_view(argv[1]) == L"--soak-video";
    const bool verify = soak || std::wstring_view(argv[1]) == L"--verify-video";
    require(argc >= 3, "Specify a local video file or a verification output folder");
    auto input = std::filesystem::absolute(argv[2]);
    std::filesystem::path layout;
    sdk::Options options;
    options.reuse_viewport_textures = true;
    docking::soak::Settings settings;
    for (int index = 3; index < argc; ++index) {
        const std::wstring_view argument = argv[index];
        if (argument == L"--warp") options.adapter_class = sdk::AdapterClass::software;
        else if (argument == L"--validation") options.validation = true;
        else if (argument == L"--reuse-composition-targets") {
            options.reuse_composition_targets = true;
            settings.reuse_composition_targets = true;
        }
        else if (argument == L"--reuse-upload-buffers") {
            options.reuse_upload_buffers = true;
            settings.reuse_upload_buffers = true;
        }
        else if (argument == L"--reuse-command-lists") {
            options.reuse_command_lists = true;
            settings.reuse_command_lists = true;
        }
        else if (argument == L"--batch-clipped-glyphs") options.batch_clipped_glyphs = settings.batch_clipped_glyphs = true;
        else if (argument == L"--reuse-prepared-geometry") options.reuse_prepared_geometry = settings.reuse_prepared_geometry = true;
        else if (soak && argument == L"--fixed-surface-diagnostic") settings.fixed_surface_diagnostic = true;
        else if (soak && argument == L"--allow-driver-user-plus-one") settings.allow_driver_user_plus_one = true;
        else if (soak && argument == L"--trace-gui-handles") settings.trace_gui_handles = true;
        else if (soak && argument == L"--product-baseline" && index + 1 < argc) {
            settings.baseline_cycles = docking::soak::secondsArgument(argv[++index]);
            settings.fixed_surface_diagnostic = true;
        }
        else if (soak && argument == L"--active-seconds" && index + 1 < argc) settings.active_seconds = docking::soak::secondsArgument(argv[++index]);
        else if (soak && argument == L"--idle-seconds" && index + 1 < argc) settings.idle_seconds = docking::soak::secondsArgument(argv[++index]);
        else if (soak && argument == L"--warmup" && index + 1 < argc) settings.warmup_cycles = docking::soak::secondsArgument(argv[++index]);
        else if (!verify && argument == L"--layout" && index + 1 < argc) layout = argv[++index];
        else throw std::runtime_error("Unknown video preview option");
    }
    require(!settings.trace_gui_handles || settings.baseline_cycles, "GUI handle trace requires a product baseline diagnostic");
    if (verify) {
        std::filesystem::create_directories(input);
        input /= L"preview-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(GetTickCount64()) + L".mp4";
        encodeVideoFixture(input);
        if (soak) { layout = input; layout.replace_extension(L".layout"); }
    }
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    VideoPreview video(input, options);
    Editor editor(&video);
    App app(verify, layout, makeWorkspace(), media_labels, L"GraphicsUI Media Editor", &editor);
    app.sync();
    if (!verify) return run();
    if (soak) soakVideo(app, video, editor, settings, options.validation);
    else verifyVideo(app, video, options.validation);
    return 0;
}
#endif

} // namespace

int wmain(int argc, wchar_t** argv) try {
#ifdef GUI_MEDIA_VIDEO
    if (argc >= 2 && std::wstring_view(argv[1]) == L"--diagnose-decode-handles") {
        require(argc == 4, "Specify a decoder-only diagnostic folder and cycle count");
        diagnoseDecodeHandles(std::filesystem::absolute(argv[2]), docking::soak::secondsArgument(argv[3]));
        return 0;
    }
    if (argc >= 2 && (std::wstring_view(argv[1]) == L"--video" || std::wstring_view(argv[1]) == L"--verify-video" || std::wstring_view(argv[1]) == L"--soak-video"))
        return runVideo(argc, argv);
#endif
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

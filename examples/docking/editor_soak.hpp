#pragma once

#include "win32_host.hpp"
#include <graphics-ui/sdk/renderer.hpp>
#include "../sdk/product_baseline.hpp"

#include <psapi.h>
#include <array>
#include <chrono>
#include <iostream>

namespace graphics_ui::example::docking::soak {
using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;

struct Settings {
    unsigned active_seconds = 300, idle_seconds = 20, warmup_cycles = 24;
    bool fixed_surface_diagnostic{};
    unsigned baseline_cycles{};
    bool reuse_composition_targets{};
    bool reuse_upload_buffers{};
    bool reuse_command_lists{};
    bool batch_clipped_glyphs{}, reuse_prepared_geometry{};
    bool trace_gui_handles{};
    // P11-09 이중 게이트 전용: 물리 GPU 드라이버의 1회성 USER +1만 허용(GDI 0, +2 이상 즉시 실패).
    bool allow_driver_user_plus_one{};
};

inline unsigned secondsArgument(std::wstring_view value) {
    unsigned number{};
    for (const auto digit : value) {
        require(digit >= L'0' && digit <= L'9' && number <= 3600, "Invalid soak duration or cycle count");
        number = number * 10 + static_cast<unsigned>(digit - L'0');
    }
    require(number > 0 && number <= 3600, "Soak duration or cycle count must be 1..3600");
    return number;
}

template<class T>
T must(sdk::Result<T> result) {
    if (!result) throw std::runtime_error(result.error().message);
    if constexpr (!std::is_void_v<T>) return std::move(*result);
}

inline void pump(win32::App& app) {
    MSG message{};
    while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
        require(message.message != WM_QUIT, "Editor terminated before the soak finished");
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    require(app.failure.empty(), app.failure);
}

inline void waitUntil(win32::App& app, Clock::time_point deadline) {
    while (Clock::now() < deadline) {
        const auto remaining = std::chrono::ceil<std::chrono::milliseconds>(deadline - Clock::now());
        const auto timeout = static_cast<DWORD>(std::max<std::int64_t>(0, remaining.count()));
        require(MsgWaitForMultipleObjectsEx(0, nullptr, timeout, QS_ALLINPUT, MWMO_INPUTAVAILABLE) != WAIT_FAILED,
                "Wait for editor messages");
        pump(app);
    }
}

inline sdk::RendererResourceStatistics drained(win32::App& app, sdk::Renderer& renderer) {
    const auto deadline = Clock::now() + 5s;
    while (true) {
        const auto stats = must(renderer.resourceStatistics());
        require(!stats.pending_frames && !stats.pending_surface_frames, "A logical frame ticket leaked at a checkpoint");
        if (!stats.native_pending_submissions) return stats;
        require(Clock::now() < deadline, "GPU submissions did not drain");
        waitUntil(app, Clock::now() + 5ms);
    }
}

struct Sample {
    std::uint64_t private_bytes{}, working_bytes{}, cpu_ticks{};
    DWORD gdi{}, user{};
    sdk::RendererResourceStatistics gpu;
    std::uint64_t presents{};
};

inline std::uint64_t ticks(FILETIME value) { return (std::uint64_t{value.dwHighDateTime} << 32) | value.dwLowDateTime; }

template<class Viewport>
Sample sample(win32::App& app, Viewport& viewport) {
    Sample result;
    result.gpu = drained(app, viewport.device());
    PROCESS_MEMORY_COUNTERS_EX memory{};
    memory.cb = sizeof(memory);
    require(GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&memory), sizeof(memory)) != 0,
            "Read editor process memory");
    result.private_bytes = memory.PrivateUsage;
    result.working_bytes = memory.WorkingSetSize;
    FILETIME creation{}, exit{}, kernel{}, user{};
    require(GetProcessTimes(GetCurrentProcess(), &creation, &exit, &kernel, &user) != 0, "Read editor process CPU time");
    result.cpu_ticks = ticks(kernel) + ticks(user);
    result.gdi = GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS);
    result.user = GetGuiResources(GetCurrentProcess(), GR_USEROBJECTS);
    result.presents = viewport.presentations();
    require(result.gdi > 0 && result.user > 0, "Read live editor GDI/USER handles");
    return result;
}

inline double elapsed(Clock::time_point start) { return std::chrono::duration<double>(Clock::now() - start).count(); }

inline void reportSample(std::string_view editor, std::string_view phase, double seconds, std::uint64_t cycles, const Sample& s) {
    std::cout << "{\"editor_soak\":\"sample\",\"editor\":" << std::quoted(editor) << ",\"phase\":" << std::quoted(phase)
        << ",\"seconds\":" << seconds << ",\"cycles\":" << cycles << ",\"private_bytes\":" << s.private_bytes
        << ",\"working_set_bytes\":" << s.working_bytes << ",\"cpu_ticks_100ns\":" << s.cpu_ticks
        << ",\"gdi\":" << s.gdi << ",\"user\":" << s.user << ",\"device_generation\":" << s.gpu.device_generation
        << ",\"native_resources\":" << s.gpu.native_resources << ",\"native_resource_bytes\":" << s.gpu.native_resource_bytes
        << ",\"native_pending\":" << s.gpu.native_pending_submissions << ",\"logical_pending\":" << s.gpu.pending_frames
        << ",\"presents\":" << s.presents << "}\n" << std::flush;
}

// GetGuiResources aggregates several object kinds, so collect only the current
// process's HWND classes on a diagnostic change. It is not a full USER inventory.
struct GuiWindowInventory {
    struct Window { std::uintptr_t id; DWORD thread; bool message_only; std::string class_name; };
    std::vector<Window> windows;
    bool complete = true;

    bool add(HWND hwnd, bool message_only) {
        DWORD process{};
        const auto thread = GetWindowThreadProcessId(hwnd, &process);
        if (process != GetCurrentProcessId()) return false;
        std::array<char, 256> name{};
        const auto length = GetClassNameA(hwnd, name.data(), static_cast<int>(name.size()));
        if (!thread || !length) complete = false;
        for (auto& c : name) if (c && (c < 32 || c > 126)) c = '?';
        windows.push_back({reinterpret_cast<std::uintptr_t>(hwnd), thread, message_only, name.data()});
        return true;
    }

    static BOOL CALLBACK child(HWND hwnd, LPARAM data) noexcept {
        auto& inventory = *reinterpret_cast<GuiWindowInventory*>(data);
        try { inventory.add(hwnd, false); }
        catch (...) { inventory.complete = false; return FALSE; }
        return TRUE;
    }

    static BOOL CALLBACK top(HWND hwnd, LPARAM data) noexcept {
        auto& inventory = *reinterpret_cast<GuiWindowInventory*>(data);
        try { if (inventory.add(hwnd, false)) EnumChildWindows(hwnd, child, data); }
        catch (...) { inventory.complete = false; return FALSE; }
        return TRUE;
    }
};

inline void reportGuiWindows(std::string_view context, std::string_view phase, unsigned cycle) {
    GuiWindowInventory inventory;
    if (!EnumWindows(GuiWindowInventory::top, reinterpret_cast<LPARAM>(&inventory))) inventory.complete = false;
    for (HWND hwnd{}; (hwnd = FindWindowExW(HWND_MESSAGE, hwnd, nullptr, nullptr));) inventory.add(hwnd, true);
    std::ranges::sort(inventory.windows, {}, &GuiWindowInventory::Window::id);
    std::cerr << "{\"gui_window_inventory\":true,\"context\":" << std::quoted(context) << ",\"phase\":" << std::quoted(phase)
        << ",\"cycle\":" << cycle << ",\"complete\":" << std::boolalpha << inventory.complete << ",\"windows\":[";
    bool first = true;
    for (const auto& window : inventory.windows) {
        if (!std::exchange(first, false)) std::cerr << ',';
        std::cerr << "{\"id\":" << window.id << ",\"thread\":" << window.thread << ",\"message_only\":" << window.message_only
            << ",\"class\":" << std::quoted(window.class_name) << '}';
    }
    std::cerr << "]}\n";
}

inline void sameResources(const Sample& baseline, const Sample& after, std::string_view phase = "soak", unsigned cycle = 0, bool allow_driver_user_plus_one = false) {
    require(after.gpu.device_generation == baseline.gpu.device_generation && after.gpu.native_resources == baseline.gpu.native_resources &&
        after.gpu.native_resource_bytes == baseline.gpu.native_resource_bytes, "GPU resource baseline changed at a settled checkpoint");
    const bool user_ok = allow_driver_user_plus_one
        ? (after.user >= baseline.user && after.user <= baseline.user + 1)
        : (after.user == baseline.user);
    if (after.gdi != baseline.gdi || !user_ok) {
        std::cerr << "{\"gui_handle_mismatch\":true,\"phase\":" << std::quoted(phase) << ",\"cycle\":" << cycle
            << ",\"baseline_gdi\":" << baseline.gdi << ",\"baseline_user\":" << baseline.user
            << ",\"observed_gdi\":" << after.gdi << ",\"observed_user\":" << after.user << "}\n";
        // Failure remains a failure even if the optional inventory is unavailable.
        try { reportGuiWindows("checkpoint", phase, cycle); } catch (...) {}
        throw std::runtime_error("GDI or USER handle count changed at a settled checkpoint");
    }
}

inline std::int64_t difference(std::uint64_t later, std::uint64_t earlier) {
    return static_cast<std::int64_t>(later) - static_cast<std::int64_t>(earlier);
}

inline std::uint64_t median(std::span<const std::uint64_t> values) {
    std::vector<std::uint64_t> sorted(values.begin(), values.end());
    std::ranges::sort(sorted);
    return sorted[sorted.size() / 2];
}

inline LayoutRect body(const win32::App& app, DockPaneId pane) {
    const auto group = std::ranges::find(app.workspace.frame.groups, pane, &DockGroupBox::active);
    require(group != app.workspace.frame.groups.end(), "Expected active editor panel");
    return group->content;
}

inline LayoutPoint tab(const win32::App& app, DockPaneId pane) {
    const auto found = std::ranges::find(app.workspace.frame.tabs, pane, &DockTabBox::pane);
    require(found != app.workspace.frame.tabs.end(), "Expected editor tab");
    return center(found->bounds);
}

inline void click(win32::App& app, LayoutPoint at, WPARAM flags = 0) {
    app.addProbeMessage(app.main, WM_LBUTTONDOWN, at, flags);
    app.addProbeMessage(app.main, WM_LBUTTONUP, at, flags);
    SendMessageW(app.main.handle, win32::synchronize, 0, 0);
}

inline void drag(win32::App& app, LayoutPoint from, LayoutPoint to) {
    app.addProbeMessage(app.main, WM_LBUTTONDOWN, from);
    app.addProbeMessage(app.main, WM_MOUSEMOVE, to);
    app.addProbeMessage(app.main, WM_LBUTTONUP, to);
    SendMessageW(app.main.handle, win32::synchronize, 0, 0);
    require(app.failure.empty(), app.failure);
}

template<class Viewport>
sdk::OffscreenImage exerciseFixedSurface(win32::App& app, Viewport& viewport) {
    const auto child = viewport.window();
    const auto parent = GetParent(child);
    RECT before{}, after{};
    require(child && GetClientRect(child, &before), "Read fixed viewport extent");
    const auto pending = viewport.capture();
    SendMessageW(app.main.handle, WM_KEYDOWN, VK_F5, 0);
    require(app.detached.empty() && viewport.window() == child && GetParent(child) == parent &&
        GetClientRect(child, &after) && EqualRect(&before, &after) && app.failure.empty(),
        "Fixed-surface diagnostic changed the native surface");
    // A same-extent layout restore must not retire a live frame ticket.
    return must(viewport.device().finishFrame(pending));
}

template<class Viewport>
sdk::OffscreenImage exerciseSurface(win32::App& app, Viewport& viewport, DockPaneId pane) {
    const auto pending = viewport.capture();
    const auto child = viewport.window();
    RECT extent{};
    require(GetWindowRect(app.main.handle, &extent) != 0, "Read editor extent");
    const auto width = extent.right - extent.left, height = extent.bottom - extent.top;
    constexpr UINT flags = SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE;
    require(SetWindowPos(app.main.handle, nullptr, 0, 0, width + 64, height + 40, flags) != 0, "Resize editor during workload");
    const auto stale_extent = viewport.device().finishFrame(pending);
    require(!stale_extent && stale_extent.error().code == sdk::ErrorCode::stale_frame && viewport.window() == child,
            "Resize retained an old surface ticket");
    require(SetWindowPos(app.main.handle, nullptr, 0, 0, width, height, flags) != 0, "Restore editor extent");
    const auto docking_ticket = viewport.capture();
    drag(app, tab(app, pane), {app.workspace.port.width + 36, 70});
    require(app.detached.contains(pane) && viewport.window() == child && GetParent(viewport.window()) == app.detached.at(pane)->handle,
        "Workload did not move the viewport to its floating HWND");
    const auto stale_dock = viewport.device().finishFrame(docking_ticket);
    require(!stale_dock && stale_dock.error().code == sdk::ErrorCode::stale_frame, "Floating viewport retained an old surface ticket");
    const auto floated = must(viewport.device().finishFrame(viewport.capture()));
    SendMessageW(app.main.handle, WM_KEYDOWN, VK_F5, 0);
    require(app.detached.empty() && viewport.window() == child && GetParent(viewport.window()) == app.main.handle && app.failure.empty(),
        "Saved Dock workspace did not restore the viewport");
    return floated;
}

template<class Viewport, class Cycle>
void runProductBaseline(std::string_view editor, win32::App& app, Viewport& viewport, Settings settings, bool validation, Cycle cycle) {
    require(settings.fixed_surface_diagnostic && settings.baseline_cycles, "Product baseline requires a fixed surface");
    for (unsigned index = 0; index < settings.warmup_cycles; ++index) { (void)cycle(); pump(app); }
    const auto reference = must(viewport.device().finishFrame(viewport.capture()));
    const auto reference_hash = baseline::imageFingerprint(reference);
    baseline::header(editor, "sdk_profiled_present", viewport.window(), viewport.device(), validation,
        settings.warmup_cycles, settings.baseline_cycles, reference_hash, settings.reuse_composition_targets, settings.reuse_upload_buffers, settings.reuse_command_lists,
        settings.batch_clipped_glyphs, settings.reuse_prepared_geometry, false, {}, true);
    const auto initial = sample(app, viewport);
    baseline::checkpoint(0, 0, 0, 0., baseline::memory(viewport.device()), baseline::GuiHandles{initial.gdi, initial.user});
    std::vector<baseline::Frame> frames;
    frames.reserve(16);
    viewport.setBaselineFrames(&frames);
    struct ClearRecorder { Viewport& view; ~ClearRecorder() { view.setBaselineFrames(nullptr); } } clear{viewport};
    std::uint64_t total_frames{}, total_pixels{};
    auto previous_presents = initial.presents;
    for (unsigned index = 1; index <= settings.baseline_cycles; ++index) {
        frames.clear();
        const auto start = Clock::now();
        total_pixels += cycle();
        pump(app);
        const auto elapsed_ms = baseline::elapsedMs(start);
        const auto settled = sample(app, viewport);
        sameResources(initial, settled, "product_cycle", index);
        require(frames.size() == settled.presents - previous_presents && !frames.empty(), "Product baseline lost editor presentations");
        previous_presents = settled.presents;
        for (const auto& frame : frames) baseline::writeFrame(++total_frames, index, "editor_cycle", frame);
        baseline::checkpoint(index, total_frames, total_pixels, elapsed_ms, baseline::memory(viewport.device()), baseline::GuiHandles{settled.gdi, settled.user});
    }
    viewport.setBaselineFrames(nullptr);
    const auto restored = must(viewport.device().finishFrame(viewport.capture()));
    require(restored.width == reference.width && restored.height == reference.height && restored.pixels == reference.pixels,
        "Profiled editor did not restore the unprofiled reference pixels");
    const auto child = viewport.window();
    (void)viewport.capture();
    SendMessageW(app.main.handle, WM_CLOSE, 0, 0);
    require(!app.main.handle && !viewport.window() && !IsWindow(child) && app.failure.empty(), "Product baseline leaked editor surface");
    baseline::complete(total_frames, total_pixels);
}

template<class Viewport, class Cycle>
void run(std::string_view editor, win32::App& app, Viewport& viewport, Settings settings, bool validation, Cycle cycle) {
    if (settings.baseline_cycles) { runProductBaseline(editor, app, viewport, settings, validation, cycle); return; }
    // Fixed acceptance bounds for both adapters; collect after identical, drained editor state.
    constexpr std::int64_t mib = 1024 * 1024;
    const auto adapter = viewport.device().selection().adapter->name;
    const auto fingerprint = viewport.device().selection().sdk_fingerprint;
    for (unsigned index = 0; index < settings.warmup_cycles; ++index) { (void)cycle(); pump(app); }
    const auto baseline = sample(app, viewport);
    reportSample(editor, "baseline", 0, 0, baseline);
    std::vector<std::uint64_t> private_samples{baseline.private_bytes};
    std::uint64_t cycles{}, compared{};
    const auto start = Clock::now();
    const auto deadline = start + std::chrono::seconds(settings.active_seconds);
    const auto interval = std::chrono::seconds(settings.active_seconds < 15 ? 1 : 5);
    auto next = start + interval;
    while (Clock::now() < deadline) {
        const auto cycle_start = Clock::now();
        compared += cycle();
        ++cycles;
        pump(app);
        if (Clock::now() >= next || Clock::now() >= deadline) {
            const auto observed = sample(app, viewport);
            reportSample(editor, "active", elapsed(start), cycles, observed);
            sameResources(baseline, observed, "soak", 0, settings.allow_driver_user_plus_one);
            private_samples.push_back(observed.private_bytes);
            require(difference(observed.private_bytes, baseline.private_bytes) <= 64 * mib, "Private memory exceeded the active growth budget");
            next = Clock::now() + interval;
        }
        waitUntil(app, std::min(deadline, cycle_start + 250ms));
    }
    const auto active = sample(app, viewport);
    const auto active_seconds = elapsed(start);
    sameResources(baseline, active, "active_end", 0, settings.allow_driver_user_plus_one);
    private_samples.push_back(active.private_bytes);
    reportSample(editor, "active_end", active_seconds, cycles, active);
    const auto idle_start = Clock::now();
    waitUntil(app, idle_start + std::chrono::seconds(settings.idle_seconds));
    const auto idle = sample(app, viewport);
    const auto idle_seconds = elapsed(idle_start);
    reportSample(editor, "idle_end", active_seconds + idle_seconds, cycles, idle);
    sameResources(baseline, idle, "idle_end", 0, settings.allow_driver_user_plus_one);
    const auto idle_cpu_percent = (idle.cpu_ticks - active.cpu_ticks) / (100'000.0 * idle_seconds);
    const auto peak_growth = difference(*std::ranges::max_element(private_samples), baseline.private_bytes);
    const auto quarter = std::max<std::size_t>(1, private_samples.size() / 4);
    const auto tail_growth = difference(median(std::span(private_samples).last(quarter)), median(std::span(private_samples).first(quarter)));
    require(peak_growth <= 64 * mib && tail_growth <= 16 * mib && difference(idle.private_bytes, baseline.private_bytes) <= 32 * mib,
        "Private memory trend exceeded the declared acceptance bounds");
    require(idle.presents == active.presents && idle_cpu_percent <= 5., "Idle editor presented or exceeded 5% of one CPU core");
    require(cycles > 0 && compared > 0 && active.presents > baseline.presents, "Active editor workload did not render");
    const auto child = viewport.window();
    (void)viewport.capture(); // Closing also retires one outstanding surface frame.
    SendMessageW(app.main.handle, WM_CLOSE, 0, 0);
    require(!app.main.handle && !viewport.window() && !IsWindow(child) && app.failure.empty(), "Editor shutdown leaked its native surface");
    std::cout << "{\"editor_soak\":\"passed\",\"editor\":" << std::quoted(editor) << ",\"adapter\":" << std::quoted(adapter)
        << ",\"sdk_fingerprint\":" << std::quoted(fingerprint) << ",\"validation\":" << std::boolalpha << validation
        << ",\"surface_churn\":" << !settings.fixed_surface_diagnostic
        << ",\"warmup_cycles\":" << settings.warmup_cycles << ",\"cycles\":" << cycles << ",\"compared_pixels\":" << compared
        << ",\"active_seconds\":" << active_seconds << ",\"idle_seconds\":" << idle_seconds
        << ",\"active_presents\":" << active.presents - baseline.presents << ",\"idle_presents\":" << idle.presents - active.presents
        << ",\"idle_cpu_percent_one_core\":" << idle_cpu_percent << ",\"private_peak_growth_bytes\":" << peak_growth
        << ",\"private_tail_growth_bytes\":" << tail_growth << ",\"private_final_growth_bytes\":" << difference(idle.private_bytes, baseline.private_bytes)
        << ",\"native_resources_stable\":true,\"handles_stable\":true,\"close\":true}\n" << std::flush;
}
} // namespace graphics_ui::example::docking::soak

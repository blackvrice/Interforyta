#pragma once

#include <graphics-ui/sdk/renderer.hpp>
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <psapi.h>
#include <chrono>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <locale>
#include <sstream>
#include <utility>
#include <stdexcept>
#include <thread>
#include <vector>

namespace graphics_ui::example::baseline {
namespace sdk = graphics_ui::sdk;
using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;

inline void require(bool value, const char* message) {
    if (!value) throw std::runtime_error(message);
}
template<class T> T must(sdk::Result<T> value) {
    if (!value) throw std::runtime_error(value.error().message);
    return std::move(*value);
}
inline double elapsedMs(Clock::time_point start) {
    return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
}

struct Frame {
    double cpu_ms{}, completion_wait_ms{};
    sdk::ProfiledPresentReceipt receipt;
    std::optional<double> gpu_ms, update_ms, layout_ms, list_ms;
    bool layout_cache_hit{};
};

// Used only by the product baseline mode. Serialize the timing slot so no sample
// can silently be dropped or attributed to a different presentation.
inline Frame present(sdk::Renderer& renderer, const core::DisplayList& list, core::RenderColor clear,
                     const sdk::DisplayListOptions& display) {
    Frame result;
    const auto start = Clock::now();
    result.receipt = must(renderer.presentProfiledSurface(list, clear, display, true));
    result.cpu_ms = elapsedMs(start);
    const auto wait = Clock::now();
    if (result.receipt.gpu_timing) {
        do {
            result.gpu_ms = must(renderer.pollSurfaceTiming(*result.receipt.gpu_timing));
            if (!result.gpu_ms) {
                require(Clock::now() - wait < 5s, "Product baseline GPU timing did not complete");
                std::this_thread::sleep_for(1ms);
            }
        } while (!result.gpu_ms);
    }
    result.completion_wait_ms = elapsedMs(wait);
    require(result.gpu_ms.has_value() == renderer.selection().capabilities.gpu_pass_timing,
            "Product baseline lost a supported timing sample");
    return result;
}

inline void number(std::optional<double> value) {
    if (value) {
        require(std::isfinite(*value) && *value >= 0., "Invalid product baseline time");
        std::cout << *value;
    } else std::cout << "null";
}

// Reference comparisons in the workloads use actual pixels. The fingerprint
// also identifies the expected restored pixel stream between independent rounds.
inline std::string imageFingerprint(const sdk::OffscreenImage& image) {
    std::uint64_t hash = 14695981039346656037ULL;
    for (const auto byte : std::as_bytes(std::span(image.pixels))) {
        hash ^= std::to_integer<unsigned char>(byte);
        hash *= 1099511628211ULL;
    }
    std::ostringstream out;
    out << std::hex << std::setfill('0') << std::setw(16) << hash;
    return out.str();
}

inline void header(std::string_view app, std::string_view cpu_scope, HWND hwnd, sdk::Renderer& renderer,
                   bool validation, unsigned warmup, unsigned cycles, std::string_view reference, bool composition_reuse, bool upload_reuse, bool command_reuse,
                   bool batch_glyphs, bool geometry_reuse, bool layout_reuse,
                   std::string_view alternate = {}, bool gui_handles_sampled = false) {
    RECT extent{};
    require(GetClientRect(hwnd, &extent) && extent.right > 0 && extent.bottom > 0, "Read baseline client extent");
    const auto& selection = renderer.selection();
    std::cout.imbue(std::locale::classic());
    std::cout << std::fixed << std::setprecision(9)
        << "{\"product_baseline\":\"header\",\"app\":" << std::quoted(app) << ",\"cpu_scope\":" << std::quoted(cpu_scope)
        << ",\"gpu_scope\":\"ui_composition_pass\",\"adapter\":" << std::quoted(selection.adapter->name)
        << ",\"adapter_id\":" << selection.adapter->id.value << ",\"sdk_fingerprint\":" << std::quoted(selection.sdk_fingerprint)
        << ",\"validation\":" << std::boolalpha << validation << ",\"gpu_supported\":" << selection.capabilities.gpu_pass_timing
        << ",\"width\":" << extent.right << ",\"height\":" << extent.bottom << ",\"dpi\":" << GetDpiForWindow(hwnd)
        << ",\"warmup\":" << warmup << ",\"cycles\":" << cycles
        << ",\"composition_reuse\":" << composition_reuse
        << ",\"upload_reuse\":" << upload_reuse << ",\"command_reuse\":" << command_reuse
        << ",\"batch_glyphs\":" << batch_glyphs << ",\"geometry_reuse\":" << geometry_reuse << ",\"layout_reuse\":" << layout_reuse;
    if (gui_handles_sampled) std::cout << ",\"gui_handles_sampled\":true";
    std::cout << ",\"reference_hashes\":[" << std::quoted(reference);
    if (!alternate.empty()) std::cout << ',' << std::quoted(alternate);
    std::cout << "]}\n";
}

inline void writeFrame(std::uint64_t index, unsigned cycle, std::string_view workload, const Frame& value) {
    const auto& r = value.receipt;
    require(r.statistics.submissions == 1 && r.statistics.readback_bytes == 0, "Profiled frame was not a native present");
    std::cout << "{\"product_baseline\":\"frame\",\"index\":" << index << ",\"cycle\":" << cycle
        << ",\"workload\":" << std::quoted(workload) << ",\"cpu_frame_ms\":";
    number(value.cpu_ms); std::cout << ",\"completion_wait_ms\":"; number(value.completion_wait_ms);
    std::cout << ",\"update_ms\":"; number(value.update_ms);
    std::cout << ",\"layout_ms\":"; number(value.layout_ms);
    std::cout << ",\"display_list_ms\":"; number(value.list_ms);
    std::cout << ",\"prepare_ms\":"; number(r.display_prepare_cpu_ms);
    std::cout << ",\"upload_ms\":"; number(r.upload_cpu_ms);
    std::cout << ",\"record_ms\":"; number(r.record_cpu_ms);
    std::cout << ",\"submit_ms\":"; number(r.submit_cpu_ms);
    std::cout << ",\"present_call_ms\":"; number(r.present_call_cpu_ms);
    std::cout << ",\"gpu_pass_ms\":"; number(value.gpu_ms);
    std::cout << ",\"draw_calls\":" << r.statistics.draw_calls << ",\"scissor_calls\":" << r.statistics.scissor_calls
        << ",\"geometry_upload_bytes\":" << r.statistics.geometry_upload_bytes
        << ",\"texture_upload_bytes\":" << r.statistics.texture_upload_bytes
        << ",\"submissions\":" << r.statistics.submissions
        << ",\"composition_targets_created\":" << r.statistics.composition_targets_created
        << ",\"composition_targets_reused\":" << r.statistics.composition_targets_reused
        << ",\"upload_buffers_created\":" << r.statistics.upload_buffers_created
        << ",\"upload_buffers_reused\":" << r.statistics.upload_buffers_reused
        << ",\"command_lists_created\":" << r.statistics.command_lists_created
        << ",\"command_lists_reused\":" << r.statistics.command_lists_reused
        << ",\"clipped_glyph_quads\":" << r.statistics.clipped_glyph_quads
        << ",\"prepared_geometry_reused\":" << r.statistics.prepared_geometry_reused
        << ",\"layout_cache_hit\":" << value.layout_cache_hit << "}\n";
}

inline std::uint64_t ticks(FILETIME v) { return (std::uint64_t{v.dwHighDateTime} << 32) | v.dwLowDateTime; }
struct Memory {
    std::uint64_t private_bytes{}, working_bytes{}, cpu_ticks{};
    sdk::RendererResourceStatistics gpu;
    std::uint32_t retained_layout_entries{};
};
inline Memory memory(sdk::Renderer& renderer, std::uint32_t layout_entries = 0) {
    Memory result;
    result.gpu = must(renderer.resourceStatistics());
    result.retained_layout_entries = layout_entries;
    require(result.gpu.pending_frames == 0 && result.gpu.native_pending_submissions == 0, "Product baseline checkpoint is not drained");
    PROCESS_MEMORY_COUNTERS_EX counts{}; counts.cb = sizeof(counts);
    require(GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&counts), sizeof(counts)) != 0,
            "Read product baseline memory");
    result.private_bytes = counts.PrivateUsage; result.working_bytes = counts.WorkingSetSize;
    FILETIME creation{}, exit{}, kernel{}, user{};
    require(GetProcessTimes(GetCurrentProcess(), &creation, &exit, &kernel, &user), "Read product CPU time");
    result.cpu_ticks = ticks(kernel) + ticks(user);
    return result;
}
struct GuiHandles { DWORD gdi{}, user{}; };

inline void checkpoint(unsigned cycle, std::uint64_t frames, std::uint64_t pixels, double cycle_ms, const Memory& m,
                       std::optional<GuiHandles> handles = std::nullopt) {
    std::cout << "{\"product_baseline\":\"checkpoint\",\"cycle\":" << cycle << ",\"frames\":" << frames
        << ",\"compared_pixels\":" << pixels << ",\"cycle_wall_ms\":"; number(cycle_ms);
    std::cout << ",\"private_bytes\":" << m.private_bytes << ",\"working_set_bytes\":" << m.working_bytes
        << ",\"process_cpu_ticks\":" << m.cpu_ticks << ",\"native_resources\":" << m.gpu.native_resources
        << ",\"native_resource_bytes\":" << m.gpu.native_resource_bytes << ",\"generation\":" << m.gpu.device_generation
        << ",\"native_pending\":" << m.gpu.native_pending_submissions << ",\"logical_pending\":" << m.gpu.pending_frames
        << ",\"retained_upload_buffers\":" << m.gpu.retained_upload_buffers << ",\"retained_upload_bytes\":" << m.gpu.retained_upload_bytes
        << ",\"total_upload_created\":" << m.gpu.upload_buffers_created << ",\"total_upload_reused\":" << m.gpu.upload_buffers_reused
        << ",\"retained_command_lists\":" << m.gpu.retained_command_lists
        << ",\"total_command_created\":" << m.gpu.command_lists_created << ",\"total_command_reused\":" << m.gpu.command_lists_reused
        << ",\"retained_geometry_entries\":" << m.gpu.retained_geometry_entries << ",\"retained_geometry_bytes\":" << m.gpu.retained_geometry_bytes
        << ",\"retained_layout_entries\":" << m.retained_layout_entries;
    if (handles) std::cout << ",\"gdi_handles\":" << handles->gdi << ",\"user_handles\":" << handles->user;
    std::cout << "}\n";
}
inline void complete(std::uint64_t frames, std::uint64_t pixels) {
    std::cout << "{\"product_baseline\":\"complete\",\"frames\":" << frames << ",\"compared_pixels\":" << pixels
        << ",\"correctness\":true,\"close\":true}\n" << std::flush;
}

} // namespace graphics_ui::example::baseline

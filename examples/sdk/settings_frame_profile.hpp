#pragma once

#include "settings_inspector.hpp"

#include <graphics-ui/sdk/renderer.hpp>

#include <iomanip>

namespace graphics_ui::example::win32 {

enum class FrameProfileMode { off, cpu, gpu };

struct SettingsFrameProfile {
    std::uint64_t frame;
    SettingsFrameTiming settings;
    sdk::ProfiledPresentReceipt presentation;
};

struct SettingsGpuSample {
    std::uint64_t frame;
    double pass_ms;
};

inline std::string frameProfileReport(const std::optional<SettingsFrameProfile>& profile,
                                      const std::optional<SettingsGpuSample>& gpu,
                                      std::optional<std::uint64_t> pending, bool gpu_supported) {
    if (!profile) return "Waiting for a Settings frame.\n";
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << std::fixed << std::setprecision(3);
    const auto& cpu = profile->settings;
    const auto& render = profile->presentation;
    out << "CPU frame " << profile->frame << '\n' << "Update " << cpu.update_cpu_ms << " ms\n";
    if (cpu.layout_cpu_ms) out << "Layout " << *cpu.layout_cpu_ms << " ms\n";
    else out << "Layout reused\n";
    out << "Display list " << cpu.display_list_cpu_ms << " ms\n"
        << "Render preparation " << render.display_prepare_cpu_ms << " ms\n"
        << "Upload staging " << render.upload_cpu_ms << " ms\n"
        << "Command recording " << render.record_cpu_ms << " ms\n"
        << "Queue submit " << render.submit_cpu_ms << " ms\n"
        << "Present call " << render.present_call_cpu_ms << " ms\n\n";
    if (gpu) out << "GPU render pass " << gpu->pass_ms << " ms (frame " << gpu->frame << ")\n";
    if (pending) out << "GPU timing pending (frame " << *pending << ")\n";
    if (!gpu_supported) out << "GPU timestamps unavailable on this adapter\n";
    out << "Geometry upload " << render.statistics.geometry_upload_bytes << " B\n"
        << "Texture upload " << render.statistics.texture_upload_bytes << " B\n"
        << "Draws " << render.statistics.draw_calls << "  Submissions " << render.statistics.submissions << '\n';
    return std::move(out).str();
}

} // namespace graphics_ui::example::win32

#pragma once

#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <algorithm>
#include <cstdint>
#include <iomanip>
#include <optional>
#include <string>
#include <vector>

namespace r4 {
inline constexpr int frame_height = 900;
inline constexpr char canvas_color[] = "#111827";
inline constexpr char card_color[] = "#202737";

struct RendererWork {
    std::string status = "software-renderer";
    std::uint64_t draw_calls = 0;
    std::uint64_t submitted_indices = 0;
    std::uint64_t texture_upload_calls = 0;
    std::uint64_t texture_upload_bytes = 0;

    void write(std::ostream& out) const {
        out << "{\"status\":" << std::quoted(status);
        if (status == "measured")
            out << ",\"draw_calls\":" << draw_calls << ",\"submitted_indices\":" << submitted_indices
                << ",\"texture_upload_calls\":" << texture_upload_calls
                << ",\"texture_upload_bytes\":" << texture_upload_bytes;
        else
            out << ",\"draw_calls\":null,\"submitted_indices\":null,"
                   "\"texture_upload_calls\":null,\"texture_upload_bytes\":null";
        out << '}';
    }
};

inline thread_local RendererWork renderer_work_counters{"measured"};
inline thread_local bool renderer_work_enabled = true;

struct GpuTiming {
    std::string status = "software-renderer";
    int counter_bits = 0;
    std::optional<std::uint64_t> elapsed_ns;
    std::string vendor, renderer, version;

    void write(std::ostream& out) const {
        out << "{\"status\":" << std::quoted(status) << ",\"counter_bits\":" << counter_bits
            << ",\"gl_vendor\":" << std::quoted(vendor) << ",\"gl_renderer\":" << std::quoted(renderer)
            << ",\"gl_version\":" << std::quoted(version) << ",\"elapsed_ns\":";
        if (elapsed_ns)
            out << *elapsed_ns << ",\"elapsed_ms\":" << static_cast<double>(*elapsed_ns) / 1000000.0;
        else
            out << "null,\"elapsed_ms\":null";
        out << '}';
    }
};

struct RgbFrame {
    int width;
    std::vector<unsigned char> pixels;
    GpuTiming gpu_timing;
    RendererWork renderer_work;
};

inline RgbFrame copy_rgb_frame(int width, const unsigned char* pixels, std::size_t stride) {
    const auto row_bytes = static_cast<std::size_t>(width) * 3;
    RgbFrame frame{width, std::vector<unsigned char>(row_bytes * frame_height)};
    for (int row = 0; row < frame_height; ++row)
        std::copy_n(pixels + row * stride, row_bytes, frame.pixels.data() + row * row_bytes);
    return frame;
}

inline void write_rgb_frame(const std::filesystem::path& path, const RgbFrame& frame) {
    std::ofstream out(path, std::ios::binary);
    out << "P6\n" << frame.width << ' ' << frame_height << "\n255\n";
    out.write(reinterpret_cast<const char*>(frame.pixels.data()),
              static_cast<std::streamsize>(frame.pixels.size()));
    if (!out)
        throw std::runtime_error("R4 frame write failed");
}
}

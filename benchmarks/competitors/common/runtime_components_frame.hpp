#pragma once

#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <algorithm>
#include <vector>

namespace r4 {
inline constexpr int frame_height = 900;
inline constexpr char canvas_color[] = "#111827";
inline constexpr char card_color[] = "#202737";

struct RgbFrame {
    int width;
    std::vector<unsigned char> pixels;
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

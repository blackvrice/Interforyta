#pragma once

#include <filesystem>
#include <fstream>
#include <stdexcept>

namespace r4 {
inline constexpr int frame_height = 900;
inline constexpr char canvas_color[] = "#111827";
inline constexpr char card_color[] = "#202737";

inline void write_rgb_frame(const std::filesystem::path& path, int width, int height,
                            const unsigned char* pixels, std::size_t stride) {
    std::ofstream out(path, std::ios::binary);
    out << "P6\n" << width << ' ' << height << "\n255\n";
    for (int row = 0; row < height; ++row)
        out.write(reinterpret_cast<const char*>(pixels + row * stride), width * 3);
    if (!out)
        throw std::runtime_error("R4 frame write failed");
}
}

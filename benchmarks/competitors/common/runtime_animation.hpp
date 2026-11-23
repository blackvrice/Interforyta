#pragma once

#include "runtime_components_frame.hpp"
#include "runtime_components_phases.hpp"

#include <array>
#include <cstdlib>
#include <iostream>
#include <string_view>
#include <thread>
#include <utility>

namespace r4::animation {
inline constexpr int width = 480, view_left = 16, view_top = 16, view_width = 320, view_height = 400;
inline constexpr int row_height = 40, page_rows = 11, marker_y = 450, marker_size = 24;
inline constexpr std::int64_t period_ns = 16'666'667;
using Color = std::array<int, 3>;
inline constexpr Color background{17, 24, 39};

struct State {
    int scroll, x, alpha;
    int first_row() const { return scroll / row_height; }
    int inset() const { return scroll % row_height; }
};

inline State state_for(int count, int frame) {
    const int phase = frame % 120;
    const int travel = std::min(phase, 120 - phase);
    return {count / 2 * row_height + 4 * travel, 24 + 2 * travel, 64 + 2 * travel};
}

inline Color row_color(int id) {
    return {64 + id % 96, 64 + id / 96 % 96, 64 + id / (96 * 96)};
}

inline int row_id(const Color& color) {
    return (color[0] - 64) + 96 * (color[1] - 64) + 96 * 96 * (color[2] - 64);
}

inline Color marker_color(int opacity) {
    Color rgb{};
    for (std::size_t i = 0; i < rgb.size(); ++i)
        rgb[i] = (255 * opacity + background[i] * (255 - opacity) + 127) / 255;
    return rgb;
}

struct Proof {
    int first, last, x;
    Color marker;
};

inline Proof inspect(const RgbFrame& frame, State state) {
    if (frame.width != width || frame.pixels.size() != width * frame_height * 3)
        throw std::runtime_error("ANIM RGB frame size differs");
    const auto pixel = [&](int x, int y) -> Color {
        const auto at = (static_cast<std::size_t>(y) * width + x) * 3;
        return {frame.pixels[at], frame.pixels[at + 1], frame.pixels[at + 2]};
    };
    const int sample_x = view_left + 2;
    for (int y = 0; y < view_height; ++y) {
        const int expected = (state.scroll + y) / row_height;
        const auto actual = pixel(sample_x, view_top + y);
        if (actual != row_color(expected))
            throw std::runtime_error("ANIM scroll row differs at viewport y=" + std::to_string(y) +
                                     " RGB=" + std::to_string(actual[0]) + "," + std::to_string(actual[1]) +
                                     "," + std::to_string(actual[2]) + " expected row=" + std::to_string(expected));
    }
    if (pixel(sample_x, view_top - 1) != background || pixel(sample_x, view_top + view_height) != background ||
        pixel(view_left - 1, view_top) != background || pixel(view_left + view_width, view_top) != background)
        throw std::runtime_error("ANIM viewport clip differs");
    const int middle_y = marker_y + marker_size / 2;
    int painted_x = 0;
    while (painted_x < width && pixel(painted_x, middle_y) == background)
        ++painted_x;
    if (painted_x != state.x || pixel(state.x + marker_size, middle_y) != background ||
        pixel(state.x, marker_y - 1) != background || pixel(state.x, marker_y + marker_size) != background)
        throw std::runtime_error("ANIM marker translation differs");
    const auto expected = marker_color(state.alpha);
    for (const int x : {state.x, state.x + marker_size / 2, state.x + marker_size - 1}) {
        const auto actual = pixel(x, middle_y);
        for (std::size_t i = 0; i < actual.size(); ++i)
            if (std::abs(actual[i] - expected[i]) > 2)
                throw std::runtime_error("ANIM marker opacity differs: actual=" + std::to_string(actual[i]) +
                                         ", expected=" + std::to_string(expected[i]));
    }
    return {row_id(pixel(sample_x, view_top)), row_id(pixel(sample_x, view_top + view_height - 1)),
            painted_x, pixel(painted_x, middle_y)};
}

inline bool requested(int argc, char** argv) {
    return argc > 1 && std::string_view(argv[1]) == "--offscreen-animation";
}

struct Sample {
    std::int64_t start, applied, rgb, verified;
    Proof proof;
};

template<class Adapter, class... Setup>
int run(int argc, char** argv, Setup&&... setup) {
    int count = 0, warmup = 0, measured = 0;
    bool pilot = false;
    std::vector<Sample> samples;
    bool complete = false;
    try {
        if ((argc != 4 && argc != 5) ||
            (std::string_view(argv[3]) != "10000" && std::string_view(argv[3]) != "100000") ||
            (argc == 5 && std::string_view(argv[4]) != "--pilot"))
            throw std::runtime_error("Usage: --offscreen-animation new-directory <10000|100000> [--pilot]");
        count = std::stoi(argv[3]);
        pilot = argc == 5;
        warmup = pilot ? 12 : 120;
        measured = pilot ? 60 : 600;
        const std::filesystem::path output(argv[2]);
        if (!std::filesystem::create_directory(output))
            throw std::runtime_error("ANIM capture directory must be new");
        Adapter adapter(std::forward<Setup>(setup)...);
        samples.reserve(warmup + measured);
        std::array<std::optional<RgbFrame>, 2> captures;
        const auto epoch = PhaseClock::now();
        for (int frame_index = 0; frame_index < warmup + measured; ++frame_index) {
            const auto due = epoch + std::chrono::nanoseconds{frame_index * period_ns};
            std::this_thread::sleep_until(due);
            const auto start = PhaseClock::now();
            const auto state = state_for(count, frame_index);
            adapter.animate(state);
            const auto applied = PhaseClock::now();
            auto frame = adapter.render_frame(width);
            const auto rgb = PhaseClock::now();
            Proof proof;
            try {
                proof = inspect(frame, state);
            } catch (...) {
                write_rgb_frame(output / "failure.ppm", frame);
                throw;
            }
            const auto verified = PhaseClock::now();
            samples.push_back({phase_ns(epoch, start), phase_ns(epoch, applied),
                               phase_ns(epoch, rgb), phase_ns(epoch, verified), proof});
            if (frame_index == warmup)
                captures[0].emplace(std::move(frame));
            if (frame_index == warmup + measured / 2)
                captures[1].emplace(std::move(frame));
        }
        write_rgb_frame(output / "start.ppm", *captures[0]);
        write_rgb_frame(output / "mid.ppm", *captures[1]);
        complete = true;
    } catch (const std::exception& error) {
        std::cerr << "ANIM " << Adapter::framework << " frame " << samples.size() << ": " << error.what() << '\n';
    }
    std::cout << "{\"case_id\":\"anim-offscreen-scroll-motion-v1\",\"schema_version\":1,"
              << "\"framework\":" << std::quoted(Adapter::framework) << ",\"render_backend\":"
              << std::quoted(Adapter::capture_backend) << ",\"complete\":" << (complete ? "true" : "false")
              << ",\"pilot\":" << (pilot ? "true" : "false") << ",\"logical_rows\":" << count
              << ",\"bounded_rows\":" << page_rows << ",\"period_ns\":" << period_ns
              << ",\"warmup_frames\":" << warmup << ",\"measured_frames\":" << measured
              << ",\"window_presented\":false,\"vsync\":null,\"gpu_ms\":null,\"display_ms\":null,\"samples\":[";
    for (std::size_t i = 0; i < samples.size(); ++i) {
        const auto& [start, applied, rgb, verified, proof] = samples[i];
        const auto [first, last, x, marker] = proof;
        std::cout << (i ? "," : "") << "{\"frame\":" << i << ",\"due_ns\":" << i * period_ns
                  << ",\"started_ns\":" << start << ",\"applied_ns\":" << applied << ",\"rgb_ns\":" << rgb
                  << ",\"verified_ns\":" << verified << ",\"first_row\":" << first << ",\"last_row\":" << last
                  << ",\"marker_x\":" << x << ",\"marker_rgb\":[" << marker[0] << ',' << marker[1] << ',' << marker[2] << "]}";
    }
    std::cout << "]}\n";
    return complete ? 0 : 1;
}
}

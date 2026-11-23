#pragma once

#include "recording.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <iostream>
#include <optional>

namespace nested_editor {
namespace pc = graphics_ui::prototype_contract;
inline constexpr auto camera_button = "editor.select-camera";
inline constexpr auto scene_button = "editor.select-scene";

enum Revision : std::size_t { base, definition, style, combined, invalid, repaired };

struct Call {
    std::string name;
    int line;
};
struct Diagnostic {
    std::string code;
    int line;
    std::vector<Call> calls;
    std::string message;
};

inline void ensure(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

template<class View>
void run_selection_samples(View live) {
    using Clock = std::chrono::steady_clock;
    constexpr int warmup = 64;
    constexpr int sample_count = 256;
    std::array<std::int64_t, sample_count> durations{};
    std::array<pc::Frame, 2> checkpoints;
    live.prepare(0, "initial");
    for (int index = 0; index < warmup + sample_count; ++index) {
        const bool camera = index % 2 == 0;
        const auto* button = camera ? camera_button : scene_button;
        const auto* event = camera ? "select_camera" : "select_scene";
        const auto* selected = camera ? "Camera" : "Scene";
        const auto start = Clock::now();
        ensure(live.handle(button).send(), "Runtime command was not accepted");
        live.prepare(index + 1, event);
        const auto elapsed = std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - start).count();

        auto frame = live.record_prepared();
        for (const std::string_view row : {"editor.scene.selection", "editor.preview.selection"}) {
            const auto node = std::find_if(frame.nodes.begin(), frame.nodes.end(), [&](const auto& item) {
                return item.id == row;
            });
            ensure(node != frame.nodes.end() && node->value == pc::Value{std::string(selected)},
                   "Runtime update did not reach both selection bindings");
        }
        if (index >= warmup) {
            const auto sample = static_cast<std::size_t>(index - warmup);
            durations[sample] = elapsed;
            if (sample < checkpoints.size()) checkpoints[sample] = std::move(frame);
        }
    }
    std::cout << "{\"warmup_updates\":" << warmup << ",\"samples_ns\":";
    pc::detail::array(std::cout, durations, [](auto value) { std::cout << value; });
    std::cout << ",\"checkpoints\":";
    pc::detail::array(std::cout, checkpoints, [](const auto& frame) { pc::detail::frame(std::cout, frame); });
    std::cout << "}\n";
}

template<class Error, class View, class MakeSession, class Describe>
void run_preview(View live, MakeSession make, Describe describe) {
    using Clock = std::chrono::steady_clock;
    const auto elapsed = [](Clock::time_point start) {
        return std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - start).count();
    };
    std::vector<pc::Frame> frames{live.frame(0, "initial")};
    ensure(live.handle(camera_button).send(), "Camera command was not accepted");
    frames.push_back(live.frame(1, "select_camera"));

    std::map<std::string, std::int64_t> stage_ns;
    int retired_handles = 0;
    const auto publish = [&](Revision revision, const char* event) {
        const auto start = Clock::now();
        auto candidate = make(revision, live);
        auto frame = candidate.frame(static_cast<int>(frames.size()), event);
        const auto& previous = frames.back().nodes;
        ensure(std::equal(previous.begin(), previous.end(), frame.nodes.begin(), frame.nodes.end(),
                          [](const auto& left, const auto& right) { return left.id == right.id && left.role == right.role; }),
               "Edit changed Stable IDs or roles");
        auto retired = live.handle(scene_button);
        frames.push_back(std::move(frame));
        live = std::move(candidate);
        stage_ns.emplace(event, elapsed(start));
        ensure(!retired.send(), "Retired preview accepted input");
        ++retired_handles;
    };
    publish(definition, "definition");
    publish(style, "style");
    publish(combined, "combined");

    const auto retained_handle = live.handle(scene_button);
    std::optional<Diagnostic> error;
    const auto reject_start = Clock::now();
    try {
        publish(invalid, "invalid");
    } catch (const Error& diagnostic) {
        stage_ns.emplace("invalid", elapsed(reject_start));
        error = describe(diagnostic);
    }
    ensure(error.has_value(), "Invalid shared style was accepted");
    const auto retained_frame = live.record_prepared();
    ensure(retained_handle.send(), "Retained preview stopped accepting input");
    frames.push_back(live.frame(5, "select_scene"));
    publish(repaired, "recovered");

    std::cout << "{\"frames\":";
    pc::detail::array(std::cout, frames, [](const auto& frame) { pc::detail::frame(std::cout, frame); });
    std::cout << ",\"rejection\":{\"code\":";
    pc::detail::string(std::cout, error->code);
    std::cout << ",\"line\":" << error->line << ",\"calls\":";
    pc::detail::array(std::cout, error->calls, [](const auto& call) {
        std::cout << "{\"name\":";
        pc::detail::string(std::cout, call.name);
        std::cout << ",\"line\":" << call.line << '}';
    });
    std::cout << ",\"message\":";
    pc::detail::string(std::cout, error->message);
    std::cout << "},\"retained\":";
    pc::detail::frame(std::cout, retained_frame);
    std::cout << ",\"retired_handles_rejected\":" << retired_handles << ",\"stage_ns\":{";
    bool first = true;
    for (const auto& [stage, duration] : stage_ns) {
        if (!first) std::cout << ',';
        first = false;
        pc::detail::string(std::cout, stage);
        std::cout << ':' << duration;
    }
    std::cout << "}}\n";
}
}

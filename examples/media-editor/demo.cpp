#include "project.hpp"

#include <chrono>
#include <iostream>
#include <limits>
#include <numeric>

using namespace graphics_ui::example;
using namespace graphics_ui::example::media_editor;

namespace {
void verifyProject() {
    auto project = makeProject();
    auto work = makeWorkspace();
    require(work.frame.tabs.size() == 6 && work.frame.groups.size() == 4 && work.frame.focused == timeline_pane,
            "Media workspace did not open the expected Dock layout");
    work.dock(effects_pane, inspector_pane, DockSide::tab_before);
    const auto saved = work.save();
    auto loaded = makeWorkspace();
    checked(loaded.restore(saved), "restore the Media Editor workspace");
    require(loaded.save() == saved && loaded.frame.focused == effects_pane, "Media workspace focus did not round trip");

    require(!project.insert(0, 0, 100, 15) && !project.insert(3, 0, 100, 15) &&
            !project.insert(1, 0, 100, 15, std::numeric_limits<Frame>::max()) &&
            !project.insert(1, 0, std::numeric_limits<Frame>::min(), 15), "Invalid asset, lane or frame accepted");
    const auto first = *project.find(1);
    const auto next = project.insert(1, 0, first.end(), 25);
    require(next == ClipId{5} && project.at(0, first.end())->id == *next &&
            !project.at(0, first.start - 1), "Adjacent clips do not have half-open boundaries");
    require(project.visible(0, first.start + 5, first.end()) == std::vector{first} && project.visible(0, 300, 400).empty(),
            "Range query missed the overlapping predecessor or crossed the end boundary");

    const std::array pair{first.id, *next};
    require(project.move(pair, 78) && project.find(1)->start == first.end() && project.find(5)->start == 168,
            "Group move failed to reuse the old occupied keys");
    const auto moved_one = project.find(1), moved_two = project.find(5);
    require(!project.move(pair, 0, 1) && !project.move(pair, 0, 2) &&
            !project.move(std::array<ClipId, 2>{1, 99}, 8) && !project.move(std::array<ClipId, 2>{1, 1}, 8) &&
            !project.move(pair, std::numeric_limits<Frame>::max()), "Invalid group edit mutated a lane");
    require(project.find(1) == moved_one && project.find(5) == moved_two && project.size() == 5,
            "Rejecting group movement changed existing clips");
    require(project.move(std::array<ClipId, 1>{1}, -70, 1) && project.find(1)->track == 1 && !project.at(0, 95),
            "Cross-track move did not transfer both indices");
    require(project.trim(1, 27, 95) && project.find(1) == Clip{1, 1, 1, 27, 68, 27}, "Trim did not adjust the source offset");
    require(!project.trim(1, 0, 151) && !project.trim(1, 27, 600) && !project.trim(1, 95, 95) && !project.trim(1, -1, 108) &&
            project.find(1) == Clip{1, 1, 1, 27, 68, 27}, "Trim failed to preserve the last valid state");
    const auto boundary = project.insert(1, 0, project_limit - 1, 1, 509);
    require(boundary && project.at(0, project_limit - 1)->id == boundary && !project.at(0, project_limit) &&
            !project.trim(*boundary, project_limit - 1, project_limit + 1), "Project or asset end was treated as inclusive");

    require(project.setEffect(1, Effect::monochrome) && !project.setEffect(3, Effect::warm) &&
            project.find(1)->effect == Effect::monochrome, "Effect was not confined to video clips");
    require(project.audioLevel(2, 59) == 72 && project.audioLevel(3, 59) == 48 && project.audioLevel(2, 180) == 0,
            "Mixer level did not follow the current audio clips");
    require(project.setAudio(2, 25, false, true) && project.audioLevel(2, 59) == 18 && !project.audioLevel(3, 59) &&
            project.setAudio(2, 25, true, true) && !project.audioLevel(2, 59) && !project.setAudio(2, 101, false, false) &&
            !project.setAudio(0, 25, false, false), "Audio gain, mute, solo or validation differs");
    require(!project.erase(std::array<ClipId, 2>{5, 98}) && project.find(5) &&
            project.erase(std::array<ClipId, 2>{5, 1}) && !project.find(5) && !project.at(1, 30),
            "Deletion did not update both indices transactionally");
    require(project.insert(1, 1, 27, 60) == ClipId{7}, "A deleted clip ID was reused");
}

using Clock = std::chrono::steady_clock;
auto elapsed(Clock::time_point start) {
    return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
}

void verifyWorkload() {
    constexpr std::size_t track_count = 8, clips_per_track = 12'500, trimmed = 4'096, erased = 2'048, views = 2'048;
    constexpr Frame stride = 64;
    Timeline project({{L"Source", Kind::video, 300}}, std::vector<Track>(track_count, {L"Video", Kind::video}));
    auto start = Clock::now();
    for (std::size_t track = 0; track < track_count; ++track) {
        for (std::size_t index = 0; index < clips_per_track; ++index)
            require(project.insert(1, track, static_cast<Frame>(index) * stride, 24, 12).has_value(), "Could not seed a large lane");
    }
    const auto insert_ms = elapsed(start);
    require(project.size() == track_count * clips_per_track, "Large project has a wrong clip count");

    std::vector<ClipId> batch(clips_per_track);
    std::iota(batch.begin(), batch.end(), ClipId{1});
    start = Clock::now();
    require(project.move(batch, stride), "Large group move overlapping old keys failed");
    const auto move_ms = elapsed(start);
    start = Clock::now();
    for (std::size_t index = 0; index < trimmed; ++index) {
        const auto clip_start = static_cast<Frame>(index + 1) * stride;
        require(project.trim(batch[index], clip_start + 3, clip_start + 21), "Large trim sequence failed");
    }
    const auto trim_ms = elapsed(start);
    start = Clock::now();
    require(project.erase(std::span(batch).first(erased)), "Large group deletion failed");
    const auto erase_ms = elapsed(start);
    require(project.size() == track_count * clips_per_track - erased && !project.find(batch[erased - 1]) && project.find(batch[erased]),
            "Large group deletion lost or retained incorrect IDs");

    // Derive an independent reference from the workload indices and scan it for each window.
    std::vector<std::vector<Clip>> reference(track_count);
    for (std::size_t track = 0; track < track_count; ++track) {
        for (std::size_t index = 0; index < clips_per_track; ++index) {
            if (track == 0 && index < erased) continue;
            const auto id = static_cast<ClipId>(track * clips_per_track + index + 1);
            const auto shifted = track == 0 ? stride : Frame{0};
            const bool shortened = track == 0 && index < trimmed;
            const auto first_frame = static_cast<Frame>(index) * stride + shifted + (shortened ? 3 : 0);
            reference[track].push_back({id, 1, track, first_frame, shortened ? 18 : 24, shortened ? 15 : 12});
        }
        require(project.visible(track, 0, project_limit) == reference[track], "Large lane differs from its full reference");
    }

    std::vector<std::vector<Clip>> frames;
    frames.reserve(views);
    start = Clock::now();
    for (std::size_t index = 0; index < views; ++index) {
        const auto track = index % track_count;
        const auto first_frame = static_cast<Frame>((index * 2879) % (clips_per_track * stride));
        frames.push_back(project.visible(track, first_frame, first_frame + 601));
    }
    const auto query_ms = elapsed(start);
    std::size_t max_visible{};
    for (std::size_t index = 0; index < frames.size(); ++index) {
        const auto track = index % track_count;
        const auto first_frame = static_cast<Frame>((index * 2879) % (clips_per_track * stride));
        std::vector<Clip> expected;
        for (const auto& clip : reference[track]) {
            if (clip.start < first_frame + 601 && clip.end() > first_frame) expected.push_back(clip);
        }
        require(frames[index] == expected, "Virtual timeline returned an incorrect visible window");
        max_visible = std::max(max_visible, frames[index].size());
    }

    std::cout << "{\"media_editor_demo\":\"passed\",\"tracks\":" << track_count << ",\"inserted\":" << track_count * clips_per_track
              << ",\"moved_in_one_edit\":" << batch.size() << ",\"trimmed\":" << trimmed << ",\"erased\":" << erased
              << ",\"query_windows\":" << views << ",\"max_visible\":" << max_visible << ",\"insert_ms\":" << insert_ms
              << ",\"move_ms\":" << move_ms << ",\"trim_ms\":" << trim_ms << ",\"erase_ms\":" << erase_ms
              << ",\"query_ms\":" << query_ms << ",\"cpu_clock\":\"steady_clock\",\"reference_matches\":true}\n";
}
} // namespace

int main() try {
    verifyProject();
    verifyWorkload();
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}

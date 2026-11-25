#include <graphics-ui/core/animation.hpp>

#include "example.hpp"

#include <algorithm>
#include <array>
#include <iostream>

namespace {
using namespace graphics_ui::example;
using namespace std::chrono_literals;
using Clock = std::chrono::steady_clock;

struct Scene {
    Scene() {
        auto tree = checked(ComponentTree::create(), "create visual scene");
        const std::array<ComponentSpec, 2> components{{{std::nullopt, 1, 0}, {0, 2, 1}}};
        checked(tree->commit(components), "mount visual scene");
        const auto snapshot = checked(tree->snapshot(), "snapshot visual scene");
        root = snapshot.components[0].handle;
        card = snapshot.components[1].handle;
        const std::array layout{box(root, LayoutKind::column, 120, 72), box(card, LayoutKind::leaf, 60, 44)};
        frame = checked(arrangeLayout(checked(measureLayout(snapshot, layout), "measure visual scene")), "arrange visual scene");
    }

    void draw(VisualState visual) {
        const std::array<DrawCommand, 1> background{FillRect{{0, 0, 120, 72}, {22, 29, 45}}};
        const std::array<DrawCommand, 3> card_draws{
            DropShadow{{6, 8, 48, 27}, {8, 10, 25, 170}, 6},
            LinearGradient{{6, 5, 48, 27}, {41, 113, 189}, {97, 67, 180}, GradientAxis::vertical},
            DrawText{{12, 11, 34, 15}, 1, 11, "Preview", {245, 248, 254}},
        };
        const std::array nodes{RenderNode{root, false, background}, RenderNode{card, true, card_draws, visual}};
        const auto list = checked(buildDisplayList(frame, nodes), "record visual scene");
        checked(renderer.replay(list), "replay visual scene");
        require(renderer.recording()->draws().size() == 4, "Visual scene lost a paint operation");
    }

    ComponentHandle root, card;
    LayoutFrame frame;
    MockRenderer renderer;
};

void run() {
    constexpr std::size_t frames = 240;
    constexpr VisualState endpoint{{{18, 10}, 1.25}, 0.6};
    Scene scene;
    VisualAnimation track;
    scene.draw(track.value());
    require(checked(track.play(endpoint, 240ms, AnimationEasing::smoothstep), "play").needs_tick, "Play did not schedule");

    std::array<Clock::duration, frames> frame_times{};
    std::size_t rebuilt{};
    for (std::size_t index = 0; index < frames; ++index) {
        const auto start = Clock::now();
        const auto state = checked(track.advance((index + 1) * 1ms), "sample");
        if (state.changed) {
            scene.draw(track.value());
            ++rebuilt;
        }
        require(state.needs_tick == (index + 1 < frames), "Completion left the clock active");
        frame_times[index] = Clock::now() - start;
    }
    require(rebuilt == frames && track.value() == endpoint, "Animation failed to publish the final pose");
    const auto end = scene.renderer.recording()->draws();
    const std::vector<RecordedDraw> reference(end.begin(), end.end());
    const auto& gradient = std::get<LinearGradient>(reference[2].command);
    require(gradient.bounds == LayoutRect{25.5, 16.25, 60, 33.75} && gradient.start.alpha == 153,
            "The completed frame did not apply the sampled pose");
    const auto* published = scene.renderer.recording();
    const auto idle_start = Clock::now();
    std::size_t idle_rebuilds{};
    for (std::size_t index = 1; index <= frames; ++index) {
        const auto state = checked(track.advance(240ms + index * 1ms), "idle sample");
        require(!state.needs_tick, "An idle track requested another frame");
        if (state.changed) {
            scene.draw(track.value());
            ++idle_rebuilds;
        }
    }
    const auto idle_elapsed = Clock::now() - idle_start;
    require(idle_rebuilds == 0 && scene.renderer.recording() == published, "Idle ticks republished the frame");

    const auto forced_start = Clock::now();
    for (std::size_t index = 0; index < frames; ++index) scene.draw(track.value());
    const auto forced_elapsed = Clock::now() - forced_start;
    require(std::ranges::equal(scene.renderer.recording()->draws(), reference), "Forced idle rebuild changed the output");

    checked(track.play({}, 120ms), "restart");
    require(checked(track.advance(510ms), "advance restart").changed, "Restart did not produce a sample");
    scene.draw(track.value());
    const auto cancelled = track.value();
    track.cancel();
    const auto final = checked(track.advance(620ms), "sample after cancel");
    require(!final.changed && !final.needs_tick && track.value() == cancelled, "Cancellation invalidated a frozen frame");

    std::ranges::sort(frame_times);
    const auto ns = [](auto duration) { return std::chrono::duration_cast<std::chrono::nanoseconds>(duration).count(); };
    std::cout << "{\"active_frames\":" << rebuilt << ",\"idle_ticks\":" << frames << ",\"idle_rebuilds\":" << idle_rebuilds
              << ",\"forced_idle_rebuilds\":" << frames << ",\"draws_per_frame\":" << reference.size()
              << ",\"active_frame_p50_ns\":" << ns(frame_times[frames / 2])
              << ",\"active_frame_p95_ns\":" << ns(frame_times[(frames * 95 + 99) / 100 - 1])
              << ",\"idle_sample_total_ns\":" << ns(idle_elapsed) << ",\"forced_idle_total_ns\":" << ns(forced_elapsed)
              << ",\"completion_and_cancel_passed\":true}\n";
}
} // namespace

int main() {
    try {
        run();
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}

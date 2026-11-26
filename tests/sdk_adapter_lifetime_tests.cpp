#include <graphics-ui/sdk/renderer.hpp>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#undef DrawText

#include <algorithm>
#include <array>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <thread>
#include <utility>

namespace {
namespace core = graphics_ui::core;
namespace sdk = graphics_ui::sdk;
using namespace std::chrono_literals;

constexpr core::RenderColor clear{21, 51, 109, 33};
constexpr sdk::OffscreenTarget target_a{384, 196, sdk::Format::rgba8_unorm, clear};
constexpr sdk::OffscreenTarget target_b{211, 131, sdk::Format::rgba8_unorm, clear};
constexpr sdk::OffscreenTarget initial_surface{168, 96, sdk::Format::rgba8_unorm, clear};
constexpr sdk::OffscreenTarget resized_surface{224, 112, sdk::Format::rgba8_unorm, clear};

void check(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

template<class T>
T must(sdk::Result<T> result) {
    if (!result) throw std::runtime_error(result.error().message + " [" + std::to_string(result.error().native_code) + "]");
    return std::move(*result);
}

void must(sdk::Result<void> result) {
    if (!result) throw std::runtime_error(result.error().message + " [" + std::to_string(result.error().native_code) + "]");
}

template<class T>
bool rejected(const sdk::Result<T>& result, sdk::ErrorCode code) {
    return !result && result.error().code == code;
}

class HiddenWindow {
public:
    HiddenWindow() {
        handle = CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, L"STATIC", L"GraphicsUI fence verification",
                                 WS_OVERLAPPEDWINDOW, 0, 0, 320, 200, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
        check(handle && !IsWindowVisible(handle), "Could not create a hidden Win32 host window");
    }
    HiddenWindow(const HiddenWindow&) = delete;
    HiddenWindow& operator=(const HiddenWindow&) = delete;
    ~HiddenWindow() { if (handle) DestroyWindow(handle); }
    void close() {
        check(DestroyWindow(handle) != FALSE, "Could not close the hidden host");
        handle = nullptr;
    }
    HWND handle{};
};

core::DisplayList scene(std::string text, std::unique_ptr<core::ComponentTree>* retained_tree = nullptr) {
    auto tree = core::ComponentTree::create().value();
    const std::array<core::ComponentSpec, 1> spec{{{std::nullopt, 1, 0}}};
    check(tree->commit(spec) == 1, "Scene mount failed");
    const auto snapshot = tree->snapshot().value();
    const auto root = snapshot.components.front().handle;
    core::LayoutStyle layout;
    layout.preferred_width = 384;
    layout.preferred_height = 196;
    const auto frame = core::arrangeLayout(core::measureLayout(snapshot, std::array{core::LayoutNode{root, layout, {}}}).value()).value();
    const std::array<core::DrawCommand, 3> draws{
        core::FillRect{{1, 1, 280, 139}, {190, 70, 39, 127}},
        core::DrawText{{16, 12, 174, 60}, 7, 36, std::move(text), {221, 246, 13, 255}},
        core::FillRect{{7, 35, 280, 86}, {36, 173, 121, 161}},
    };
    auto list = core::buildDisplayList(frame, std::array{core::RenderNode{root, false, draws}}).value();
    if (retained_tree) *retained_tree = std::move(tree);
    return list;
}

sdk::OffscreenImage render(sdk::Renderer& renderer, const core::DisplayList& list, sdk::OffscreenTarget target) {
    auto result = must(renderer.render(list, target));
    check(std::holds_alternative<sdk::OffscreenImage>(result), "Unexpected Mock route");
    return std::get<sdk::OffscreenImage>(std::move(result));
}

struct Observation {
    std::uint64_t pixels{}, native_pending_peak{};
    std::size_t retained_pending_peak{};
    std::size_t recoveries{};
    std::int64_t blocked_recovery_code{};
    bool zero_poll_timeout{};

    void observe(const sdk::RendererResourceStatistics& stats) {
        native_pending_peak = std::max(native_pending_peak, stats.native_pending_submissions);
        retained_pending_peak = std::max(retained_pending_peak, stats.pending_frames);
    }

    void compare(const sdk::OffscreenImage& image, const sdk::OffscreenImage& reference, bool validation) {
        check(image.tree_revision == reference.tree_revision && image.width == reference.width &&
              image.height == reference.height && image.pixels == reference.pixels, "Lifetime output differed from the reference");
        check(image.validation_errors.has_value() == validation && image.validation_errors.value_or(0) == 0,
              "Lifetime frame validation differed");
        pixels += image.pixels.size();
    }
};

void verifyReleased(sdk::Renderer& renderer) {
    must(renderer.resetGlyphAtlas());
    const auto state = must(renderer.resourceStatistics());
    check(state.pending_frames == 0 && state.pending_surface_frames == 0 && state.native_pending_submissions == 0 &&
          state.native_resources == 0 && state.native_resource_bytes == 0, "A completed frame or detached surface retained GPU allocations");
}

void verifyQueued(sdk::Renderer& renderer, sdk::Renderer& reference, Observation& report, bool validation) {
    using enum sdk::ErrorCode;
    // The UI trees, DrawText strings and lists are destroyed before either ticket is read.
    std::unique_ptr<core::ComponentTree> tree;
    const auto first = must(renderer.submitFrame(scene("A", &tree), target_a));
    tree.reset();
    const auto second = must(renderer.submitFrame(scene("WX"), target_b));
    const auto retained = must(renderer.resourceStatistics());
    report.observe(retained);
    check(retained.pending_frames == 2 && retained.native_resources >= 3 && retained.native_resource_bytes > 0,
          "Separate pending frames failed to retain readbacks and an atlas");
    check(must(renderer.glyphAtlasStatistics()).texture_uploads == 2,
          "Second frame did not replace the first frame's GPU atlas");
    check(rejected(reference.finishFrame(first), wrong_device) &&
          rejected(renderer.finishFrame({}), invalid_argument), "Invalid or foreign ticket was accepted");
    bool wrong_thread_rejected{};
    std::thread other([&] { wrong_thread_rejected = rejected(renderer.finishFrame(second, 0ms), wrong_thread); });
    other.join();
    check(wrong_thread_rejected, "A non-owner thread collected a submitted frame");
    check(rejected(renderer.finishFrame(second, -1ms), invalid_argument) &&
          must(renderer.resourceStatistics()).pending_frames == 2, "Invalid waits consumed a ticket");
    auto polled = renderer.finishFrame(second, 0ms);
    if (!polled) {
        check(polled.error().code == timeout && must(renderer.resourceStatistics()).pending_frames == 2,
              "A zero-timeout wait changed the ticket");
        report.zero_poll_timeout = true;
        polled = renderer.finishFrame(second);
    }
    report.compare(must(std::move(polled)), render(reference, scene("WX"), target_b), validation);
    report.compare(must(renderer.finishFrame(first)), render(reference, scene("A"), target_a), validation);
    check(rejected(renderer.finishFrame(first), stale_frame), "Collected ticket was accepted twice");

    std::array<sdk::FrameTicket, 4> queue;
    for (auto& slot : queue) slot = must(renderer.submitFrame({}, target_b));
    report.observe(must(renderer.resourceStatistics()));
    check(rejected(renderer.submitFrame({}, target_b), queue_full), "Outstanding ticket limit was bypassed");
    for (const auto& slot : queue) must(renderer.discardFrame(slot));
    check(rejected(renderer.discardFrame(queue.front()), stale_frame), "Discarded ticket was accepted twice");
    verifyReleased(renderer);
}

void verifyResize(sdk::Renderer& renderer, sdk::Renderer& reference, HiddenWindow& window,
                  Observation& report, bool validation) {
    using enum sdk::ErrorCode;
    check(rejected(renderer.attachSurface({nullptr, initial_surface.width, initial_surface.height}), invalid_argument),
          "An invalid HWND was accepted");
    must(renderer.attachSurface({window.handle, initial_surface.width, initial_surface.height}));
    check(rejected(renderer.attachSurface({window.handle, initial_surface.width, initial_surface.height}), invalid_state),
          "A second attach displaced the current swapchain");
    const auto first = must(renderer.submitSurfaceFrame(scene("A"), clear));
    report.compare(must(renderer.finishFrame(first)), render(reference, scene("A"), initial_surface), validation);

    const auto old_a = must(renderer.submitSurfaceFrame(scene("A"), clear));
    const auto old_b = must(renderer.submitSurfaceFrame(scene("WX"), clear));
    const auto offscreen = must(renderer.submitFrame(scene("A"), target_b));
    const auto pending = must(renderer.resourceStatistics());
    report.observe(pending);
    check(pending.pending_frames == 3 && pending.pending_surface_frames == 2, "Pending surface frames were lost");
    check(rejected(renderer.resizeSurface(0, initial_surface.height), invalid_argument),
          "A zero-sized resize was accepted");
    must(renderer.resizeSurface(initial_surface.width, initial_surface.height));
    check(must(renderer.resourceStatistics()).pending_surface_frames == 2, "Rejected or same-size resize retired tickets");

    must(renderer.resizeSurface(resized_surface.width, resized_surface.height));
    const auto resized = must(renderer.resourceStatistics());
    check(resized.pending_surface_frames == 0 && resized.pending_frames == 1 &&
          resized.device_generation == pending.device_generation &&
          rejected(renderer.finishFrame(old_a), stale_frame) && rejected(renderer.finishFrame(old_b), stale_frame),
          "Resize did not retire exactly the old surface frames");
    report.compare(must(renderer.finishFrame(offscreen)), render(reference, scene("A"), target_b), validation);
    const auto fresh = must(renderer.submitSurfaceFrame(scene("WX"), clear));
    report.compare(must(renderer.finishFrame(fresh)), render(reference, scene("WX"), resized_surface), validation);
    const auto retiring = must(renderer.submitSurfaceFrame(scene("A"), clear));
    const auto kept = must(renderer.submitFrame(scene("WX"), target_b));
    must(renderer.retireSurfaceFrames());
    check(rejected(renderer.finishFrame(retiring), stale_frame), "Retire kept an old surface ticket");
    report.compare(must(renderer.finishFrame(kept)), render(reference, scene("WX"), target_b), validation);
    report.compare(must(renderer.finishFrame(must(renderer.submitSurfaceFrame(scene("A"), clear)))),
                   render(reference, scene("A"), resized_surface), validation);
    const auto detaching = must(renderer.submitSurfaceFrame(scene("A"), clear));
    must(renderer.detachSurface());
    check(rejected(renderer.finishFrame(detaching), stale_frame) &&
          rejected(renderer.submitSurfaceFrame(scene("A"), clear), invalid_state), "Detached surface accepted old rendering");
    check(rejected(renderer.retireSurfaceFrames(), invalid_state), "Retired a missing swapchain");
    check(!IsWindowVisible(window.handle), "The resize test made its host window visible");
    verifyReleased(renderer);
}

void verifyRecovery(sdk::Renderer& renderer, std::unique_ptr<sdk::Renderer>& reference, HiddenWindow& window,
                    Observation& report, bool hardware) {
    using enum sdk::ErrorCode;
    must(renderer.attachSurface({window.handle, resized_surface.width, resized_surface.height}));
    const auto label = scene("WX");
    const auto before = render(renderer, label, target_a);
    check(render(renderer, label, target_a).statistics.offscreen_cache_hit, "The pre-loss frame was not cached");
    const auto lost_offscreen = must(renderer.submitFrame(scene("A"), target_b));
    const auto lost_surface = must(renderer.submitSurfaceFrame(label, clear));
    const auto generation = must(renderer.resourceStatistics()).device_generation;
    const auto atlas = must(renderer.glyphAtlasStatistics());
    const auto selected = renderer.selection().adapter->id;
    const auto expected_surface = render(*reference, label, resized_surface);
    must(renderer.removeDeviceForTesting());
    check(rejected(renderer.finishFrame(lost_offscreen), device_lost) && rejected(renderer.finishFrame(lost_surface), device_lost) &&
          rejected(renderer.render(label, target_a), device_lost) &&
          rejected(renderer.resizeSurface(225, resized_surface.height), device_lost), "Native removal returned cached or stale pixels");
    // D3D12 returns the same native device for a second renderer on this adapter.
    const auto blocked = renderer.recoverDevice();
    check(!blocked && blocked.error().native_code != 0 && rejected(renderer.finishFrame(lost_offscreen), device_lost),
          "Recovery unexpectedly published while another renderer held the removed device");
    report.blocked_recovery_code = blocked.error().native_code;
    reference.reset();
    must(renderer.recoverDevice());
    ++report.recoveries;
    const auto recovered = must(renderer.resourceStatistics());
    check(recovered.device_generation == generation + 1 && recovered.pending_frames == 0 &&
          renderer.selection().adapter->id == selected && rejected(renderer.finishFrame(lost_offscreen), stale_frame) &&
          rejected(renderer.finishFrame(lost_surface), stale_frame), "Recovery lost adapter identity or kept earlier tickets");
    const auto same_atlas = must(renderer.glyphAtlasStatistics());
    check(same_atlas.cached_glyphs == atlas.cached_glyphs && same_atlas.texture_uploads == atlas.texture_uploads,
          "Recovery discarded the CPU glyph atlas or prematurely published a GPU atlas");
    const auto after = render(renderer, label, target_a);
    check(!after.statistics.offscreen_cache_hit && after.statistics.texture_upload_bytes > 0 &&
          must(renderer.glyphAtlasStatistics()).texture_uploads == atlas.texture_uploads + 1,
          "Recovery reused a retired cache or failed to upload the retained glyphs");
    report.compare(after, before, false);
    report.compare(must(renderer.finishFrame(must(renderer.submitSurfaceFrame(label, clear)))),
                   expected_surface, false);
    check(rejected(renderer.recoverDevice(), invalid_state), "A healthy device was spuriously replaced");

    if (!hardware) {
        const auto retry = must(renderer.submitFrame(label, target_b));
        must(renderer.removeDeviceForTesting());
        // Native teardown can race application lifecycle. Reproduce a vanished host during reattachment.
        window.close();
        check(rejected(renderer.recoverDevice(), invalid_argument) && rejected(renderer.finishFrame(retry), device_lost),
              "Failed host reconstruction published a replacement device");
        must(renderer.detachSurface());
        must(renderer.recoverDevice());
        ++report.recoveries;
        check(must(renderer.resourceStatistics()).device_generation == generation + 2 &&
              rejected(renderer.finishFrame(retry), stale_frame), "Retry failed to reuse the SDK replacement");
        report.compare(render(renderer, label, target_a), before, false);
    } else {
        must(renderer.detachSurface());
    }
    verifyReleased(renderer);
}

void run(sdk::AdapterClass kind, bool validation, bool recovery) {
    const auto adapters = must(sdk::enumerateAdapters(sdk::Backend::d3d12));
    const auto selected = std::ranges::find(adapters, kind, &sdk::AdapterInfo::kind);
    check(selected != adapters.end(), "Required D3D12 adapter was unavailable");
    sdk::Options options;
    options.adapter_class = kind;
    options.exact_adapter = selected->id;
    options.validation = validation;
    auto reference = must(sdk::Renderer::create(options));
    options.enable_device_loss_testing = recovery;
    HiddenWindow window;
    const auto renderer = must(sdk::Renderer::create(options));
    check(renderer->selection().capabilities.surface_frames && renderer->selection().capabilities.device_recovery &&
          renderer->selection().capabilities.device_loss_testing == recovery, "Lifetime capabilities differ");
    must(renderer->registerFont(7, "Segoe UI"));
    must(reference->registerFont(7, "Segoe UI"));
    if (!recovery)
        check(rejected(renderer->removeDeviceForTesting(), sdk::ErrorCode::unsupported_capability), "Removal succeeded without opt-in");
    Observation report;
    verifyQueued(*renderer, *reference, report, validation);
    verifyResize(*renderer, *reference, window, report, validation);
    if (recovery) verifyRecovery(*renderer, reference, window, report, kind == sdk::AdapterClass::hardware);
    const auto final = must(renderer->resourceStatistics());
    std::cout << "{\"adapter\":" << std::quoted(selected->name) << ",\"adapter_id\":" << selected->id.value
              << ",\"sdk_fingerprint\":" << std::quoted(renderer->selection().sdk_fingerprint)
              << ",\"hidden_surface\":true,\"present_calls\":0,\"pixels_checked\":" << report.pixels
              << ",\"native_pending_peak\":" << report.native_pending_peak
              << ",\"retained_pending_peak\":" << report.retained_pending_peak
              << ",\"zero_poll_timeout\":" << (report.zero_poll_timeout ? "true" : "false")
              << ",\"recoveries\":" << report.recoveries << ",\"device_generation\":" << final.device_generation
              << ",\"blocked_recovery_native_code\":" << report.blocked_recovery_code
              << ",\"final_native_resources\":" << final.native_resources
              << ",\"validation_errors\":" << (validation ? "0" : "null") << "}\n";
}
} // namespace

int main(int argc, char** argv) {
    try {
        const auto mode = argc == 2 ? std::string_view(argv[1]) : std::string_view{};
        if (mode == "--warp-recover") run(sdk::AdapterClass::software, false, true);
        else if (mode == "--hardware-validation") run(sdk::AdapterClass::hardware, true, false);
        else if (mode == "--hardware-recover") run(sdk::AdapterClass::hardware, false, true);
        else throw std::runtime_error("Use --warp-recover, --hardware-validation or --hardware-recover");
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}

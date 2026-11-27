#include <graphics-ui/sdk/renderer.hpp>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <psapi.h>
#undef DrawText

#include <algorithm>
#include <array>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <thread>
#include <tuple>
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

void verifyUploadReuse(sdk::AdapterClass kind, bool validation) {
    sdk::Options options;
    options.adapter_class = kind;
    options.validation = validation;
    auto reference = must(sdk::Renderer::create(options));
    options.reuse_upload_buffers = true;
    options.enable_device_loss_testing = !validation;
    HiddenWindow window;
    auto renderer = must(sdk::Renderer::create(options));
    must(reference->registerFont(7, "Segoe UI"));
    must(renderer->registerFont(7, "Segoe UI"));
    const auto a = scene("A"), b = scene("B");
    const auto expected_a = render(*reference, a, target_a), expected_b = render(*reference, b, target_a);
    Observation report;
    std::array<sdk::FrameTicket, 4> tickets;
    for (unsigned index = 0; index < tickets.size(); ++index)
        tickets[index] = must(renderer->submitFrame(index % 2 ? b : a, target_a));
    for (unsigned index = static_cast<unsigned>(tickets.size()); index-- > 0;)
        report.compare(must(renderer->finishFrame(tickets[index])), index % 2 ? expected_b : expected_a, validation);
    check(expected_a.pixels != expected_b.pixels, "Upload test needs distinct frame pixels");
    const auto warmed = must(renderer->resourceStatistics());
    check(warmed.retained_upload_buffers >= 2 && warmed.retained_upload_bytes > 0 && warmed.native_pending_submissions == 0,
        "Upload pool failed to retain the completed frame buffers");
    for (unsigned index = 0; index < 24; ++index) {
        const auto image = must(renderer->finishFrame(must(renderer->submitFrame(index % 2 ? b : a, target_a))));
        report.compare(image, index % 2 ? expected_b : expected_a, validation);
        check(image.statistics.upload_buffers_created == 0 && image.statistics.upload_buffers_reused == 2,
            "Completed matching geometry uploads were not reused");
    }
    const auto steady = must(renderer->resourceStatistics());
    check(steady.native_resources == warmed.native_resources && steady.native_resource_bytes == warmed.native_resource_bytes &&
        steady.upload_buffers_created == warmed.upload_buffers_created && steady.upload_buffers_reused == warmed.upload_buffers_reused + 48,
        "Sequential uploads changed the bounded working set or counters");
    check(rejected(renderer->submitFrame(a, {0, 1}), sdk::ErrorCode::invalid_argument), "Zero-sized frame unexpectedly accepted");
    const auto rejected_state = must(renderer->resourceStatistics());
    check(rejected_state.upload_buffers_created == steady.upload_buffers_created && rejected_state.upload_buffers_reused == steady.upload_buffers_reused,
        "Rejected frame changed upload counters");

    constexpr core::RenderColor red{210, 30, 50, 255}, blue{20, 70, 230, 255};
    must(renderer->attachSurface({window.handle, initial_surface.width, initial_surface.height}));
    const auto upload = [&](core::RenderColor color, unsigned height) {
        std::vector<core::RenderColor> pixels(height, color);
        return must(renderer->uploadViewport({1, height, sdk::Format::rgba8_unorm, 4, std::as_bytes(std::span(pixels))}));
    };
    const auto submit = [&](const sdk::ViewportImage& image) {
        return must(renderer->submitSurfaceFrame({}, {0, 0, 0, 255},
            {1., sdk::ViewportLayer{image, {0, 0, initial_surface.width, initial_surface.height}}}));
    };
    const auto verify_color = [&](sdk::FrameTicket ticket, core::RenderColor color) {
        const auto image = must(renderer->finishFrame(ticket));
        check(std::ranges::all_of(image.pixels, [color](auto pixel) { return pixel == color; }) &&
            (!validation || image.validation_errors == 0), "An in-flight viewport upload was overwritten");
        report.pixels += image.pixels.size();
    };
    const auto old = upload(red, 2);
    const auto newer = upload(blue, 2);
    const auto older_frame = submit(old), newer_frame = submit(newer);
    verify_color(newer_frame, blue);
    verify_color(older_frame, red);
    // Populate more exact sizes than the fixed slot capacity. None can be overwritten while reserved.
    for (unsigned height = 1; height <= 22; ++height) {
        const auto image = upload(red, height);
        verify_color(submit(image), red);
    }
    const auto bounded = must(renderer->resourceStatistics());
    check(bounded.retained_upload_buffers == 16 && bounded.retained_upload_bytes <= 16ULL * 1024 * 1024,
        "Upload working set exceeded sixteen retained buffers or the byte budget");
    const auto surface_ticket = submit(newer);
    const auto offscreen_ticket = must(renderer->submitFrame(a, target_a));
    must(renderer->resizeSurface(resized_surface.width, resized_surface.height));
    check(rejected(renderer->finishFrame(surface_ticket), sdk::ErrorCode::stale_frame), "Resize kept a retired surface ticket");
    report.compare(must(renderer->finishFrame(offscreen_ticket)), expected_a, validation);
    must(renderer->detachSurface());
    if (!validation) {
        // The upload footprint exceeds the nominal retained budget. The image remains usable.
        constexpr unsigned width = 2048, height = 2050;
        std::vector<core::RenderColor> pixels(std::size_t(width) * height, blue);
        auto oversized = must(renderer->uploadViewport({width, height, sdk::Format::rgba8_unorm, width * 4, std::as_bytes(std::span(pixels))}));
        const auto before = must(renderer->resourceStatistics());
        const auto rendered = must(renderer->finishFrame(must(renderer->submitFrame({}, {32, 16},
            {1., sdk::ViewportLayer{oversized, {0, 0, 32, 16}}}))));
        check(std::ranges::all_of(rendered.pixels, [blue](auto pixel) { return pixel == blue; }), "Oversized upload did not render");
        const auto after = must(renderer->resourceStatistics());
        check(before.retained_upload_bytes <= 16ULL * 1024 * 1024 && after.retained_upload_bytes <= 16ULL * 1024 * 1024,
            "Oversized upload entered retained cache");
        report.pixels += rendered.pixels.size();
        reference.reset();
        const auto pending = must(renderer->submitFrame(a, target_a));
        must(renderer->removeDeviceForTesting());
        must(renderer->recoverDevice());
        const auto recovered = must(renderer->resourceStatistics());
        check(recovered.retained_upload_buffers == 0 && recovered.retained_upload_bytes == 0 && recovered.upload_buffers_created == 0 &&
            recovered.upload_buffers_reused == 0 && rejected(renderer->finishFrame(pending), sdk::ErrorCode::stale_frame),
            "Recovery kept upload allocations or counters from the retired device");
        report.compare(must(renderer->finishFrame(must(renderer->submitFrame(a, target_a)))), expected_a, false);
        const auto reused = must(renderer->finishFrame(must(renderer->submitFrame(a, target_a))));
        report.compare(reused, expected_a, false);
        check(reused.statistics.upload_buffers_reused == 2, "Recovered renderer did not reuse new-generation buffers");
    }
    std::cout << "{\"upload_reuse\":\"passed\",\"adapter\":" << std::quoted(renderer->selection().adapter->name)
              << ",\"validation\":" << std::boolalpha << validation << ",\"pixels_checked\":" << report.pixels
              << ",\"retained_upload_buffers\":" << bounded.retained_upload_buffers << ",\"retained_upload_bytes\":" << bounded.retained_upload_bytes
              << ",\"oversized_and_recovery\":" << !validation << "}\n";
}

core::DisplayList clippedTextScene() {
    auto tree = core::ComponentTree::create().value();
    const std::array<core::ComponentSpec, 1> spec{{{std::nullopt, 1, 0}}};
    check(tree->commit(spec) == 1, "Clipped scene mount failed");
    const auto snapshot = tree->snapshot().value();
    const auto root = snapshot.components.front().handle;
    core::LayoutStyle layout;
    layout.preferred_width = target_a.width;
    layout.preferred_height = target_a.height;
    const auto frame = core::arrangeLayout(core::measureLayout(snapshot, std::array{core::LayoutNode{root, layout, {}}}).value()).value();
    std::vector<core::DrawCommand> draws;
    for (unsigned y = 0; y < 8; ++y) for (unsigned x = 0; x < 12; ++x) {
        const double left = 2.5 + x * 30., top = -3. + y * 25.;
        draws.emplace_back(core::FillRect{{left, top + 4, 18, 17}, {70, 29, 53, 120}});
        draws.emplace_back(core::DrawText{{left, top, 10.5 + double(x % 3), 23.5}, 7, 24, "WWW", {221, 246, 13, 255}});
    }
    return core::buildDisplayList(frame, std::array{core::RenderNode{root, true, draws}}).value();
}

void verifyPreparationReuse(sdk::AdapterClass kind, bool validation) {
    sdk::Options options; options.adapter_class = kind; options.validation = validation;
    auto reference = must(sdk::Renderer::create(options));
    options.batch_clipped_glyphs = true;
    auto batched = must(sdk::Renderer::create(options));
    options.batch_clipped_glyphs = false; options.reuse_prepared_geometry = true;
    options.enable_device_loss_testing = !validation;
    auto cached = must(sdk::Renderer::create(options));
    for (auto* r : {reference.get(), batched.get(), cached.get()}) must(r->registerFont(7, "Segoe UI"));
    const auto clipped = clippedTextScene(), a = scene("A"), b = scene("B");
    Observation report;
    std::uint64_t clipped_quads{}, fresh_draws{}, batched_draws{}, fresh_scissors{};
    for (double dpi : {1., 1.25, 1.5, 2.}) {
        const auto expected = must(reference->finishFrame(must(reference->submitFrame(clipped, target_a, {dpi}))));
        const auto actual = must(batched->finishFrame(must(batched->submitFrame(clipped, target_a, {dpi}))));
        report.compare(actual, expected, validation);
        check(actual.statistics.clipped_glyph_quads > 0 && actual.statistics.draw_calls < expected.statistics.draw_calls &&
            actual.statistics.scissor_calls == 0 && expected.statistics.scissor_calls > 0 &&
            actual.statistics.geometry_upload_bytes == expected.statistics.geometry_upload_bytes, "Clipped glyph batching did not merge ordered draws");
        clipped_quads += actual.statistics.clipped_glyph_quads; fresh_draws += expected.statistics.draw_calls;
        batched_draws += actual.statistics.draw_calls; fresh_scissors += expected.statistics.scissor_calls;
    }
    const auto expected_a = render(*reference, a, target_a), expected_b = render(*reference, b, target_a);
    report.compare(must(cached->finishFrame(must(cached->submitFrame(a, target_a)))), expected_a, validation);
    report.compare(must(cached->finishFrame(must(cached->submitFrame(b, target_a)))), expected_b, validation);
    // B may add a glyph to the atlas; repopulate A under the current revision.
    report.compare(must(cached->finishFrame(must(cached->submitFrame(a, target_a)))), expected_a, validation);
    for (unsigned i = 0; i < 16; ++i) {
        const auto image = must(cached->finishFrame(must(cached->submitFrame(i % 2 ? a : b, target_a))));
        report.compare(image, i % 2 ? expected_a : expected_b, validation);
        check(image.statistics.prepared_geometry_reused, "Alternating prepared geometry missed the exact cache");
    }
    auto state = must(cached->resourceStatistics());
    check(state.retained_geometry_entries == 2 && state.retained_geometry_bytes <= 4 * 1024 * 1024,
        "Prepared geometry exceeded the working-set bound");
    const auto resized = must(cached->finishFrame(must(cached->submitFrame(a, target_b, {1.25}))));
    check(!resized.statistics.prepared_geometry_reused, "Different target or DPI reused stale geometry");
    report.compare(resized, must(reference->finishFrame(must(reference->submitFrame(a, target_b, {1.25})))), validation);
    constexpr core::RenderColor red{201, 23, 41, 255}, blue{23, 41, 201, 255};
    const auto viewport = [&](core::RenderColor color) {
        const std::array pixels{color, color, color, color};
        return must(cached->uploadViewport({2, 2, sdk::Format::rgba8_unorm, 8, std::as_bytes(std::span(pixels))}));
    };
    const auto old = viewport(red), next = viewport(blue);
    for (const auto& [image, color, hit] : {std::tuple{old, red, false}, std::tuple{next, blue, true}}) {
        auto actual = must(cached->finishFrame(must(cached->submitFrame({}, {32, 16}, {1., sdk::ViewportLayer{image, {0, 0, 32, 16}}}))));
        check(actual.statistics.prepared_geometry_reused == hit && std::ranges::all_of(actual.pixels, [color](auto p) { return p == color; }),
            "Prepared geometry cached an image instead of its bounds");
        report.pixels += actual.pixels.size();
    }
    must(cached->resetGlyphAtlas());
    check(must(cached->resourceStatistics()).retained_geometry_entries == 0, "Atlas reset retained old glyph coordinates");
    const auto fresh = must(cached->finishFrame(must(cached->submitFrame(a, target_a))));
    check(!fresh.statistics.prepared_geometry_reused, "Atlas reset failed to invalidate geometry");
    report.compare(fresh, expected_a, validation);
    if (!validation) {
        reference.reset(); batched.reset();
        const auto stale = must(cached->submitFrame(a, target_a));
        must(cached->removeDeviceForTesting());
        must(cached->recoverDevice());
        check(must(cached->resourceStatistics()).retained_geometry_entries == 0 &&
            rejected(cached->finishFrame(stale), sdk::ErrorCode::stale_frame), "Device recovery retained old prepared geometry or ticket");
        check(rejected(cached->submitFrame({}, {32, 16}, {1., sdk::ViewportLayer{old, {0, 0, 32, 16}}}), sdk::ErrorCode::stale_viewport),
            "Prepared geometry bypassed stale viewport validation");
        const auto rebuilt = must(cached->finishFrame(must(cached->submitFrame(a, target_a))));
        check(!rebuilt.statistics.prepared_geometry_reused, "Recovered device used a previous-generation geometry entry");
        report.compare(rebuilt, expected_a, false);
        const auto reused = must(cached->finishFrame(must(cached->submitFrame(a, target_a))));
        check(reused.statistics.prepared_geometry_reused, "Recovered device did not retain new prepared geometry");
        report.compare(reused, expected_a, false);
    }
    std::cout << "{\"preparation_reuse\":\"passed\",\"adapter\":" << std::quoted(cached->selection().adapter->name)
        << ",\"validation\":" << std::boolalpha << validation << ",\"pixels_checked\":" << report.pixels
        << ",\"clipped_quads\":" << clipped_quads << ",\"fresh_draws\":" << fresh_draws << ",\"batched_draws\":" << batched_draws
        << ",\"fresh_scissors\":" << fresh_scissors << ",\"retained_geometry_bytes\":" << state.retained_geometry_bytes
        << ",\"recovery\":" << !validation << "}\n";
}

void benchmarkClippedBatch(sdk::AdapterClass kind) {
    sdk::Options options; options.adapter_class = kind;
    const auto list = clippedTextScene();
    auto reference = must(sdk::Renderer::create(options));
    must(reference->registerFont(7, "Segoe UI"));
    const auto expected = must(reference->finishFrame(must(reference->submitFrame(list, target_a))));
    const auto adapter = reference->selection().adapter->name;
    const auto adapter_id = reference->selection().adapter->id;
    const auto fingerprint = reference->selection().sdk_fingerprint;
    std::uint64_t pixel_hash = 14695981039346656037ULL;
    for (const auto byte : std::as_bytes(std::span(expected.pixels))) { pixel_hash ^= std::to_integer<unsigned char>(byte); pixel_hash *= 1099511628211ULL; }
    reference.reset();
    using Clock = std::chrono::steady_clock;
    auto ms = [](auto span) { return std::chrono::duration<double, std::milli>(span).count(); };
    std::cout << std::fixed << std::setprecision(9) << "{\"batch_benchmark\":\"header\",\"adapter\":" << std::quoted(adapter)
        << ",\"adapter_id\":" << adapter_id.value << ",\"sdk_fingerprint\":" << std::quoted(fingerprint)
        << ",\"width\":" << target_a.width << ",\"height\":" << target_a.height << ",\"pixel_hash\":" << pixel_hash
        << ",\"pairs\":4,\"frames\":40,\"warmup\":8,\"validation\":false}\n";
    for (unsigned pair = 1; pair <= 4; ++pair) for (unsigned mode = 0; mode < 2; ++mode) {
        options.batch_clipped_glyphs = (pair % 2) ? mode == 1 : mode == 0;
        auto renderer = must(sdk::Renderer::create(options));
        check(renderer->selection().adapter->id == adapter_id && renderer->selection().sdk_fingerprint == fingerprint, "Batch benchmark adapter changed");
        must(renderer->registerFont(7, "Segoe UI"));
        for (unsigned i = 0; i < 8; ++i) check(must(renderer->finishFrame(must(renderer->submitFrame(list, target_a)))).pixels == expected.pixels,
            "Batch benchmark warmup pixels differed");
        for (unsigned i = 1; i <= 40; ++i) {
            const auto start = Clock::now();
            const auto ticket = must(renderer->submitFrame(list, target_a));
            const auto submitted = Clock::now();
            const auto image = must(renderer->finishFrame(ticket));
            const auto end = Clock::now();
            check(image.pixels == expected.pixels, "Batch benchmark changed pixels");
            std::cout << "{\"batch_benchmark\":\"frame\",\"pair\":" << pair << ",\"reuse\":" << std::boolalpha << options.batch_clipped_glyphs
                << ",\"index\":" << i << ",\"submit_ms\":" << ms(submitted-start) << ",\"complete_ms\":" << ms(end-start)
                << ",\"draws\":" << image.statistics.draw_calls << ",\"scissors\":" << image.statistics.scissor_calls
                << ",\"clipped\":" << image.statistics.clipped_glyph_quads << ",\"geometry_bytes\":" << image.statistics.geometry_upload_bytes
                << ",\"pixels\":" << image.pixels.size() << "}\n";
        }
        const auto state = must(renderer->resourceStatistics());
        PROCESS_MEMORY_COUNTERS_EX memory{}; memory.cb = sizeof(memory);
        check(GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&memory), sizeof(memory)) != 0, "Read batch benchmark process memory");
        std::cout << "{\"batch_benchmark\":\"checkpoint\",\"pair\":" << pair << ",\"reuse\":" << options.batch_clipped_glyphs
            << ",\"native_resources\":" << state.native_resources << ",\"native_bytes\":" << state.native_resource_bytes
            << ",\"private_bytes\":" << memory.PrivateUsage << ",\"pending\":" << state.native_pending_submissions << "}\n";
    }
    std::cout << "{\"batch_benchmark\":\"complete\",\"correctness\":true}\n";
}

void verifyCommandReuse(sdk::AdapterClass kind, bool validation) {
    sdk::Options options;
    options.adapter_class = kind;
    options.validation = validation;
    auto reference = must(sdk::Renderer::create(options));
    options.reuse_command_lists = true;
    options.enable_device_loss_testing = !validation;
    HiddenWindow window;
    auto renderer = must(sdk::Renderer::create(options));
    must(reference->registerFont(7, "Segoe UI"));
    must(renderer->registerFont(7, "Segoe UI"));
    const auto a = scene("A"), b = scene("B");
    const auto expected_a = render(*reference, a, target_a), expected_b = render(*reference, b, target_a);
    Observation report;
    std::array<sdk::FrameTicket, 4> tickets;
    for (unsigned i = 0; i < tickets.size(); ++i) tickets[i] = must(renderer->submitFrame(i % 2 ? b : a, target_a));
    check(rejected(renderer->submitFrame(a, target_a), sdk::ErrorCode::queue_full), "Full frame queue accepted a fifth recording");
    for (unsigned i = static_cast<unsigned>(tickets.size()); i-- > 0;) {
        const auto image = must(renderer->finishFrame(tickets[i]));
        report.compare(image, i % 2 ? expected_b : expected_a, validation);
        check(image.statistics.command_lists_created + image.statistics.command_lists_reused == 1, "Frame did not account for one command list");
    }
    const auto warm = must(renderer->resourceStatistics());
    check(warm.retained_command_lists == 1 && warm.native_pending_submissions == 0 && warm.command_lists_created + warm.command_lists_reused == 4,
        "Rejected frame or in-flight cache changed successful list accounting");
    for (unsigned i = 0; i < 24; ++i) {
        const auto image = must(renderer->finishFrame(must(renderer->submitFrame(i % 2 ? b : a, target_a))));
        report.compare(image, i % 2 ? expected_b : expected_a, validation);
        check(image.statistics.command_lists_created == 0 && image.statistics.command_lists_reused == 1,
            "Completed command list was not reset and reused");
    }
    const auto steady = must(renderer->resourceStatistics());
    check(steady.retained_command_lists == 1 && steady.command_lists_created == warm.command_lists_created &&
        steady.command_lists_reused == warm.command_lists_reused + 24 && steady.native_resources == warm.native_resources &&
        steady.native_resource_bytes == warm.native_resource_bytes, "Reused recording retained earlier geometry or readback allocations");
    check(rejected(renderer->submitFrame(a, {0, 1}), sdk::ErrorCode::invalid_argument), "Invalid frame was accepted");
    must(renderer->attachSurface({window.handle, initial_surface.width, initial_surface.height}));
    const auto expected_surface = render(*reference, a, initial_surface);
    const auto present = must(renderer->presentProfiledSurface(a, clear, {}, true));
    check(present.gpu_timing.has_value() == renderer->selection().capabilities.gpu_pass_timing, "GPU timestamp capability changed");
    if (present.gpu_timing) {
        const auto overlapping = must(renderer->presentProfiledSurface(b, clear, {}, true));
        check(!overlapping.gpu_timing && overlapping.statistics.command_lists_created == 1,
            "A still-owned timestamp command list was reused before its query was consumed");
        auto sample = must(renderer->pollSurfaceTiming(*present.gpu_timing));
        const auto deadline = std::chrono::steady_clock::now() + 30s;
        while (!sample) {
            check(std::chrono::steady_clock::now() < deadline, "Timestamp never completed");
            std::this_thread::sleep_for(1ms);
            sample = must(renderer->pollSurfaceTiming(*present.gpu_timing));
        }
        check(*sample >= 0. && std::isfinite(*sample) && rejected(renderer->pollSurfaceTiming(*present.gpu_timing), sdk::ErrorCode::stale_frame),
              "Reused recording lost or retained the first timestamp");
        const auto discarded = must(renderer->presentProfiledSurface(a, clear, {}, true));
        check(discarded.gpu_timing.has_value(), "Timestamp slot did not become available");
        must(renderer->discardSurfaceTiming(*discarded.gpu_timing));
        check(rejected(renderer->pollSurfaceTiming(*discarded.gpu_timing), sdk::ErrorCode::stale_frame), "Discarded timing remained valid");
    }
    const auto synchronous = must(renderer->presentSurface(a, clear, {}, true));
    check(synchronous.gpu_pass_ms.has_value() == renderer->selection().capabilities.gpu_pass_timing, "Synchronous timing was lost");
    report.compare(must(renderer->finishFrame(must(renderer->submitSurfaceFrame(a, clear)))), expected_surface, validation);
    const auto old_surface = must(renderer->submitSurfaceFrame(a, clear));
    const auto independent = must(renderer->submitFrame(b, target_a));
    const auto pending_time = must(renderer->presentProfiledSurface(b, clear, {}, true));
    must(renderer->resizeSurface(resized_surface.width, resized_surface.height));
    check(rejected(renderer->finishFrame(old_surface), sdk::ErrorCode::stale_frame), "Resize preserved an old backbuffer ticket");
    if (pending_time.gpu_timing) check(rejected(renderer->pollSurfaceTiming(*pending_time.gpu_timing), sdk::ErrorCode::stale_frame), "Resize preserved old timing ticket");
    report.compare(must(renderer->finishFrame(independent)), expected_b, validation);
    const auto expected_resized = render(*reference, a, resized_surface);
    report.compare(must(renderer->finishFrame(must(renderer->submitSurfaceFrame(a, clear)))), expected_resized, validation);
    must(renderer->retireSurfaceFrames());
    must(renderer->detachSurface());

    // The same allocator may be used by texture copies, depth and UI recording.
    constexpr core::RenderColor red{211, 41, 19, 255}, blue{13, 79, 201, 255};
    const auto verify_viewport = [&](const sdk::ViewportImage& viewport, core::RenderColor color) {
        auto result = must(renderer->finishFrame(must(renderer->submitFrame({}, {32, 16},
            {1., sdk::ViewportLayer{viewport, {0, 0, 32, 16}}}))));
        check(std::ranges::all_of(result.pixels, [color](auto pixel) { return pixel == color; }) &&
            (!validation || result.validation_errors == 0), "Mixed command lists changed viewport pixels");
        report.pixels += result.pixels.size();
    };
    for (unsigned i = 0; i < 8; ++i) {
        const std::array pixels{red, red, red, red};
        verify_viewport(must(renderer->uploadViewport({2, 2, sdk::Format::rgba8_unorm, 8, std::as_bytes(std::span(pixels))})), red);
        verify_viewport(must(renderer->renderDepthViewport({}, {}, {32, 16, sdk::Format::rgba8_unorm, blue})), blue);
    }
    must(renderer->resetGlyphAtlas());
    const auto released = must(renderer->resourceStatistics());
    check(released.native_pending_submissions == 0 && released.retained_command_lists == 1 && released.native_resources == 1,
        "Drained command cache retained a resource other than its own query readback");
    if (!validation) {
        // The pinned WARP removal fixture needs the independent reference device released.
        reference.reset();
        const auto stale = must(renderer->submitFrame(a, target_a));
        must(renderer->removeDeviceForTesting());
        must(renderer->recoverDevice());
        const auto recovered = must(renderer->resourceStatistics());
        check(recovered.retained_command_lists == 0 && recovered.command_lists_created == 0 && recovered.command_lists_reused == 0 &&
            rejected(renderer->finishFrame(stale), sdk::ErrorCode::stale_frame), "Device recovery preserved previous-generation command list");
        report.compare(must(renderer->finishFrame(must(renderer->submitFrame(a, target_a)))), expected_a, false);
        const auto reused = must(renderer->finishFrame(must(renderer->submitFrame(a, target_a))));
        report.compare(reused, expected_a, false);
        check(reused.statistics.command_lists_reused == 1, "Replacement device did not reuse a new list");
    }
    options.reuse_upload_buffers = options.reuse_composition_targets = options.reuse_viewport_textures = true;
    auto combined = must(sdk::Renderer::create(options));
    must(combined->registerFont(7, "Segoe UI"));
    report.compare(must(combined->finishFrame(must(combined->submitFrame(a, target_a)))), expected_a, validation);
    // Warm both glyphs before checking steady staging counts; B otherwise updates the atlas.
    report.compare(must(combined->finishFrame(must(combined->submitFrame(b, target_a)))), expected_b, validation);
    const auto both = must(combined->finishFrame(must(combined->submitFrame(a, target_a))));
    report.compare(both, expected_a, validation);
    check(both.statistics.command_lists_reused == 1 && both.statistics.upload_buffers_reused == 2 && both.statistics.composition_targets_reused == 3,
        "Independent reuse options did not compose correctly");
    std::cout << "{\"command_reuse\":\"passed\",\"adapter\":" << std::quoted(renderer->selection().adapter->name)
        << ",\"validation\":" << std::boolalpha << validation << ",\"pixels_checked\":" << report.pixels
        << ",\"retained_command_lists\":" << released.retained_command_lists << ",\"retained_native_bytes\":" << released.native_resource_bytes
        << ",\"recovery\":" << !validation << "}\n";
}

void verifyCompositionReuse(sdk::AdapterClass kind, bool validation) {
    sdk::Options options;
    options.adapter_class = kind;
    options.validation = validation;
    auto reference = must(sdk::Renderer::create(options));
    options.reuse_composition_targets = true;
    options.enable_device_loss_testing = !validation;
    HiddenWindow window;
    auto renderer = must(sdk::Renderer::create(options));
    must(reference->registerFont(7, "Segoe UI"));
    must(renderer->registerFont(7, "Segoe UI"));
    const auto a = scene("A"), b = scene("WX");
    const auto expected_a = render(*reference, a, target_a), expected_b = render(*reference, b, target_a);
    Observation report;
    const auto verify = [&](const sdk::OffscreenImage& actual, const sdk::OffscreenImage& expected, bool reuse) {
        report.compare(actual, expected, validation);
        check(actual.statistics.composition_targets_created == (reuse ? 0 : 3) &&
            actual.statistics.composition_targets_reused == (reuse ? 3 : 0) &&
            actual.statistics.draw_calls == expected.statistics.draw_calls,
            "Composition reuse accounting or draw count differs");
    };
    const auto first = must(renderer->submitFrame(a, target_a));
    const auto second = must(renderer->submitFrame(b, target_a));
    verify(must(renderer->finishFrame(second)), expected_b, true);
    verify(must(renderer->finishFrame(first)), expected_a, false);
    const auto warm = must(renderer->resourceStatistics());
    check(warm.native_resources == 4 && warm.pending_frames == 0 && warm.native_pending_submissions == 0,
        "Composition cache must retain three planes and one glyph texture");
    for (unsigned index = 0; index < 24; ++index) {
        verify(must(renderer->finishFrame(must(renderer->submitFrame(index % 2 ? a : b, target_a)))), index % 2 ? expected_a : expected_b, true);
    }
    const auto steady = must(renderer->resourceStatistics());
    check(steady.native_resources == warm.native_resources && steady.native_resource_bytes == warm.native_resource_bytes,
        "Repeated composition grew the retained native set");
    // Different extents may coexist in the GPU queue; only the most recent set is cached.
    const auto expected_small = render(*reference, a, target_b);
    const auto small = must(renderer->submitFrame(a, target_b));
    const auto large = must(renderer->submitFrame(b, target_a));
    verify(must(renderer->finishFrame(large)), expected_b, false);
    verify(must(renderer->finishFrame(small)), expected_small, false);
    must(renderer->attachSurface({window.handle, initial_surface.width, initial_surface.height}));
    const auto reference_surface = render(*reference, a, initial_surface);
    verify(must(renderer->finishFrame(must(renderer->submitSurfaceFrame(a, clear)))), reference_surface, false);
    const auto old_surface = must(renderer->submitSurfaceFrame(b, clear));
    const auto independent = must(renderer->submitFrame(a, target_a));
    must(renderer->resizeSurface(resized_surface.width, resized_surface.height));
    check(rejected(renderer->finishFrame(old_surface), sdk::ErrorCode::stale_frame), "Resize kept old surface ticket");
    verify(must(renderer->finishFrame(independent)), expected_a, false);
    const auto reference_resized = render(*reference, a, resized_surface);
    verify(must(renderer->finishFrame(must(renderer->submitSurfaceFrame(a, clear)))), reference_resized, false);
    verify(must(renderer->finishFrame(must(renderer->submitSurfaceFrame(a, clear)))), reference_resized, true);
    must(renderer->detachSurface());
    const auto detached = must(renderer->resourceStatistics());
    check(detached.native_resources == 4 && detached.native_pending_submissions == 0,
        "Detached composition surface retained unexpected resources");
    if (!validation) {
        // A 72 MiB nominal set must remain uncached without replacing the bounded set.
        const sdk::OffscreenTarget oversized{2048, 1536, sdk::Format::rgba8_unorm, clear};
        const auto oversized_reference = render(*reference, a, oversized);
        for (unsigned index = 0; index < 2; ++index)
            verify(must(renderer->finishFrame(must(renderer->submitFrame(a, oversized)))), oversized_reference, false);
        const auto after_oversized = must(renderer->resourceStatistics());
        check(after_oversized.native_resources == detached.native_resources && after_oversized.native_resource_bytes == detached.native_resource_bytes,
            "Oversized composition escaped the cache budget");
        const auto pending = must(renderer->submitFrame(a, target_a));
        reference.reset();
        must(renderer->removeDeviceForTesting());
        must(renderer->recoverDevice());
        const auto recovered = must(renderer->resourceStatistics());
        check(recovered.device_generation == detached.device_generation + 1 && recovered.native_resources == 0 &&
            rejected(renderer->finishFrame(pending), sdk::ErrorCode::stale_frame), "Recovery retained earlier composition targets");
        verify(must(renderer->finishFrame(must(renderer->submitFrame(a, target_a)))), expected_a, false);
        verify(must(renderer->finishFrame(must(renderer->submitFrame(b, target_a)))), expected_b, true);
    }
    std::cout << "{\"composition_reuse\":\"passed\",\"adapter\":" << std::quoted(renderer->selection().adapter->name)
              << ",\"validation\":" << std::boolalpha << validation << ",\"pixels_checked\":" << report.pixels
              << ",\"retained_resources\":" << steady.native_resources << ",\"retained_bytes\":" << steady.native_resource_bytes
              << ",\"oversized_and_recovery\":" << !validation << "}\n";
}

void verifyViewportReuse(sdk::AdapterClass kind, bool validation) {
    sdk::Options options;
    options.adapter_class = kind;
    options.validation = validation;
    options.reuse_viewport_textures = true;
    options.enable_device_loss_testing = !validation;
    HiddenWindow window;
    auto renderer = must(sdk::Renderer::create(options));
    constexpr sdk::OffscreenTarget target{64, 48, sdk::Format::rgba8_unorm, {0, 0, 0, 255}};
    must(renderer->attachSurface({window.handle, target.width, target.height}));
    const auto upload = [&](core::RenderColor color) {
        const std::array pixels{color, color, color, color};
        return must(renderer->uploadViewport({2, 2, sdk::Format::rgba8_unorm, 8, std::as_bytes(std::span(pixels))}));
    };
    const auto submit = [&](const sdk::ViewportImage& image) {
        return must(renderer->submitSurfaceFrame({}, target.clear,
            {1., sdk::ViewportLayer{image, {0, 0, target.width, target.height}}}));
    };
    std::uint64_t pixels_checked{};
    const auto verify = [&](sdk::FrameTicket ticket, core::RenderColor expected) {
        const auto result = must(renderer->finishFrame(ticket));
        check(result.width == target.width && result.height == target.height &&
            result.pixels.size() == std::size_t(target.width) * target.height &&
            std::ranges::all_of(result.pixels, [expected](auto pixel) { return pixel == expected; }) &&
            (!validation || result.validation_errors == 0), "Reused viewport changed its immutable image or queued readback");
        pixels_checked += result.pixels.size();
    };
    constexpr core::RenderColor red{201,30,41,255}, green{29,151,62,255}, blue{25,57,211,255};
    auto first = upload(red);
    auto alias = first;
    const auto first_ticket = submit(first);
    first = {};
    auto second = upload(green);
    const auto second_ticket = submit(second);
    second = {};
    auto third = upload(blue);
    const auto third_ticket = submit(third);
    third = {};
    verify(third_ticket, blue);
    verify(second_ticket, green);
    verify(first_ticket, red);
    verify(submit(alias), red);
    alias = {};
    const auto reuse_size = must(renderer->resourceStatistics());
    for (unsigned iteration = 0; iteration < 48; ++iteration) {
        const core::RenderColor color{static_cast<std::uint8_t>(iteration), 14, 37, 255};
        verify(submit(upload(color)), color);
    }
    const auto settled = must(renderer->resourceStatistics());
    check(settled.native_pending_submissions == 0 && settled.native_resources == reuse_size.native_resources &&
        settled.native_resource_bytes == reuse_size.native_resource_bytes, "Same-size uploads grew the retained viewport working set");
    for (unsigned iteration = 0; iteration < 20; ++iteration) {
        const core::RenderColor color{14, static_cast<std::uint8_t>(iteration), 37, 255};
        auto depth = must(renderer->renderDepthViewport({}, {}, {32, 24, sdk::Format::rgba8_unorm, color}));
        verify(submit(depth), color);
        auto geometry = must(renderer->renderViewport({}, {32, 24, sdk::Format::rgba8_unorm, color}));
        verify(submit(geometry), color);
    }
    std::vector<sdk::ViewportImage> held;
    for (unsigned index = 0; index < 15; ++index) held.push_back(upload({static_cast<std::uint8_t>(index), 22, 55, 255}));
    for (unsigned index = 0; index < held.size(); ++index) verify(submit(held[index]), {static_cast<std::uint8_t>(index), 22, 55, 255});
    held.clear();
    const auto bounded = must(renderer->resourceStatistics());
    check(bounded.native_resources == 14 && bounded.pending_frames == 0 && bounded.native_pending_submissions == 0,
        "Viewport cache exceeded twelve retained textures plus two backbuffers");
    // Four 2048x2048 RGBA8 outputs fill the nominal 64 MiB budget. A fifth live
    // output must remain usable but cannot become a retained slot.
    std::vector<sdk::ViewportImage> large;
    for (unsigned index = 0; index < 5; ++index) {
        const core::RenderColor color{static_cast<std::uint8_t>(index), 31, 76, 255};
        large.push_back(must(renderer->renderViewport({}, {2048, 2048, sdk::Format::rgba8_unorm, color})));
    }
    for (unsigned index = 0; index < large.size(); ++index)
        verify(submit(large[index]), {static_cast<std::uint8_t>(index), 31, 76, 255});
    large.clear();
    const auto budget = must(renderer->resourceStatistics());
    check(budget.native_resources == 6 && budget.native_resource_bytes <= 64ULL * 1024 * 1024 + 2 * 65536,
        "Viewport cache exceeded its nominal byte budget or lost a reusable allocation");
    auto old = upload(red);
    if (!validation) {
        const auto generation = bounded.device_generation;
        must(renderer->removeDeviceForTesting());
        must(renderer->recoverDevice());
        const auto recovered = must(renderer->resourceStatistics());
        check(recovered.device_generation == generation + 1 && recovered.native_resources == 2,
            "Device recovery retained cache allocations from the retired device");
        check(rejected(renderer->submitSurfaceFrame({}, target.clear,
            {1., sdk::ViewportLayer{old, {0, 0, target.width, target.height}}}), sdk::ErrorCode::stale_viewport),
            "Recovered renderer sampled a retired viewport image");
        verify(submit(upload(green)), green);
    }
    old = {};
    must(renderer->detachSurface());
    std::cout << "{\"viewport_reuse\":\"passed\",\"adapter\":" << std::quoted(renderer->selection().adapter->name)
              << ",\"validation\":" << std::boolalpha << validation << ",\"pixels_checked\":" << pixels_checked
              << ",\"bounded_resources\":" << bounded.native_resources << "}\n";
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
        if (mode == "--warp-display-preparation") verifyPreparationReuse(sdk::AdapterClass::software, false);
        else if (mode == "--hardware-display-preparation") verifyPreparationReuse(sdk::AdapterClass::hardware, true);
        else if (mode == "--warp-batch-benchmark") benchmarkClippedBatch(sdk::AdapterClass::software);
        else if (mode == "--hardware-batch-benchmark") benchmarkClippedBatch(sdk::AdapterClass::hardware);
        else if (mode == "--warp-command-reuse") verifyCommandReuse(sdk::AdapterClass::software, false);
        else if (mode == "--hardware-command-reuse") verifyCommandReuse(sdk::AdapterClass::hardware, true);
        else if (mode == "--warp-upload-reuse") verifyUploadReuse(sdk::AdapterClass::software, false);
        else if (mode == "--hardware-upload-reuse") verifyUploadReuse(sdk::AdapterClass::hardware, true);
        else if (mode == "--warp-composition-reuse") verifyCompositionReuse(sdk::AdapterClass::software, false);
        else if (mode == "--hardware-composition-reuse") verifyCompositionReuse(sdk::AdapterClass::hardware, true);
        else if (mode == "--warp-viewport-reuse") verifyViewportReuse(sdk::AdapterClass::software, false);
        else if (mode == "--hardware-viewport-reuse") verifyViewportReuse(sdk::AdapterClass::hardware, true);
        else if (mode == "--warp-recover") run(sdk::AdapterClass::software, false, true);
        else if (mode == "--hardware-validation") run(sdk::AdapterClass::hardware, true, false);
        else if (mode == "--hardware-recover") run(sdk::AdapterClass::hardware, false, true);
        else throw std::runtime_error("Use --warp-recover, --hardware-validation, --hardware-recover, --warp-viewport-reuse --hardware-viewport-reuse, --warp-composition-reuse or --hardware-composition-reuse");
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}

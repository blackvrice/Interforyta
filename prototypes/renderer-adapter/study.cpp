#include "sdk_renderer.hpp"
#ifdef GUI_SDK_STUDY_BUILDER
#include "app.hpp"
#endif
#include <algorithm>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iostream>

namespace graphics_ui::sdk_study {
namespace {
namespace json = pc::detail;

void check(bool passed, std::string_view message) {
    if (!passed) throw std::runtime_error(std::string(message));
}

pc::Frame layers(int width, int height) {
    return {"sdk-adapter", 0, "layers", width, height, {}, {
        {"fill_rect", "base", {6, 6, 80, 51}, "#204060"},
        {"push_clip", "panel", {12, 10, 94, 57}},
        {"fill_rect", "overlay", {30, 16, 74, 41}, "#f0204080"},
        {"image", "icon-left", {18, 21, 21, 18}, "#ffffff", "icon"},
        {"push_clip", "inner", {22, 18, 66, 25}},
        {"text", "label", {26, 19, 74, 24}, "#ffffff", "UI \xed\x95\x9c\xea\xb8\x80"},
        {"fill_rect", "overlay-inner", {57, 29, 29, 9}, "#18c07080"},
        {"pop_clip", "inner"},
        {"image", "icon-right", {81, 45, 33, 16}, "#ffffff", "icon"},
        {"pop_clip", "panel"},
        {"fill_rect", "tag", {105, 8, 15, 14}, "#f0b020"},
    }};
}

const std::map<std::string, Bitmap> images{
    {"icon", {3, 2, {{220, 190, 30, 255}, {255, 64, 64, 0}, {30, 220, 210, 128},
                     {30, 100, 240, 255}, {90, 220, 70, 160}, {220, 90, 230, 255}}}},
};

void check_layers(const DrawPlan& plan) {
    check(plan.images == 2 && plan.hangul == 2 && plan.glyphs >= 4 && plan.glyph_pixels > 50, "DirectWrite and image atlas evidence");
    check(plan.batches.size() == 6 && plan.quads.size() > plan.batches.size(), "Ordered batch merging");
    check(plan.batches[1].count == 12 && plan.batches[2].page == Page::glyph &&
          plan.batches[3].page == Page::color && plan.batches[4].page == Page::color,
          "Painter order preserved across alpha and glyph pages");
    const auto old = plan.quads[2].source;
    const auto repeated = plan.quads[plan.quads.size() - 2].source;
    check(old.x == repeated.x && old.y == repeated.y && old.width == 3 && old.height == 2, "Image reuses its atlas entry");
    const auto clip = plan.batches[2].clip;
    check(clip.x == 22 && clip.y == 18 && clip.width == 66 && clip.height == 25, "Nested clip intersection");
}

unsigned rejected_plans() {
    unsigned count{};
    auto reject = [&](pc::Frame invalid) {
        try { (void)prepare(invalid, images); }
        catch (const std::invalid_argument&) { ++count; return; }
        throw std::runtime_error("Invalid UI command accepted");
    };
    auto invalid = layers(131, 79);
    invalid.paint.insert(invalid.paint.begin(), {"pop_clip"});
    reject(invalid);
    invalid = layers(131, 79);
    invalid.paint.pop_back();
    invalid.paint.pop_back();
    reject(invalid);
    invalid = layers(131, 79);
    invalid.paint[3].text = "bad-image";
    reject(invalid);
    invalid = layers(131, 79);
    invalid.paint[2].color = "#123xyz";
    reject(invalid);
    invalid = layers(131, 79);
    invalid.paint[5].text = "\xff";
    reject(invalid);
    invalid = layers(131, 79);
    invalid.paint.clear();
    for (int i = 0; i < 241; ++i) {
        invalid.paint.push_back({"push_clip", "limit", {i % 2, 0, 12, 12}});
        invalid.paint.push_back({"fill_rect", "limit", {0, 0, 20, 20}, "#ffffff"});
        invalid.paint.push_back({"pop_clip"});
    }
    reject(invalid);
    return count;
}

std::string hash(const Bitmap& bitmap) {
    std::uint64_t value = 14695981039346656037ull;
    for (const auto& pixel : bitmap.pixels) for (const auto channel : pixel) {
        value ^= channel;
        value *= 1099511628211ull;
    }
    char text[16];
    constexpr std::string_view digits = "0123456789abcdef";
    for (auto i = sizeof(text); i > 0; --i) {
        text[i - 1] = digits[value & 15];
        value >>= 4;
    }
    return {text, sizeof(text)};
}

struct FrameProof {
    std::string_view name;
    int width{}, height{};
    unsigned quads{}, batches{}, glyphs{}, hangul{}, glyph_pixels{}, images{}, blended_pixels{}, rgb_differences{}, max_delta{}, row_pitch{};
    std::string gpu_hash, mock_hash;
};

void sentinel(const Bitmap& bitmap, int x, int y, const Pixel& expected) {
    const auto& pixel = bitmap.pixels.at(std::size_t(y) * bitmap.width + x);
    check(pixel == expected, "Hand-calculated geometry, scissor, texture or alpha sentinel differs");
}

FrameProof compare(std::string_view name, const DrawPlan& plan, const Readback& submitted, const Bitmap& pixels) {
    const auto expected = mock(plan);
    check(pixels.width == plan.width && pixels.height == plan.height && pixels.pixels.size() == expected.bitmap.pixels.size(),
          "Rendered bitmap size differs");
    FrameProof proof{name, plan.width, plan.height, static_cast<unsigned>(plan.quads.size()),
                     static_cast<unsigned>(plan.batches.size()), plan.glyphs, plan.hangul, plan.glyph_pixels, plan.images};
    proof.row_pitch = submitted.footprint.rowPitch;
    proof.gpu_hash = hash(pixels);
    proof.mock_hash = hash(expected.bitmap);
    for (std::size_t i = 0; i < pixels.pixels.size(); ++i) {
        if (expected.blended[i]) ++proof.blended_pixels;
        for (int c = 0; c < 4; ++c) {
            const unsigned delta = std::abs(int(pixels.pixels[i][c]) - int(expected.bitmap.pixels[i][c]));
            if (delta > unsigned(c < 3 && expected.blended[i])) {
                throw std::runtime_error("RGBA mismatch " + std::string(name) + " at " + std::to_string(i % plan.width) + "," +
                    std::to_string(i / plan.width) + " channel " + std::to_string(c) + " expected " +
                    std::to_string(expected.bitmap.pixels[i][c]) + " found " + std::to_string(pixels.pixels[i][c]));
            }
            if (delta) ++proof.rgb_differences;
            proof.max_delta = std::max(proof.max_delta, delta);
        }
    }
    return proof;
}

void write_rgba(const std::string& path, const Bitmap& bitmap) {
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char*>(bitmap.pixels.data()), static_cast<std::streamsize>(bitmap.pixels.size() * sizeof(Pixel)));
    if (!out) throw std::runtime_error("Write RGBA evidence failed");
}

void write_frame(const FrameProof& frame) {
    auto& out = std::cout;
    out << "{\"name\":";
    json::string(out, frame.name);
    out << ",\"width\":" << frame.width << ",\"height\":" << frame.height << ",\"quads\":" << frame.quads
        << ",\"batches\":" << frame.batches << ",\"glyphs\":" << frame.glyphs << ",\"hangul\":" << frame.hangul
        << ",\"glyph_pixels\":" << frame.glyph_pixels << ",\"images\":" << frame.images
        << ",\"blended_pixels\":" << frame.blended_pixels << ",\"rgb_differences\":" << frame.rgb_differences
        << ",\"max_delta\":" << frame.max_delta << ",\"row_pitch\":" << frame.row_pitch << ",\"gpu_fnv1a64\":";
    json::string(out, frame.gpu_hash);
    out << ",\"mock_fnv1a64\":";
    json::string(out, frame.mock_hash);
    out << '}';
}

template<class Work>
void fails_with(Work&& action, gfx::ErrorCode code, std::string_view label) {
    try { action(); } catch (const SdkFailure& err) { if (err.code == code) return; throw; }
    throw std::runtime_error(std::string(label) + " should fail");
}

gfx::ResourceStatistics released(gfx::Device& device) {
    require(device.queue().waitIdle(), "Wait for UI queue idle");
    const auto stats = require(device.resourceStatistics(), "Inspect SDK resource ownership");
    check(!stats.trackedObjects && !stats.uniqueResources && !stats.pendingSubmissions && !stats.pendingObjectReferences &&
          !stats.resourceAllocationBytes, "SDK resources must be released after fence and application release");
    return stats;
}

struct BudgetQuery {
    gfx::Result<gfx::MemoryBudget> result;
    std::int64_t host_ns;
};

struct BudgetSnapshot {
    std::string_view stage;
    gfx::ResourceStatistics resources;
    BudgetQuery local, non_local;
};

BudgetQuery budget_query(gfx::Device& device, gfx::MemorySegment segment) {
    const auto begin = std::chrono::steady_clock::now();
    auto result = device.queryMemoryBudget(segment);
    const auto elapsed = std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - begin);
    check(!result || (result->adapterId == device.caps().adapterId && result->segment == segment),
          "OS memory budget returned a different adapter or segment");
    return {std::move(result), elapsed.count()};
}

void write_budget_query(std::ostream& out, const BudgetQuery& query) {
    const auto& result = query.result;
    out << "{\"query_host_ns\":" << query.host_ns << ",\"budget\":";
    if (result) {
        out << "{\"budget_bytes\":" << result->budgetBytes << ",\"usage_bytes\":" << result->usageBytes
            << ",\"available_for_reservation_bytes\":" << result->availableForReservationBytes
            << ",\"reservation_bytes\":" << result->reservationBytes << "},\"error\":null}";
        return;
    }
    const auto& error = result.error();
    out << "null,\"error\":{\"status\":\"" << (error.code == gfx::ErrorCode::Unsupported ? "unsupported" : "error")
        << "\",\"native_code\":" << error.nativeCode << ",\"message\":";
    json::string(out, error.message);
    out << "}}";
}

void write_budget_snapshot(std::ostream& out, const BudgetSnapshot& snapshot) {
    out << "{\"stage\":";
    json::string(out, snapshot.stage);
    out << ",\"sdk_allocation_bytes\":" << snapshot.resources.resourceAllocationBytes
        << ",\"sdk_unique_resources\":" << snapshot.resources.uniqueResources
        << ",\"sdk_pending_submissions\":" << snapshot.resources.pendingSubmissions << ",\"local\":";
    write_budget_query(out, snapshot.local);
    out << ",\"non_local\":";
    write_budget_query(out, snapshot.non_local);
    out << '}';
}

int run(std::string_view mode, const std::string& rgba_path, bool measure_budget) {
    const bool recovery = mode == "recover-warp";
    gfx::DeviceDesc choices{};
    choices.softwareAdapter = mode == "warp" || recovery;
    choices.validation = mode == "validation";
    choices.enableDeviceLossTesting = recovery;
    check(mode == "hardware" || choices.softwareAdapter || choices.validation, "Unknown SDK renderer study mode");
    Renderer renderer(choices);
    const auto caps = renderer.device().caps();
    check(caps.backend == gfx::Backend::D3D12 && caps.softwareAdapter == choices.softwareAdapter, "Wrong SDK backend or adapter type");
    check(!recovery || (caps.deviceLossInjection && caps.deviceRecovery), "WARP device removal and recovery must be available");

    std::vector<BudgetSnapshot> budgets;
    const auto budget_at = [&](std::string_view stage, std::optional<gfx::ResourceStatistics> resources = std::nullopt) {
        if (!measure_budget) return;
        auto& device = renderer.device();
        if (!resources)
            resources = require(device.resourceStatistics(), "Inspect SDK resources for memory sample");
        budgets.push_back({stage, *resources, budget_query(device, gfx::MemorySegment::Local),
                           budget_query(device, gfx::MemorySegment::NonLocal)});
    };
    budget_at("device-ready");

    const auto initial = prepare(layers(131, 79), images);
    const auto resized = prepare(layers(113, 61), images);
    check_layers(initial);
    check_layers(resized);
    unsigned in_flight{};
    std::vector<FrameProof> proofs;
    {
        const auto first = renderer.submit(initial);
        const auto next = renderer.submit(resized);
        in_flight = 2;
        budget_at("layered-submitted");
        check(first.fence.device == next.fence.device && first.fence.value < next.fence.value, "Independent ordered SDK fences");
        check(first.footprint.rowPitch > first.footprint.rowBytes && next.footprint.rowPitch > next.footprint.rowBytes,
              "Test exercises padded readback rows");
        const auto first_pixels = renderer.finish(first);
        proofs.push_back(compare("layered", initial, first, first_pixels));
        sentinel(first_pixels, 2, 3, background);
        sentinel(first_pixels, 11, 11, {32, 64, 96, 255});
        sentinel(first_pixels, 34, 16, {136, 48, 80, 128});
        sentinel(first_pixels, 19, 22, {220, 190, 30, 255});
        sentinel(first_pixels, 26, 21, {32, 64, 96, 255});
        sentinel(first_pixels, 110, 10, {240, 176, 32, 255});
        sentinel(first_pixels, 106, 51, background);
        if (!rgba_path.empty()) write_rgba(rgba_path, first_pixels);
        proofs.push_back(compare("resized", resized, next, renderer.finish(next)));
    }
    budget_at("layered-released", released(renderer.device()));

    const auto rejected = rejected_plans();
    {
        const auto retry = renderer.submit(initial);
        proofs.push_back(compare("retry", initial, retry, renderer.finish(retry)));
        check(proofs.back().gpu_hash == proofs.front().gpu_hash, "Retry reproduces the initial GPU bitmap");
    }
    {
        const auto clear = prepare({"sdk-adapter", 0, "clear", 17, 9}, images);
        const auto submitted = renderer.submit(clear);
        proofs.push_back(compare("clear", clear, submitted, renderer.finish(submitted)));
    }
#ifdef GUI_SDK_STUDY_BUILDER
    {
        using namespace cpp_builder;
        State<Settings> model(Settings{});
        auto view = settings_view(model);
        const auto frame = view.frame("settings", 0, "initial", authoring_input::settings_width, authoring_input::settings_height);
        const auto builder = prepare(frame, {});
        check(builder.quads.size() >= 10 && builder.glyphs >= 10, "Live Builder frame has geometry and text");
        const auto submitted = renderer.submit(builder);
        budget_at("builder-submitted");
        proofs.push_back(compare("builder-settings", builder, submitted, renderer.finish(submitted)));
    }
#endif
    std::optional<double> gpu_render_ms;
    if (caps.timestampQueries) {
        const auto timed = renderer.submit(initial, true);
        proofs.push_back(compare("timestamp-pass", initial, timed, renderer.finish(timed)));
        check(proofs.back().gpu_hash == proofs.front().gpu_hash, "Timestamp instrumentation preserves the UI bitmap");
        gpu_render_ms = require(timed.timestamp_source->elapsedGpuMilliseconds(), "Read elapsed GPU render pass time");
        check(std::isfinite(*gpu_render_ms) && *gpu_render_ms >= 0.0, "GPU timestamp is not a finite duration");
    }
    released(renderer.device());

    if (recovery) {
        const auto stale = renderer.submit(initial);
        require(renderer.device().removeForTesting(), "Remove WARP device for test");
        fails_with([&] { (void)renderer.finish(stale); }, gfx::ErrorCode::DeviceLost, "Readback from removed device");
        renderer.recover();
        check(renderer.device().caps().adapterId == caps.adapterId && renderer.device().caps().softwareAdapter,
              "Recovered device keeps adapter selection");
        fails_with([&] { (void)renderer.finish(stale); }, gfx::ErrorCode::WrongDevice, "Fence from old generation");
        fails_with([&] { (void)require(stale.buffer->read(0, 4), "Read old buffer"); }, gfx::ErrorCode::DeviceLost, "Old readback buffer");
        const auto fresh = renderer.submit(initial);
        check(fresh.fence.device != stale.fence.device, "Recovery creates a fresh device generation");
        proofs.push_back(compare("recovered", initial, fresh, renderer.finish(fresh)));
        check(proofs.back().gpu_hash == proofs.front().gpu_hash, "Device recovery recreates identical UI pixels");
    }
    const auto final_stats = released(renderer.device());
    budget_at("study-released", final_stats);
    std::optional<std::uint64_t> errors;
    if (choices.validation) {
        errors = require(renderer.device().validationErrorCount(), "Inspect D3D12 validation");
        check(*errors == 0, "D3D12 validation errors observed");
    }

    auto& out = std::cout;
    out << "{\"schema_version\":1,\"mode\":";
    json::string(out, mode);
    out << ",\"backend\":\"D3D12\",\"adapter\":";
    json::string(out, caps.adapterName);
    out << ",\"adapter_id\":";
    json::string(out, std::to_string(caps.adapterId.value));
    out << ",\"sdk_fingerprint\":";
    json::string(out, gfx::buildFingerprint());
    out << ",\"software\":" << (caps.softwareAdapter ? "true" : "false")
        << ",\"recovery_verified\":" << (recovery ? "true" : "false")
        << ",\"submitted_before_wait\":" << in_flight << ",\"rejected_plans\":" << rejected
        << ",\"resources_after_release\":" << final_stats.uniqueResources
        << ",\"pending_after_release\":" << final_stats.pendingSubmissions << ",\"validation_errors\":";
    if (errors) out << *errors; else out << "null";
    out << ",\"timestamp_queries\":" << (caps.timestampQueries ? "true" : "false") << ",\"gpu_render_pass_ms\":";
    if (gpu_render_ms) out << *gpu_render_ms; else out << "null";
    out << ",\"frames\":";
    json::array(out, proofs, write_frame);
    if (measure_budget) {
        out << ",\"memory_budget\":{\"scope\":\"d3d12-process-adapter-node0\",\"snapshots\":";
        json::array(out, budgets, [&](const auto& snapshot) { write_budget_snapshot(out, snapshot); });
        out << '}';
    }
    out << "}\n";
    return out ? 0 : 1;
}
} // namespace
} // namespace graphics_ui::sdk_study

int main(int argc, char** argv) try {
    if (argc < 2) throw std::invalid_argument("Usage: gui_sdk_renderer_study <mode> [--rgba <path>] [--memory-budget]");
    std::string rgba_path;
    bool measure_budget = false;
    for (int i = 2; i < argc; ++i) {
        const std::string_view option = argv[i];
        if (option == "--rgba" && rgba_path.empty() && i + 1 < argc)
            rgba_path = argv[++i];
        else if (option == "--memory-budget" && !measure_budget)
            measure_budget = true;
        else
            throw std::invalid_argument("Unexpected SDK renderer study argument: " + std::string(option));
    }
    return graphics_ui::sdk_study::run(argv[1], rgba_path, measure_budget);
} catch (const std::exception& error) {
    std::cerr << "SDK UI renderer study failed: " << error.what() << '\n';
    return 1;
}

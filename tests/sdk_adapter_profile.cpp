#include <graphics-ui/sdk/renderer.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <stdexcept>

namespace {
namespace core = graphics_ui::core;
namespace sdk = graphics_ui::sdk;

constexpr std::size_t tile_count = 12;
constexpr std::uint32_t tile_width = 24;
constexpr sdk::OffscreenTarget target{tile_width * tile_count, 96, sdk::Format::rgba8_unorm, {12, 29, 61, 91}};

template<class T>
T must(sdk::Result<T> result) {
    if (!result) throw std::runtime_error(result.error().message);
    return std::move(*result);
}

struct Scene {
    Scene() {
        auto tree = core::ComponentTree::create().value();
        std::vector<core::ComponentSpec> specs{{std::nullopt, 1, 0}};
        for (std::size_t tile = 0; tile < tile_count; ++tile) specs.push_back({0, 2, tile + 1});
        (void)tree->commit(specs).value();
        const auto snapshot = tree->snapshot().value();
        core::LayoutStyle root;
        root.kind = core::LayoutKind::row;
        root.preferred_width = target.width;
        root.preferred_height = target.height;
        core::LayoutStyle tile;
        tile.preferred_width = tile_width;
        tile.preferred_height = 76;
        std::vector<core::LayoutNode> layout{{snapshot.components.front().handle, root, {}}};
        for (std::size_t index = 1; index < snapshot.components.size(); ++index)
            layout.push_back({snapshot.components[index].handle, tile, {}});
        frame = core::arrangeLayout(core::measureLayout(snapshot, layout).value()).value();
    }

    core::DisplayList list(bool edited) const {
        constexpr core::RenderColor background{55, 143, 193, 163}, caption{230, 248, 173}, highlight{213, 85, 39, 104};
        std::array<std::array<core::DrawCommand, 3>, tile_count> commands;
        std::array<core::RenderNode, tile_count> nodes;
        for (std::size_t tile = 0; tile < tile_count; ++tile) {
            const bool edit_tile = edited && tile == tile_count - 1;
            commands[tile] = {core::FillRect{{-2, 2, 28, 60}, background},
                core::DrawText{{2, 12, 20, 24}, 1, 12, edit_tile ? "IX" : "UI", caption},
                core::FillRect{{3, 35, 18, 30}, highlight}};
            nodes[tile] = {frame.boxes()[tile + 1].component, true, commands[tile]};
        }
        return core::buildDisplayList(frame, nodes).value();
    }

    core::LayoutFrame frame;
};

void profile(sdk::AdapterClass kind, const std::filesystem::path& output) {
    if (std::filesystem::exists(output)) throw std::runtime_error("Use a new path for the profile pixel stream");
    std::ofstream pixels(output, std::ios::binary);
    pixels.exceptions(std::ios::failbit | std::ios::badbit);
    auto adapters = must(sdk::enumerateAdapters(sdk::Backend::d3d12));
    const auto adapter = std::ranges::find(adapters, kind, &sdk::AdapterInfo::kind);
    if (adapter == adapters.end()) throw std::runtime_error("Expected adapter class was not found");
    sdk::Options options;
    options.adapter_class = kind;
    options.exact_adapter = adapter->id;
    const auto renderer = must(sdk::Renderer::create(options));
    if (auto font = renderer->registerFont(1, "Segoe UI"); !font) throw std::runtime_error(font.error().message);
    const Scene scene;
    const auto original = scene.list(false);
    const auto rebuilt = scene.list(false);
    const auto edited = scene.list(true);
    std::cout << "{\"adapter\":" << std::quoted(adapter->name) << ",\"adapter_id\":" << adapter->id.value
              << ",\"sdk_fingerprint\":" << std::quoted(renderer->selection().sdk_fingerprint)
              << ",\"width\":" << target.width << ",\"height\":" << target.height << "}\n";
    const auto frame = [&](std::string_view workload, const core::DisplayList& list, sdk::OffscreenTarget requested) {
        const auto start = std::chrono::steady_clock::now();
        const auto rendered = must(renderer->render(list, requested));
        const auto elapsed = std::chrono::steady_clock::now() - start;
        const auto* image = std::get_if<sdk::OffscreenImage>(&rendered);
        if (!image || image->tree_revision != list.treeRevision() || image->validation_errors ||
            image->pixels.size() != std::size_t(requested.width) * requested.height)
            throw std::runtime_error("Unexpected profile image dimensions, revision, route or validation");
        const auto raw = std::as_bytes(std::span(image->pixels));
        pixels.write(reinterpret_cast<const char*>(raw.data()), static_cast<std::streamsize>(raw.size()));
        const auto& stats = image->statistics;
        std::cout << "{\"workload\":" << std::quoted(workload)
                  << ",\"elapsed_ns\":" << std::chrono::duration_cast<std::chrono::nanoseconds>(elapsed).count()
                  << ",\"draw_calls\":" << stats.draw_calls << ",\"scissor_calls\":" << stats.scissor_calls
                  << ",\"geometry_upload_bytes\":" << stats.geometry_upload_bytes
                  << ",\"texture_upload_bytes\":" << stats.texture_upload_bytes << ",\"readback_bytes\":" << stats.readback_bytes
                  << ",\"submissions\":" << stats.submissions << ",\"glyph_atlas_reused\":" << stats.glyph_atlas_reused
                  << ",\"offscreen_cache_hit\":" << stats.offscreen_cache_hit << "}\n";
    };
    constexpr std::size_t samples = 12;
    frame("cold", original, target);
    for (std::size_t index = 0; index < samples; ++index)
        frame("repeat", index % 2 ? original : rebuilt, target);
    auto other_clear = target;
    other_clear.clear = {61, 20, 142, 73};
    for (std::size_t index = 0; index < samples; ++index)
        frame("clear_change", original, index % 2 ? target : other_clear);
    for (std::size_t index = 0; index < samples; ++index)
        frame("content_change", index % 2 ? original : edited, target);
    pixels.close();
}
} // namespace

int main(int argc, char** argv) {
    try {
        const auto mode = argc == 3 ? std::string_view(argv[1]) : std::string_view{};
        if (mode == "--warp") profile(sdk::AdapterClass::software, argv[2]);
        else if (mode == "--hardware") profile(sdk::AdapterClass::hardware, argv[2]);
        else throw std::runtime_error("Usage: gui_sdk_adapter_profile (--warp|--hardware) new-output.rgba");
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}

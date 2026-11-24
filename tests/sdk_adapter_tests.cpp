#include <graphics-ui/sdk/renderer.hpp>

#include <algorithm>
#include <array>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string_view>
#include <thread>
#include <utility>

namespace {
namespace core = graphics_ui::core;
namespace sdk = graphics_ui::sdk;

constexpr core::RenderColor clear{17, 33, 65, 3}, red{201, 21, 17}, green{7, 149, 57}, blue{13, 43, 217};
constexpr sdk::OffscreenTarget target{17, 11, sdk::Format::rgba8_unorm, clear};

void check(bool condition, const char* reason) {
    if (!condition) throw std::runtime_error(reason);
}

template<class T>
T must(sdk::Result<T> result) {
    if (!result) throw std::runtime_error(result.error().message);
    return std::move(*result);
}

template<class T>
bool rejected(const sdk::Result<T>& result, sdk::ErrorCode code) {
    return !result && result.error().code == code;
}

struct Scene {
    Scene() {
        auto tree = core::ComponentTree::create().value();
        const std::array<core::ComponentSpec, 4> spec{{
            {std::nullopt, 1, 0}, {0, 2, 1}, {0, 2, 2}, {0, 2, 3},
        }};
        check(tree->commit(spec) == 1, "Scene did not mount");
        const auto snapshot = tree->snapshot().value();
        root = snapshot.components[0].handle;
        tile = snapshot.components[2].handle;
        overlay = snapshot.components[3].handle;
        const auto layout = [&](std::size_t index, core::LayoutKind kind, double width, double height) {
            core::LayoutStyle style;
            style.kind = kind;
            style.preferred_width = width;
            style.preferred_height = height;
            return core::LayoutNode{snapshot.components[index].handle, style, {}};
        };
        const std::array nodes{layout(0, core::LayoutKind::row, 17, 11), layout(1, core::LayoutKind::leaf, 4, 1),
            layout(2, core::LayoutKind::leaf, 7, 6), layout(3, core::LayoutKind::leaf, 3, 4)};
        frame = core::arrangeLayout(core::measureLayout(snapshot, nodes).value()).value();
    }

    core::DisplayList opaque() const {
        const std::array<core::DrawCommand, 1> background{core::FillRect{{2, 1, 13, 8}, red}};
        const std::array<core::DrawCommand, 1> clipped{core::FillRect{{-3, 2, 14, 6}, green}};
        const std::array<core::DrawCommand, 3> over{core::FillRect{{-3, 0, 12, 3}, blue},
            core::FillRect{{0, 1, 3, 2}, {255, 35, 0, 0}}, core::DrawText{{200, 0, 3, 3}, 1, 12, "offscreen", red}};
        const std::array nodes{core::RenderNode{overlay, false, over}, core::RenderNode{root, false, background},
            core::RenderNode{tile, true, clipped}};
        return core::buildDisplayList(frame, nodes).value();
    }

    core::DisplayList with(core::DrawCommand draw) const {
        const std::array draws{std::move(draw)};
        return core::buildDisplayList(frame, std::array{core::RenderNode{root, false, draws}}).value();
    }

    core::LayoutFrame frame;
    core::ComponentHandle root, tile, overlay;
};

void mockContracts() {
    sdk::Options options;
    options.backend = sdk::Backend::metal;
    check(rejected(sdk::enumerateAdapters(options.backend), sdk::ErrorCode::unsupported_backend) &&
          rejected(sdk::Renderer::create(options), sdk::ErrorCode::unsupported_backend), "Unavailable backend was accepted implicitly");
    options.fallback = sdk::Fallback::mock;
    const auto renderer = must(sdk::Renderer::create(options));
    const auto& selection = renderer->selection();
    check(selection.route == sdk::Route::mock && !selection.adapter && !selection.capabilities.rgba8_offscreen &&
          !selection.capabilities.opaque_integer_rectangles && selection.fallback_reason &&
          selection.fallback_reason->code == sdk::ErrorCode::unsupported_backend && selection.sdk_fingerprint.size() == 64,
          "Mock route was reported as a GPU capability");

    const auto list = Scene{}.opaque();
    core::MockRenderer reference;
    check(reference.replay(list).has_value(), "Core reference replay failed");
    const auto fallback = must(renderer->render(list, target));
    const auto* output = std::get_if<sdk::MockOutput>(&fallback);
    check(output && output->recording.treeRevision() == list.treeRevision() && output->recording.draws().size() == 3 &&
          std::ranges::equal(output->recording.draws(), reference.recording()->draws()) &&
          output->reason.code == sdk::ErrorCode::unsupported_backend, "Mock fallback lost commands or its reason");

    auto invalid = target;
    invalid.width = 0;
    check(rejected(renderer->render(list, invalid), sdk::ErrorCode::invalid_argument), "Mock accepted an invalid target");
    bool wrong_thread{};
    std::thread worker([&] { wrong_thread = rejected(renderer->render(list, target), sdk::ErrorCode::wrong_thread); });
    worker.join();
    check(wrong_thread, "An off-thread render was accepted");
    options.surface = sdk::SurfaceKind::presentation;
    check(rejected(sdk::Renderer::create(options), sdk::ErrorCode::unsupported_target), "Mock substituted for presentation");
    options.surface = sdk::SurfaceKind::offscreen;
    options.validation = true;
    check(rejected(sdk::Renderer::create(options), sdk::ErrorCode::unsupported_backend), "Mock substituted for requested validation");
    options.validation = false;
    options.exact_adapter = sdk::AdapterId{sdk::Backend::metal, 9};
    check(rejected(sdk::Renderer::create(options), sdk::ErrorCode::unsupported_backend), "Mock replaced an exact adapter request");
    options.exact_adapter = sdk::AdapterId{sdk::Backend::d3d12, 9};
    check(rejected(sdk::Renderer::create(options), sdk::ErrorCode::invalid_argument), "Foreign backend identity was accepted");
    std::cout << "{\"route\":\"mock\",\"sdk_fingerprint\":" << std::quoted(selection.sdk_fingerprint)
              << ",\"recorded_draws\":3,\"unsupported_backend\":true,\"thread_affinity\":true}\n";
}

std::size_t verifyPixels(sdk::Renderer& renderer, const core::DisplayList& list, sdk::OffscreenTarget requested, bool empty,
                         bool validation) {
    const auto output = must(renderer.render(list, requested));
    const auto* image = std::get_if<sdk::OffscreenImage>(&output);
    check(image && image->width == requested.width && image->height == requested.height &&
          image->tree_revision == list.treeRevision() && image->pixels.size() == std::size_t(requested.width) * requested.height,
          "GPU result dimensions, revision or byte count differed");
    check(validation ? image->validation_errors == 0 : !image->validation_errors, "Unexpected D3D12 validation result");
    for (std::uint32_t y = 0; y < requested.height; ++y) {
        for (std::uint32_t x = 0; x < requested.width; ++x) {
            auto expected = clear;
            if (!empty) {
                if (x >= 2 && x < 15 && y >= 1 && y < 9) expected = red;
                if (x >= 4 && x < 11 && y >= 2 && y < 6) expected = green;
                if (x >= 8 && y < 3) expected = blue;
            }
            if (image->pixels[std::size_t(y) * requested.width + x] != expected)
                throw std::runtime_error("Wrong RGBA pixel at " + std::to_string(x) + "," + std::to_string(y));
        }
    }
    return image->pixels.size();
}

void gpuContracts(sdk::AdapterClass kind, bool validation) {
    const auto candidates = must(sdk::enumerateAdapters(sdk::Backend::d3d12));
    const auto adapter = std::ranges::find(candidates, kind, &sdk::AdapterInfo::kind);
    check(adapter != candidates.end(), "No enumerated adapter of the required class");
    sdk::Options options;
    options.adapter_class = kind;
    options.exact_adapter = adapter->id;
    options.validation = validation;
    const auto renderer = must(sdk::Renderer::create(options));
    const auto& selection = renderer->selection();
    check(selection.route == sdk::Route::d3d12 && selection.adapter && selection.adapter->id == adapter->id &&
          selection.adapter->kind == kind && selection.capabilities.opaque_integer_rectangles &&
          selection.capabilities.rgba8_offscreen && !selection.fallback_reason && selection.sdk_fingerprint.size() == 64,
          "Exact adapter or capability negotiation failed");
    auto unknown = options;
    unknown.fallback = sdk::Fallback::mock;
    while (std::ranges::find(candidates, *unknown.exact_adapter, &sdk::AdapterInfo::id) != candidates.end())
        ++unknown.exact_adapter->value;
    check(rejected(sdk::Renderer::create(unknown), sdk::ErrorCode::adapter_not_found), "Missing exact id selected a fallback");
    auto wrong_class = options;
    wrong_class.adapter_class = kind == sdk::AdapterClass::hardware ? sdk::AdapterClass::software : sdk::AdapterClass::hardware;
    check(rejected(sdk::Renderer::create(wrong_class), sdk::ErrorCode::adapter_not_found), "Exact adapter bypassed requested class");

    const Scene scene;
    const auto list = scene.opaque();
    const auto text = scene.with(core::DrawText{{1, 1, 2, 2}, 3, 12, "Label", red});
    const auto alpha = scene.with(core::FillRect{{1, 1, 2, 2}, {20, 32, 64, 128}});
    const auto fractional = scene.with(core::FillRect{{0.5, 1, 2, 2}, red});
    auto bgra = target;
    bgra.format = sdk::Format::bgra8_unorm;
    check(rejected(renderer->render(text, target), sdk::ErrorCode::unsupported_command) &&
          rejected(renderer->render(alpha, target), sdk::ErrorCode::unsupported_command) &&
          rejected(renderer->render(fractional, target), sdk::ErrorCode::unsupported_command) &&
          rejected(renderer->render(list, bgra), sdk::ErrorCode::unsupported_target), "Unsupported GPU commands or format were accepted");
    std::size_t pixels{};
    pixels += verifyPixels(*renderer, list, target, false, validation);
    pixels += verifyPixels(*renderer, list, {13, 7, sdk::Format::rgba8_unorm, clear}, false, validation);
    pixels += verifyPixels(*renderer, core::DisplayList{}, target, true, validation);

    if (!validation) {
        options.fallback = sdk::Fallback::mock;
        options.exact_adapter.reset();
        const auto mixed = must(sdk::Renderer::create(options));
        check(mixed->selection().adapter && mixed->selection().adapter->id == adapter->id,
              "Default selection did not choose the first adapter in the requested class");
        const auto glyphs = must(mixed->render(text, target));
        const auto format = must(mixed->render(list, bgra));
        const auto* mock = std::get_if<sdk::MockOutput>(&glyphs);
        const auto* mock_format = std::get_if<sdk::MockOutput>(&format);
        check(mock && mock->recording.draws().size() == 1 && mock->reason.code == sdk::ErrorCode::unsupported_command &&
              mock_format && mock_format->reason.code == sdk::ErrorCode::unsupported_target &&
              mixed->selection().route == sdk::Route::d3d12, "Explicit per-frame fallback did not preserve route and reason");
        pixels += verifyPixels(*mixed, list, target, false, false);
    }
    std::cout << "{\"route\":\"d3d12\",\"adapter\":" << std::quoted(selection.adapter->name)
              << ",\"adapter_id\":" << selection.adapter->id.value << ",\"software\":"
              << (kind == sdk::AdapterClass::software ? "true" : "false") << ",\"sdk_fingerprint\":"
              << std::quoted(selection.sdk_fingerprint) << ",\"validation_errors\":" << (validation ? "0" : "null")
              << ",\"pixels_checked\":" << pixels << "}\n";
}
} // namespace

int main(int argc, char** argv) {
    try {
        const auto mode = argc == 2 ? std::string_view(argv[1]) : std::string_view{};
        if (mode == "--mock") mockContracts();
        else if (mode == "--warp") gpuContracts(sdk::AdapterClass::software, false);
        else if (mode == "--hardware" || mode == "--validation") gpuContracts(sdk::AdapterClass::hardware, mode == "--validation");
        else throw std::runtime_error("Use --mock, --warp, --hardware or --validation");
    } catch (const std::exception& failure) {
        std::cerr << failure.what() << '\n';
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}

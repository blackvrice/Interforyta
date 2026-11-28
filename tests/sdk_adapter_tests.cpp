#include <graphics-ui/sdk/renderer.hpp>

#ifdef _WIN32
#include "../prototypes/renderer-adapter/draw_plan.hpp"
#endif

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <limits>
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

void must(sdk::Result<void> result) {
    if (!result) throw std::runtime_error(result.error().message);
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

struct ReferenceLayer {
    double left, top, right, bottom;
    core::RenderColor color;
};

constexpr std::array composition_layers{
    ReferenceLayer{0.5, 0.5, 10, 6.25, {184, 22, 80, 128}},
    ReferenceLayer{0.75, 1.5, 7.25, 6, {15, 141, 53, 96}},
    ReferenceLayer{4.5, 2.25, 7.25, 5.25, {225, 109, 11, 64}},
    ReferenceLayer{6, 3, 7.25, 4.75, {68, 17, 181, 255}},
    ReferenceLayer{6, 3, 10.5, 6.75, {20, 225, 173, 160}},
};

core::DisplayList compositionList(bool opaque) {
    auto tree = core::ComponentTree::create().value();
    const std::array<core::ComponentSpec, 5> spec{{
        {std::nullopt, 1, 0}, {0, 2, 1}, {1, 3, 1}, {1, 3, 2}, {0, 2, 2},
    }};
    check(tree->commit(spec) == 1, "Composition scene did not mount");
    const auto snapshot = tree->snapshot().value();
    const auto root = snapshot.components[0].handle;
    const auto outer = snapshot.components[1].handle;
    const auto spacer = snapshot.components[2].handle;
    const auto inner = snapshot.components[3].handle;
    const auto sibling = snapshot.components[4].handle;
    const auto node = [](core::ComponentHandle handle, core::LayoutKind kind, double width, double height,
                         core::LayoutInsets padding = {}) {
        core::LayoutStyle style;
        style.kind = kind;
        style.preferred_width = width;
        style.preferred_height = height;
        style.padding = padding;
        return core::LayoutNode{handle, style, {}};
    };
    const std::array layout{node(root, core::LayoutKind::column, 11.5, 7.5, {0.75, 1.5, 0, 0}),
        node(outer, core::LayoutKind::row, 6.5, 4.5, {1.25, 0.75, 0, 0}),
        node(spacer, core::LayoutKind::leaf, 2.5, 1), node(inner, core::LayoutKind::leaf, 4.75, 3),
        node(sibling, core::LayoutKind::leaf, 3, 1.5)};
    const auto frame = core::arrangeLayout(core::measureLayout(snapshot, layout).value()).value();
    const auto boxes = frame.boxes();
    check(boxes[0].bounds == core::LayoutRect{0, 0, 11.5, 7.5} &&
          boxes[1].bounds == core::LayoutRect{0.75, 1.5, 6.5, 4.5} &&
          boxes[3].bounds == core::LayoutRect{4.5, 2.25, 4.75, 3} &&
          boxes[4].bounds == core::LayoutRect{0.75, 6, 3, 1.5}, "Unexpected composition layout");
    const auto color = [opaque](std::size_t index) {
        auto result = composition_layers[index].color;
        if (opaque) result.alpha = 255;
        return result;
    };
    const std::array<core::DrawCommand, 3> root_draws{
        core::FillRect{{0.5, 0.5, 9.5, 5.75}, color(0)},
        core::FillRect{{10.01, 0.03, 0.03, 0.05}, blue},
        core::DrawText{{11.01, 0.03, 0.03, 0.05}, 1, 12, "Subpixel text", blue},
    };
    const std::array<core::DrawCommand, 2> outer_draws{
        core::FillRect{{-2, -1.5, 13, 8}, color(1)}, core::FillRect{{0, 0, 6, 4}, {255, 101, 33, 0}},
    };
    const std::array<core::DrawCommand, 2> inner_draws{
        core::FillRect{{-2, -2, 8, 8}, color(2)}, core::FillRect{{1.5, 0.75, 4.75, 1.75}, color(3)},
    };
    const std::array<core::DrawCommand, 1> sibling_draws{core::FillRect{{5.25, -3, 4.5, 3.75}, color(4)}};
    const std::array render_nodes{core::RenderNode{root, false, root_draws}, core::RenderNode{outer, true, outer_draws},
        core::RenderNode{inner, true, inner_draws}, core::RenderNode{sibling, false, sibling_draws}};
    return core::buildDisplayList(frame, render_nodes).value();
}

struct GeometryScene {
    static constexpr std::array vertices{
        sdk::GeometryVertex{14, 9, 1, 1}, sdk::GeometryVertex{-9, -9, 0, 0},
        sdk::GeometryVertex{2, 1, 0, 0}, sdk::GeometryVertex{2, 9, 0, 1}, sdk::GeometryVertex{14, 1, 1, 0},
    };
    static constexpr std::array<std::uint32_t, 6> indices{2, 4, 0, 2, 0, 3};
    std::array<core::RenderColor, 6> texels{
        red, green, {7, 133, 79, 0}, {17, 199, 183, 97}, blue, {147, 3, 224, 255},
    };
    std::array<std::byte, 32> padded;

    GeometryScene() {
        padded.fill(std::byte{0xfd});
        const auto bytes = std::as_bytes(std::span(texels));
        std::ranges::copy(bytes.first(12), padded.begin());
        std::ranges::copy(bytes.subspan(12), padded.begin() + 20);
    }

    sdk::GeometryView view() const {
        return {vertices, indices, sdk::TextureView{3, 2, sdk::Format::rgba8_unorm, 20, padded}};
    }
};

std::size_t verifyDpiRejections(sdk::Renderer& renderer, const core::DisplayList& list) {
    const std::array invalid{0.0, -1.0, std::numeric_limits<double>::infinity(), std::numeric_limits<double>::quiet_NaN()};
    for (const auto scale : invalid)
        check(rejected(renderer.render(list, target, {scale}), sdk::ErrorCode::invalid_argument), "Invalid DPI scale was accepted");
    return invalid.size();
}

std::size_t verifyGeometryRejections(sdk::Renderer& renderer) {
    const GeometryScene scene;
    auto geometry = scene.view();
    auto requested = target;
    auto vertices = GeometryScene::vertices;
    auto indices = GeometryScene::indices;
    geometry.vertices = vertices;
    geometry.indices = indices;
    std::size_t rejected_cases{};
    const auto rejects = [&](sdk::ErrorCode code, const char* reason) {
        check(rejected(renderer.renderGeometry(geometry, requested), code), reason);
        ++rejected_cases;
    };
    using enum sdk::ErrorCode;
    indices.back() = static_cast<std::uint32_t>(vertices.size());
    rejects(invalid_argument, "An index one past the vertex view was accepted");
    indices.front() = std::numeric_limits<std::uint32_t>::max();
    rejects(invalid_argument, "An extreme index was accepted");
    indices = GeometryScene::indices;
    geometry.indices = std::span(indices).first(5);
    rejects(invalid_argument, "An incomplete triangle was accepted");
    geometry.indices = indices;
    geometry.vertices = {};
    rejects(invalid_argument, "Indices without vertices were accepted");
    geometry.vertices = vertices;
    vertices[2].x = std::numeric_limits<float>::infinity();
    rejects(invalid_argument, "An infinite position was accepted");
    vertices = GeometryScene::vertices;
    vertices[2].u = std::numeric_limits<float>::quiet_NaN();
    rejects(invalid_argument, "A NaN texture coordinate was accepted");
    vertices[2].u = 1.01f;
    rejects(invalid_argument, "An unnormalized texture coordinate was accepted");
    vertices = GeometryScene::vertices;
    geometry.texture->row_stride_bytes = 8;
    rejects(invalid_argument, "A stride shorter than the texture row was accepted");
    geometry.texture->row_stride_bytes = 13;
    rejects(invalid_argument, "A stride unaligned to RGBA8 pixels was accepted");
    geometry.texture->row_stride_bytes = std::numeric_limits<std::size_t>::max() - 3;
    rejects(invalid_argument, "An extreme stride overflowed the source bounds");
    geometry.texture = scene.view().texture;
    geometry.texture->bytes = geometry.texture->bytes.first(31);
    rejects(invalid_argument, "A truncated final row was accepted");
    geometry.texture = scene.view().texture;
    geometry.texture->height = 16385;
    rejects(invalid_argument, "An oversized SDK texture extent was accepted");
    geometry.texture->width = 0;
    rejects(invalid_argument, "An empty texture extent was accepted");
    geometry.texture = scene.view().texture;
    geometry.texture->format = sdk::Format::bgra8_unorm;
    rejects(unsupported_target, "A non-RGBA8 source format was accepted");
    geometry.texture->format = static_cast<sdk::Format>(42);
    rejects(invalid_argument, "An unknown source format was accepted");
    geometry = scene.view();
    requested.format = sdk::Format::rgba16_float;
    rejects(unsupported_target, "A non-RGBA8 geometry target was accepted");
    requested = target;
    requested.width = std::numeric_limits<std::uint32_t>::max();
    rejects(limit_exceeded, "Target width overflowed the row byte limit");
    geometry.vertices = {};
    geometry.indices = {};
    requested = target;
    rejects(invalid_argument, "An upload with no geometry was accepted");
    return rejected_cases;
}

void mockContracts() {
    sdk::Options options;
    options.backend = sdk::Backend::metal;
    check(rejected(sdk::enumerateAdapters(options.backend), sdk::ErrorCode::unsupported_backend) &&
          rejected(sdk::Renderer::create(options), sdk::ErrorCode::unsupported_backend), "Unavailable backend was accepted implicitly");
    options.fallback = sdk::Fallback::mock;
    const auto renderer = must(sdk::Renderer::create(options));
    const auto& selection = renderer->selection();
    check(selection.route == sdk::Route::mock && selection.device_ownership == sdk::DeviceOwnership::none &&
          selection.submission_owner == sdk::SubmissionOwner::renderer && !selection.adapter && !selection.capabilities.rgba8_offscreen &&
          !selection.capabilities.opaque_integer_rectangles && !selection.capabilities.indexed_geometry &&
          !selection.capabilities.rgba8_texture_upload && !selection.capabilities.display_list_source_over &&
          !selection.capabilities.display_list_text && selection.fallback_reason &&
          selection.fallback_reason->code == sdk::ErrorCode::unsupported_backend && selection.sdk_fingerprint.size() == 64,
          "Mock route was reported as a GPU capability");
    check(!selection.capabilities.surface_frames && !selection.capabilities.device_recovery &&
          !selection.capabilities.device_loss_testing &&
          rejected(renderer->submitFrame(core::DisplayList{}, target), sdk::ErrorCode::unsupported_capability) &&
          rejected(renderer->attachSurface({nullptr, 17, 11}), sdk::ErrorCode::unsupported_capability) &&
          rejected(renderer->resourceStatistics(), sdk::ErrorCode::unsupported_capability) &&
          rejected(renderer->recoverDevice(), sdk::ErrorCode::unsupported_capability),
          "Mock advertised native frame or recovery support");
    auto testing = options;
    testing.enable_device_loss_testing = true;
    check(rejected(sdk::Renderer::create(testing), sdk::ErrorCode::unsupported_backend),
          "Explicit device-removal testing silently used Mock");

    const auto list = Scene{}.opaque();
    core::MockRenderer reference;
    check(reference.replay(list).has_value(), "Core reference replay failed");
    const auto fallback = must(renderer->render(list, target, {1.5}));
    const auto* output = std::get_if<sdk::MockOutput>(&fallback);
    check(output && output->recording.treeRevision() == list.treeRevision() && output->recording.draws().size() == 3 &&
          std::ranges::equal(output->recording.draws(), reference.recording()->draws()) &&
          output->reason.code == sdk::ErrorCode::unsupported_backend, "Mock fallback lost commands or its reason");

    auto invalid = target;
    invalid.width = 0;
    check(rejected(renderer->render(list, invalid), sdk::ErrorCode::invalid_argument), "Mock accepted an invalid target");
    bool wrong_thread{};
    std::thread worker([&] {
        wrong_thread = rejected(renderer->render(list, target), sdk::ErrorCode::wrong_thread) &&
            rejected(renderer->renderGeometry({}, target), sdk::ErrorCode::wrong_thread);
    });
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
    const auto rejected_cases = verifyGeometryRejections(*renderer);
    const auto invalid_dpi = verifyDpiRejections(*renderer, list);
    check(rejected(renderer->registerFont(0, "Segoe UI"), sdk::ErrorCode::invalid_argument) &&
          rejected(renderer->registerFont(1, "Segoe UI"), sdk::ErrorCode::unsupported_capability) &&
          rejected(renderer->glyphAtlasStatistics(), sdk::ErrorCode::unsupported_capability) &&
          rejected(renderer->resetGlyphAtlas(), sdk::ErrorCode::unsupported_capability),
          "Mock advertised or accepted a native font operation");
    const GeometryScene scene;
    check(rejected(renderer->renderGeometry(scene.view(), target), sdk::ErrorCode::unsupported_capability),
          "Mock reported a successful geometry render");
    std::cout << "{\"route\":\"mock\",\"sdk_fingerprint\":" << std::quoted(selection.sdk_fingerprint)
              << ",\"recorded_draws\":3,\"unsupported_backend\":true,\"thread_affinity\":true"
              << ",\"invalid_geometry_cases\":" << rejected_cases << ",\"invalid_dpi_cases\":" << invalid_dpi << "}\n";
}

std::size_t frameCacheContracts(sdk::Renderer& renderer, bool validation) {
    const auto render = [&](const core::DisplayList& list, sdk::OffscreenTarget requested, double scale = 1) {
        auto rendered = must(renderer.render(list, requested, {scale}));
        auto* image = std::get_if<sdk::OffscreenImage>(&rendered);
        check(image && image->tree_revision == list.treeRevision() && image->width == requested.width &&
              image->height == requested.height && image->validation_errors.has_value() == validation &&
              image->validation_errors.value_or(0) == 0, "Cached output metadata or validation differed");
        return std::move(*image);
    };
    std::size_t checks{};
    const auto check_hit = [&](const sdk::OffscreenImage& image, bool expected) {
        const auto& stats = image.statistics;
        check(stats.offscreen_cache_hit == expected && stats.submissions == (expected ? 0 : 1),
              "Unexpected display-list cache decision");
        if (expected)
            check(stats.draw_calls == 0 && stats.scissor_calls == 0 && stats.geometry_upload_bytes == 0 &&
                  stats.texture_upload_bytes == 0 && stats.readback_bytes == 0 && !stats.glyph_atlas_reused,
                  "A completed image cache hit performed native frame work");
        ++checks;
    };

    const Scene scene;
    constexpr sdk::OffscreenTarget requested{17, 13, sdk::Format::rgba8_unorm, {35, 47, 51, 91}};
    const auto cold_list = scene.with(core::FillRect{{1, 1, 3, 2}, red});
    const auto rebuilt = scene.with(core::FillRect{{1, 1, 3, 2}, red});
    auto cold = render(cold_list, requested);
    check_hit(cold, false);
    check(cold.statistics.draw_calls == 1 && cold.statistics.scissor_calls == 0 &&
          cold.statistics.geometry_upload_bytes == 104 && cold.statistics.readback_bytes != 0,
          "Solid draw counters differed");
    auto hot = render(rebuilt, requested);
    check_hit(hot, true);
    check(hot.pixels == cold.pixels, "Equivalent rebuilt commands did not reuse the same pixels");
    hot.pixels[0] = blue;
    check(render(cold_list, requested).pixels == cold.pixels, "Output pixels alias the cached image");
    auto wrong_format = requested;
    wrong_format.format = sdk::Format::bgra8_unorm;
    check(rejected(renderer.render(cold_list, wrong_format), sdk::ErrorCode::unsupported_target),
          "Invalid target reused a cached GPU frame");
    check_hit(render(cold_list, requested), true);

    const auto edited = scene.with(core::FillRect{{1, 1, 3, 2}, green});
    check(edited.treeRevision() == cold_list.treeRevision(), "Fixture does not share a tree revision");
    const auto changed = render(edited, requested);
    check_hit(changed, false);
    check(changed.pixels[requested.width + 1] == green && cold.pixels[requested.width + 1] == red,
          "Changed paint with the same tree revision reused stale pixels");
    auto new_clear = requested;
    new_clear.clear = {123, 13, 73, 0};
    const auto cleared = render(edited, new_clear);
    check_hit(cleared, false);
    check(cleared.pixels[0] == new_clear.clear, "Changed clear color reused stale pixels");
    const auto scaled = render(edited, new_clear, 2);
    check_hit(scaled, false);
    check(scaled.pixels[requested.width + 1] == new_clear.clear, "Changed DPI reused stale pixels");
    ++new_clear.width;
    check_hit(render(edited, new_clear, 2), false);

    auto tree = core::ComponentTree::create().value();
    const std::array<core::ComponentSpec, 1> spec{{{std::nullopt, 1, 0}}};
    const auto revised = [&] {
        (void)tree->commit(spec).value();
        const auto snapshot = tree->snapshot().value();
        const auto handle = snapshot.components.front().handle;
        core::LayoutStyle layout;
        layout.preferred_width = 8;
        layout.preferred_height = 8;
        const auto measurement = core::measureLayout(snapshot, std::array{core::LayoutNode{handle, layout, {}}}).value();
        const auto frame = core::arrangeLayout(measurement).value();
        const std::array<core::DrawCommand, 1> paint{core::FillRect{{2, 2, 2, 2}, blue}};
        return core::buildDisplayList(frame, std::array{core::RenderNode{handle, false, paint}}).value();
    };
    const auto first = revised(), second = revised();
    check(first.treeRevision() != second.treeRevision(), "Fixture failed to create a separate revision");
    check_hit(render(first, requested), false);
    check_hit(render(second, requested), true);
    bool rejected_cached_thread{};
    std::thread worker([&] {
        rejected_cached_thread = rejected(renderer.render(second, requested), sdk::ErrorCode::wrong_thread);
    });
    worker.join();
    check(rejected_cached_thread, "An off-thread request reused the frame cache");

    const sdk::OffscreenTarget oversize{1025, 1024, sdk::Format::rgba8_unorm, clear};
    check_hit(render(second, oversize), false);
    check_hit(render(second, oversize), false);
    const auto long_text = scene.with(core::DrawText{{500, 500, 23, 7}, 77, 12, std::string(128 * 1024 + 1, 'W'), red});
    check_hit(render(long_text, requested), false);
    check_hit(render(long_text, requested), false);
    check_hit(render(second, requested), true);
    return checks;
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

template<class ExpectedPixel>
std::size_t verifyGeometryPixels(sdk::Renderer& renderer, sdk::GeometryView geometry, sdk::OffscreenTarget requested,
                                 bool validation, ExpectedPixel expected) {
    const auto image = must(renderer.renderGeometry(geometry, requested));
    check(image.width == requested.width && image.height == requested.height && image.tree_revision == 0 &&
          image.pixels.size() == std::size_t(requested.width) * requested.height &&
          image.validation_errors.has_value() == validation && image.validation_errors.value_or(0) == 0,
          "Geometry output size, revision or validation differed");
    for (std::uint32_t y = 0; y < requested.height; ++y)
        for (std::uint32_t x = 0; x < requested.width; ++x)
            if (image.pixels[std::size_t(y) * requested.width + x] != expected(x, y))
                throw std::runtime_error("Wrong geometry RGBA pixel at " + std::to_string(x) + "," + std::to_string(y));
    return image.pixels.size();
}

std::size_t geometryContracts(sdk::Renderer& renderer, bool validation) {
    GeometryScene scene;
    const auto expectedTexel = [&](std::uint32_t x, std::uint32_t y) {
        if (x < 2 || x >= 14 || y < 1 || y >= 9) return clear;
        return scene.texels[3 * ((y - 1) / 4) + (x - 2) / 4];
    };
    auto pixels = verifyGeometryPixels(renderer, scene.view(), target, validation, expectedTexel);
    std::swap(scene.texels[0], scene.texels[5]);
    auto packed = scene.view();
    auto tinted_vertices = GeometryScene::vertices;
    for (auto& vertex : tinted_vertices) vertex.color.green = 0;
    packed.vertices = tinted_vertices;
    packed.texture->row_stride_bytes = 12;
    packed.texture->bytes = std::as_bytes(std::span(scene.texels));
    pixels += verifyGeometryPixels(renderer, packed, {15, 9, sdk::Format::rgba8_unorm, clear},
        validation, [&](std::uint32_t x, std::uint32_t y) {
            auto color = expectedTexel(x, y);
            if (x >= 2 && x < 14 && y >= 1) color.green = 0;
            return color;
        });

    constexpr std::uint32_t wide_width = 65, wide_height = 3;
    constexpr std::size_t wide_stride = wide_width + 1;
    const auto wide_texel = [](std::uint32_t x, std::uint32_t y) {
        return core::RenderColor{static_cast<std::uint8_t>(2 * x + y),
            static_cast<std::uint8_t>(7 * y + x), static_cast<std::uint8_t>(250 - 2 * x), 92};
    };
    std::array<core::RenderColor, wide_stride * wide_height - 1> wide_source;
    wide_source.fill({0xff, 0, 0xff, 0xff});
    for (std::uint32_t y = 0; y < wide_height; ++y)
        for (std::uint32_t x = 0; x < wide_width; ++x)
            wide_source[std::size_t(y) * wide_stride + x] = wide_texel(x, y);
    constexpr std::array wide_rect{
        sdk::GeometryVertex{wide_width, wide_height, 1, 1}, sdk::GeometryVertex{},
        sdk::GeometryVertex{0, 0, 0, 0}, sdk::GeometryVertex{0, wide_height, 0, 1},
        sdk::GeometryVertex{wide_width, 0, 1, 0},
    };
    const sdk::TextureView wide_texture{wide_width, wide_height, sdk::Format::rgba8_unorm,
        wide_stride * sizeof(core::RenderColor), std::as_bytes(std::span(wide_source))};
    pixels += verifyGeometryPixels(renderer, {wide_rect, GeometryScene::indices, wide_texture},
        {wide_width, wide_height, sdk::Format::rgba8_unorm, clear}, validation, wide_texel);

    constexpr core::RenderColor solid{47, 155, 31, 103};
    const std::array triangle{
        sdk::GeometryVertex{1, 8, 0, 0, solid}, sdk::GeometryVertex{1, 1, 0, 0, solid},
        sdk::GeometryVertex{9, 1, 0, 0, solid},
    };
    constexpr std::array<std::uint32_t, 3> indices{1, 2, 0};
    pixels += verifyGeometryPixels(renderer, {triangle, indices, {}}, {13, 8, sdk::Format::rgba8_unorm, clear},
        validation, [solid](std::uint32_t x, std::uint32_t y) {
            // Integer half-pixel test for the diagonal from (9, 1) to (1, 8).
            return x >= 1 && y >= 1 && 7 * (2 * x - 1) + 8 * (2 * y - 1) < 112 ? solid : clear;
        });
    pixels += verifyGeometryPixels(renderer, {}, {13, 7, sdk::Format::rgba8_unorm, clear}, validation,
        [](std::uint32_t, std::uint32_t) { return clear; });
    return pixels;
}

struct CompositionObservation {
    std::size_t compared{}, exact{};
    int max_channel_delta{};
    unsigned deep_alpha{};
};

constexpr std::size_t deep_layer_count = 1024;

unsigned deepOpacityContract(sdk::Renderer& renderer, bool validation) {
    const Scene scene;
    constexpr core::RenderColor transparent{13, 83, 177, 0};
    constexpr core::RenderColor almost_clear{255, 255, 255, 1};
    const std::vector<core::DrawCommand> draws(deep_layer_count, core::FillRect{{1, 1, 1, 1}, almost_clear});
    const auto list = core::buildDisplayList(scene.frame, std::array{core::RenderNode{scene.root, false, draws}}).value();
    const auto output = must(renderer.render(list, {3, 3, sdk::Format::rgba8_unorm, transparent}));
    const auto* image = std::get_if<sdk::OffscreenImage>(&output);
    check(image && image->pixels.size() == 9 && image->validation_errors.has_value() == validation &&
          image->validation_errors.value_or(0) == 0, "Deep opacity output or validation differed");
    const auto expected_alpha = std::lround(255 * (1 - std::pow(254 / 255.0, deep_layer_count)));
    for (std::size_t index = 0; index < image->pixels.size(); ++index) {
        const auto pixel = image->pixels[index];
        if (index != 4) {
            check(pixel == transparent, "A deeply blended rectangle changed pixels outside its bounds");
        } else if (pixel.red != 255 || pixel.green != 255 || pixel.blue != 255 ||
                   std::abs(int(pixel.alpha) - expected_alpha) > 1) {
            throw std::runtime_error("Deep source-over did not converge (expected alpha " + std::to_string(expected_alpha) +
                                     ", got " + std::to_string(pixel.alpha) + ")");
        }
    }
    return image->pixels[4].alpha;
}

core::RenderColor referencePixel(core::RenderColor clear_color, double x, double y, bool opaque, bool& blended) {
    double alpha = clear_color.alpha / 255.0;
    std::array premultiplied{clear_color.red * alpha, clear_color.green * alpha, clear_color.blue * alpha};
    bool painted{};
    for (const auto& [left, top, right, bottom, color] : composition_layers) {
        if (x < left || y < top || x >= right || y >= bottom) continue;
        const double amount = opaque ? 1.0 : color.alpha / 255.0;
        const std::array source{color.red, color.green, color.blue};
        for (std::size_t channel = 0; channel < source.size(); ++channel)
            premultiplied[channel] = source[channel] * amount + premultiplied[channel] * (1 - amount);
        alpha = amount + alpha * (1 - amount);
        painted = true;
        blended = amount != 1.0;
    }
    if (!painted) return clear_color;
    const auto rounded = [](double value) { return static_cast<std::uint8_t>(std::lround(value)); };
    return {rounded(premultiplied[0] / alpha), rounded(premultiplied[1] / alpha),
            rounded(premultiplied[2] / alpha), rounded(alpha * 255)};
}

CompositionObservation compositionContracts(sdk::Renderer& renderer, bool validation) {
    const auto translucent = compositionList(false);
    const auto opaque = compositionList(true);
    constexpr auto rgba8 = sdk::Format::rgba8_unorm;
    struct Fixture { sdk::OffscreenTarget target; double scale; bool opaque; };
    constexpr std::array fixtures{
        Fixture{{13, 9, rgba8, clear}, 1, false},
        Fixture{{13, 8, rgba8, {13, 83, 177, 0}}, 1.25, false},
        Fixture{{18, 13, rgba8, {80, 11, 43, 103}}, 1.5, false},
        Fixture{{21, 15, rgba8, {17, 33, 65, 255}}, 2, false},
        Fixture{{18, 13, rgba8, clear}, 1.5, true},
    };
    CompositionObservation observation;
    for (const auto& [target, scale, is_opaque] : fixtures) {
        const auto& list = is_opaque ? opaque : translucent;
        const auto output = must(renderer.render(list, target, {scale}));
        const auto* image = std::get_if<sdk::OffscreenImage>(&output);
        check(image && image->tree_revision == list.treeRevision() && image->width == target.width &&
              image->height == target.height && image->pixels.size() == std::size_t(target.width) * target.height &&
              image->validation_errors.has_value() == validation && image->validation_errors.value_or(0) == 0,
              "Composition dimensions, revision or validation differed");
        for (std::uint32_t y = 0; y < target.height; ++y) {
            for (std::uint32_t x = 0; x < target.width; ++x) {
                bool blended{};
                const auto expected = referencePixel(target.clear, (x + 0.5) / scale, (y + 0.5) / scale, is_opaque, blended);
                const auto actual = image->pixels[std::size_t(y) * target.width + x];
                const auto delta = std::max({std::abs(int(actual.red) - expected.red), std::abs(int(actual.green) - expected.green),
                    std::abs(int(actual.blue) - expected.blue), std::abs(int(actual.alpha) - expected.alpha)});
                // Intermediate half floats may round genuinely blended channels by one output unit.
                if (delta > (blended ? 1 : 0))
                    throw std::runtime_error("Wrong source-over RGBA at scale " + std::to_string(scale) + " at " +
                        std::to_string(x) + "," + std::to_string(y) + " (expected " + std::to_string(expected.red) + "," +
                        std::to_string(expected.green) + "," + std::to_string(expected.blue) + "," + std::to_string(expected.alpha) +
                        ", got " + std::to_string(actual.red) + "," + std::to_string(actual.green) + "," +
                        std::to_string(actual.blue) + "," + std::to_string(actual.alpha) + ")");
                ++observation.compared;
                if (delta == 0) ++observation.exact;
                observation.max_channel_delta = std::max(observation.max_channel_delta, delta);
            }
        }
    }
    observation.deep_alpha = deepOpacityContract(renderer, validation);
    return observation;
}

struct VisualObservation {
    std::size_t pixels{};
    int max_channel_delta{};
    std::uint64_t max_geometry_upload{};
};

VisualObservation visualContracts(sdk::Renderer& renderer, bool validation) {
    const Scene scene;
    constexpr core::RenderColor background{19, 31, 49};
    constexpr core::RenderColor shade{18, 9, 38, 192};
    constexpr core::RenderColor start{20, 130, 210, 160}, end{230, 72, 60, 224};
    const std::array<core::DrawCommand, 1> overlay{core::FillRect{{0, 4, 2, 1}, blue}};
    const auto inside = [](core::LayoutRect rect, double x, double y) {
        return x >= rect.x && x < rect.x + rect.width && y >= rect.y && y < rect.y + rect.height;
    };
    VisualObservation observation;
    for (const auto axis : {core::GradientAxis::horizontal, core::GradientAxis::vertical}) {
        const std::array<core::DrawCommand, 2> effects{
            core::DropShadow{{1, 1, 4, 3}, shade, 1.5},
            core::LinearGradient{{-1, 0.5, 7, 2.5}, start, end, axis},
        };
        const std::array nodes{core::RenderNode{scene.tile, true, effects, {{{1.25, 1.5}, 1.5}, 0.5}},
            core::RenderNode{scene.overlay, false, overlay}};
        const auto list = core::buildDisplayList(scene.frame, nodes).value();
        for (const auto dpi : {1.0, 1.25, 2.0}) {
            const sdk::OffscreenTarget requested{static_cast<std::uint32_t>(17 * dpi), static_cast<std::uint32_t>(11 * dpi),
                sdk::Format::rgba8_unorm, background};
            const auto output = must(renderer.render(list, requested, {dpi}));
            const auto* image = std::get_if<sdk::OffscreenImage>(&output);
            check(image && image->pixels.size() == std::size_t(requested.width) * requested.height &&
                  image->validation_errors.has_value() == validation && image->validation_errors.value_or(0) == 0,
                  "Visual effects did not produce a validated GPU image");
            constexpr auto max_upload = 11 * (4 * sizeof(sdk::GeometryVertex) + 6 * sizeof(std::uint32_t)) +
                3 * sizeof(sdk::GeometryVertex);
            check(image->statistics.submissions == 1 && image->statistics.geometry_upload_bytes <= max_upload,
                  "Visual effects exceeded the fixed 11-quad geometry budget");
            observation.max_geometry_upload = std::max(observation.max_geometry_upload, image->statistics.geometry_upload_bytes);
            for (std::uint32_t row = 0; row < requested.height; ++row) {
                for (std::uint32_t column = 0; column < requested.width; ++column) {
                    const double x = (column + 0.5) / dpi, y = (row + 0.5) / dpi;
                    std::array<double, 3> reference{background.red, background.green, background.blue};
                    const auto blend = [&](std::array<double, 3> source, double alpha) {
                        for (std::size_t i = 0; i < source.size(); ++i)
                            reference[i] = reference[i] * (1 - alpha) + source[i] * alpha;
                    };
                    bool affected{};
                    if (inside({5.25, 1.5, 10.5, 9}, x, y)) {
                        const auto distance = std::max({6.75 - x, x - 12.75, 3.0 - y, y - 7.5, 0.0});
                        if (distance < 2.25) {
                            blend({shade.red, shade.green, shade.blue}, 96 / 255.0 * (1 - distance / 2.25));
                            affected = true;
                        }
                        if (inside({3.75, 2.25, 10.5, 3.75}, x, y)) {
                            const auto horizontal = axis == core::GradientAxis::horizontal;
                            const auto first = std::ceil((horizontal ? 3.75 : 2.25) * dpi - 0.5);
                            const auto past = std::ceil((horizontal ? 14.25 : 6.0) * dpi - 0.5);
                            const auto fraction = ((horizontal ? column : row) + 0.5 - first) / (past - first);
                            blend({std::lerp(20.0, 230.0, fraction), std::lerp(130.0, 72.0, fraction),
                                   std::lerp(210.0, 60.0, fraction)}, std::lerp(80.0, 112.0, fraction) / 255);
                            affected = true;
                        }
                    }
                    if (inside({11, 4, 2, 1}, x, y)) {
                        blend({blue.red, blue.green, blue.blue}, 1);
                        affected = false;
                    }
                    const auto pixel = image->pixels[std::size_t(row) * requested.width + column];
                    const auto delta = std::max({std::abs(int(pixel.red) - int(std::lround(reference[0]))),
                        std::abs(int(pixel.green) - int(std::lround(reference[1]))),
                        std::abs(int(pixel.blue) - int(std::lround(reference[2]))), std::abs(int(pixel.alpha) - 255)});
                    // The vertex endpoints are RGBA8 and source-over uses half-float intermediate attachments.
                    if (delta > (affected ? 2 : 0))
                        throw std::runtime_error("Visual RGBA mismatch at DPI " + std::to_string(dpi) + " pixel " +
                            std::to_string(column) + "," + std::to_string(row) + " delta " + std::to_string(delta));
                    observation.max_channel_delta = std::max(observation.max_channel_delta, delta);
                    ++observation.pixels;
                }
            }
        }
    }
    const auto single = scene.with(core::LinearGradient{{0.375, 0.375, 0.875, 0.875}, {20, 40, 60}, {220, 240, 200}});
    const auto pixels = std::get<sdk::OffscreenImage>(must(renderer.render(single, {2, 2, sdk::Format::rgba8_unorm, background})));
    check(pixels.pixels == std::vector<core::RenderColor>{{120, 140, 130}, background, background, background},
          "An opaque one-pixel gradient failed to sample its midpoint");
    observation.pixels += pixels.pixels.size();
    return observation;
}

#ifdef _WIN32
struct TextScene {
    TextScene() {
        auto tree = core::ComponentTree::create().value();
        const std::array<core::ComponentSpec, 2> spec{{{std::nullopt, 1, 0}, {0, 2, 1}}};
        check(tree->commit(spec) == 1, "Text scene did not mount");
        const auto snapshot = tree->snapshot().value();
        root = snapshot.components[0].handle;
        child = snapshot.components[1].handle;
        core::LayoutStyle parent_style, clip_style;
        parent_style.kind = core::LayoutKind::column;
        parent_style.preferred_width = 1024;
        parent_style.preferred_height = 384;
        clip_style.preferred_width = 8;
        clip_style.preferred_height = 14;
        const std::array nodes{core::LayoutNode{root, parent_style, {}}, core::LayoutNode{child, clip_style, {}}};
        frame = core::arrangeLayout(core::measureLayout(snapshot, nodes).value()).value();
    }

    core::DisplayList list(std::span<const core::DrawCommand> draws, bool clipped = false) const {
        const std::array nodes{core::RenderNode{clipped ? child : root, clipped, draws}};
        return core::buildDisplayList(frame, nodes).value();
    }

    core::LayoutFrame frame;
    core::ComponentHandle root, child;
};

std::vector<core::RenderColor> textPixels(sdk::Renderer& renderer, const core::DisplayList& list,
                                         sdk::OffscreenTarget requested, bool validation, double scale = 1) {
    auto output = must(renderer.render(list, requested, {scale}));
    auto* image = std::get_if<sdk::OffscreenImage>(&output);
    check(image && image->width == requested.width && image->height == requested.height &&
          image->tree_revision == list.treeRevision() && image->pixels.size() == std::size_t(requested.width) * requested.height &&
          image->validation_errors.has_value() == validation && image->validation_errors.value_or(0) == 0,
          "Glyph output metadata or validation differed");
    return std::move(image->pixels);
}

struct TextObservation {
    std::size_t reference_pixels{}, atlas_pages{}, cached_glyphs{}, color_layers{};
    std::uint64_t texture_uploads{};
};

TextObservation glyphContracts(sdk::Renderer& renderer, bool validation) {
    using enum sdk::ErrorCode;
    constexpr core::FontId ui_font = 31, emoji_font = 32;
    constexpr core::RenderColor transparent{14, 26, 50, 0}, ink{191, 71, 139}, overlay{61, 200, 21};
    constexpr sdk::OffscreenTarget label{48, 28, sdk::Format::rgba8_unorm, transparent};
    constexpr sdk::OffscreenTarget large{1024, 270, sdk::Format::rgba8_unorm, transparent};
    check(rejected(renderer.registerFont(0, "Segoe UI"), invalid_argument) &&
          rejected(renderer.registerFont(ui_font, "\xff"), invalid_argument) &&
          rejected(renderer.registerFont(ui_font, "Missing GraphicsUI Test Font 82417"), invalid_argument),
          "Invalid font registration was accepted");
    must(renderer.registerFont(ui_font, "Segoe UI"));
    must(renderer.registerFont(ui_font, "Segoe UI"));
    must(renderer.registerFont(emoji_font, "Segoe UI Emoji"));
    check(rejected(renderer.registerFont(ui_font, "Segoe UI Emoji"), invalid_state), "Font ID was rebound");
    bool off_thread_rejected{};
    std::thread worker([&] {
        off_thread_rejected = rejected(renderer.registerFont(33, "Segoe UI"), sdk::ErrorCode::wrong_thread) &&
            rejected(renderer.glyphAtlasStatistics(), sdk::ErrorCode::wrong_thread) &&
            rejected(renderer.resetGlyphAtlas(), sdk::ErrorCode::wrong_thread);
    });
    worker.join();
    check(off_thread_rejected, "Off-thread font cache access was accepted");
    const TextScene scene;
    const std::array<core::DrawCommand, 1> glyph{core::DrawText{{3, 2, 40, 20}, ui_font, 16, "W", ink}};
    const auto list = scene.list(glyph);
    const auto cold = textPixels(renderer, list, label, validation);
    const auto initial = must(renderer.glyphAtlasStatistics());
    check(initial.pages == 1 && initial.cached_glyphs == 1 && initial.rasterizations == 1 && initial.texture_uploads == 1,
          "First glyph did not build and upload one mask");
    check(textPixels(renderer, list, label, validation) == cold, "Cache hit changed the glyph image");
    const auto hot = must(renderer.glyphAtlasStatistics());
    check(hot.cache_hits == initial.cache_hits && hot.rasterizations == initial.rasterizations &&
          hot.texture_uploads == initial.texture_uploads, "Completed image reuse invoked the glyph atlas");
    auto alternate = label;
    alternate.clear = {12, 21, 34, 0};
    check(textPixels(renderer, list, alternate, validation).front() == alternate.clear,
          "Changed clear color was not rendered against the existing glyph");
    const auto glyph_hot = must(renderer.glyphAtlasStatistics());
    check(glyph_hot.cache_hits == hot.cache_hits + 1 && glyph_hot.rasterizations == hot.rasterizations &&
          glyph_hot.texture_uploads == hot.texture_uploads, "Changed target did not reuse the uploaded glyph");

    const auto mask = graphics_ui::sdk_study::glyph_runs("W", {3, 2, 40, 20}, {0, 0, 48, 28});
    std::vector<core::RenderColor> reference(48 * 28, transparent);
    std::size_t ink_pixels{};
    for (const auto& run : mask) {
        const auto [left, top, width, height] = run.bounds;
        for (int y = 0; y < height; ++y)
            for (int x = 0; x < width; ++x)
                if (run.coverage[std::size_t(y) * width + x]) {
                    reference[std::size_t(top + y) * label.width + left + x] = ink;
                    ++ink_pixels;
                }
    }
    check(ink_pixels > 20 && cold == reference, "Glyph pixels differed from independent whole-run DirectWrite mask");
    const std::array<core::DrawCommand, 2> clipped{
        glyph.front(), core::FillRect{{5, 9, 3, 5}, overlay},
    };
    auto clipped_reference = reference;
    for (std::size_t y = 0; y < label.height; ++y)
        for (std::size_t x = 0; x < label.width; ++x) {
            auto& pixel = clipped_reference[y * label.width + x];
            if (x >= 8 || y >= 14) pixel = transparent;
            else if (x >= 5 && y >= 9) pixel = overlay;
        }
    check(textPixels(renderer, scene.list(clipped, true), label, validation) == clipped_reference,
          "Text escaped its scissor or overpainted a later rectangle");

    const auto new_text = [&](std::string text, core::FontId font, double size) {
        const std::array<core::DrawCommand, 1> commands{core::DrawText{{0, 0, 128, 128}, font, size, std::move(text), ink}};
        return scene.list(commands);
    };
    const auto hangul = new_text("\xED\x95\x9C\xEA\xB8\x80", ui_font, 24);
    const auto korean = textPixels(renderer, hangul, {96, 42, sdk::Format::rgba8_unorm, transparent}, validation, 1.25);
    check(std::ranges::count(korean, ink) > 50 && must(renderer.glyphAtlasStatistics()).missing_glyphs == 0,
          "Hangul did not fall back to an installed glyph face");
    const auto missing = new_text("\xCD\xB8", ui_font, 16);
    const auto replacement = textPixels(renderer, missing, label, validation);
    check(std::ranges::count(replacement, ink) > 10 && must(renderer.glyphAtlasStatistics()).missing_glyphs == 1,
          "Unassigned code point did not produce a missing-glyph box");
    const auto color = new_text("\xF0\x9F\x98\x80", emoji_font, 25);
    const auto emoji = textPixels(renderer, color, label, validation);
    const auto colored = must(renderer.glyphAtlasStatistics());
    check(colored.color_layers > 0 && std::ranges::any_of(emoji, [&](core::RenderColor pixel) {
              return pixel.alpha && pixel != ink;
          }), "COLR layers did not produce palette-color pixels");

    const auto oversized = new_text("W", ui_font, 600);
    check(rejected(renderer.render(oversized, label), limit_exceeded), "An oversized glyph entered the atlas");
    check(must(renderer.glyphAtlasStatistics()).cached_glyphs == colored.cached_glyphs &&
          textPixels(renderer, list, label, validation) == cold, "Failed glyph damaged existing atlas entries");

    const std::array<core::DrawCommand, 5> growth{
        glyph.front(),
        core::DrawText{{0, 30, 1024, 57}, ui_font, 40, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz", ink},
        core::DrawText{{0, 86, 1024, 59}, ui_font, 45, "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789", ink},
        core::DrawText{{0, 144, 1024, 60}, ui_font, 51, "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789", ink},
        core::DrawText{{0, 205, 1024, 60}, ui_font, 56, "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789", ink},
    };
    const auto growth_list = scene.list(growth);
    const auto grown_image = textPixels(renderer, growth_list, large, validation);
    const auto grown = must(renderer.glyphAtlasStatistics());
    check(grown.pages > initial.pages && grown.cached_glyphs > 100 && grown.texture_uploads == colored.texture_uploads + 1 &&
          std::ranges::count(grown_image, ink) > 5000, "Atlas did not grow or lost newly uploaded glyphs");
    check(textPixels(renderer, growth_list, large, validation) == grown_image &&
          textPixels(renderer, list, label, validation) == cold &&
          must(renderer.glyphAtlasStatistics()).texture_uploads == grown.texture_uploads,
          "Atlas growth changed old pixels or reuploaded on a read-only frame");

    must(renderer.resetGlyphAtlas());
    const auto reset = must(renderer.glyphAtlasStatistics());
    check(reset.pages == 0 && reset.cached_glyphs == 0 && reset.texture_uploads == grown.texture_uploads,
          "Reset did not release atlas entries");
    check(textPixels(renderer, list, label, validation) == cold, "Rebuilt cache changed glyph pixels or lost the registered ID");
    const auto rebuilt = must(renderer.glyphAtlasStatistics());
    check(rebuilt.pages == 1 && rebuilt.cached_glyphs == 1 && rebuilt.rasterizations == reset.rasterizations + 1 &&
          rebuilt.texture_uploads == reset.texture_uploads + 1, "Reset did not rebuild the atlas once");
    return {reference.size() + clipped_reference.size(), grown.pages, grown.cached_glyphs,
            static_cast<std::size_t>(colored.color_layers), rebuilt.texture_uploads};
}
#endif

std::size_t viewportPipelineContracts(sdk::Renderer& renderer, bool validation) {
    check(renderer.selection().capabilities.depth_viewport && renderer.selection().capabilities.viewport_composition,
          "GPU route lacks viewport shader capabilities");
    constexpr sdk::OffscreenTarget extent{8, 7, sdk::Format::rgba8_unorm, clear};
    const auto verify = [&](const sdk::ViewportImage& viewport, core::RenderColor expected) {
        auto output = must(renderer.render({}, extent, {1., sdk::ViewportLayer{viewport, {0, 0, 8, 7}}}));
        const auto& image = std::get<sdk::OffscreenImage>(output);
        check(image.pixels.size() == 56 && std::ranges::all_of(image.pixels, [&](auto pixel){ return pixel == expected; }) &&
              (!validation || image.validation_errors == 0), "Viewport pipeline changed full-frame pixels");
        return image.pixels.size();
    };
    const std::array colors{red, red, red, red};
    const auto uploaded = must(renderer.uploadViewport({2, 2, sdk::Format::rgba8_unorm, 8, std::as_bytes(std::span(colors))}));
    // The near triangle is recorded before the far triangle. The complete
    // frame must remain green, not become the later red painter's result.
    const std::array vertices{
        sdk::ViewportVertex3D{-1, -1, 0.2f, 1, green}, sdk::ViewportVertex3D{-1, 3, 0.2f, 1, green},
        sdk::ViewportVertex3D{3, -1, 0.2f, 1, green}, sdk::ViewportVertex3D{-1, -1, 0.8f, 1, red},
        sdk::ViewportVertex3D{-1, 3, 0.8f, 1, red}, sdk::ViewportVertex3D{3, -1, 0.8f, 1, red}};
    constexpr std::array<std::uint32_t, 6> indices{0, 1, 2, 3, 4, 5};
    const auto depth = must(renderer.renderDepthViewport(vertices, indices, extent));
    return verify(uploaded, red) + verify(depth, green);
}

void gpuContracts(sdk::AdapterClass kind, bool validation, sdk::Backend backend = sdk::Backend::d3d12) {
    const auto candidates = must(sdk::enumerateAdapters(backend));
    const auto adapter = std::ranges::find(candidates, kind, &sdk::AdapterInfo::kind);
    check(adapter != candidates.end(), "No enumerated adapter of the required class");
    sdk::Options options;
    options.backend = backend;
    const auto expected_route = backend == sdk::Backend::vulkan ? sdk::Route::vulkan : sdk::Route::d3d12;
    options.adapter_class = kind;
    options.exact_adapter = adapter->id;
    options.validation = validation;
    const auto renderer = must(sdk::Renderer::create(options));
    const auto& selection = renderer->selection();
    check(selection.route == expected_route && selection.device_ownership == sdk::DeviceOwnership::renderer &&
          selection.submission_owner == sdk::SubmissionOwner::renderer && selection.adapter && selection.adapter->id == adapter->id &&
          selection.adapter->kind == kind && selection.capabilities.opaque_integer_rectangles &&
          selection.capabilities.rgba8_offscreen && selection.capabilities.indexed_geometry &&
          selection.capabilities.rgba8_texture_upload && selection.capabilities.display_list_source_over &&
          !selection.fallback_reason && selection.sdk_fingerprint.size() == 64,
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
    auto bgra = target;
    bgra.format = sdk::Format::bgra8_unorm;
    check(rejected(renderer->render(text, target), sdk::ErrorCode::unsupported_command) &&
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
              mixed->selection().route == expected_route, "Explicit per-frame fallback did not preserve route and reason");
        pixels += verifyPixels(*mixed, list, target, false, false);
    }
    const auto rejected_cases = verifyGeometryRejections(*renderer);
    const auto geometry_pixels = geometryContracts(*renderer, validation);
    const auto invalid_dpi = verifyDpiRejections(*renderer, list);
    const auto composition = compositionContracts(*renderer, validation);
    const auto visual = visualContracts(*renderer, validation);
    const auto cache_checks = frameCacheContracts(*renderer, validation);
    const auto viewport_pixels = viewportPipelineContracts(*renderer, validation);
#ifdef _WIN32
    check(selection.capabilities.display_list_text, "GPU adapter did not advertise DirectWrite text");
    const auto glyphs = glyphContracts(*renderer, validation);
#endif
    std::cout << "{\"route\":" << std::quoted(backend == sdk::Backend::vulkan ? "vulkan" : "d3d12") << ",\"adapter\":" << std::quoted(selection.adapter->name)
              << ",\"adapter_id\":" << selection.adapter->id.value << ",\"software\":"
              << (kind == sdk::AdapterClass::software ? "true" : "false") << ",\"sdk_fingerprint\":"
              << std::quoted(selection.sdk_fingerprint) << ",\"validation_errors\":" << (validation ? "0" : "null")
              << ",\"pixels_checked\":" << pixels << ",\"geometry_pixels_checked\":" << geometry_pixels
              << ",\"invalid_geometry_cases\":" << rejected_cases << ",\"invalid_dpi_cases\":" << invalid_dpi
              << ",\"frame_cache_checks\":" << cache_checks
              << ",\"viewport_pixels_checked\":" << viewport_pixels
              << ",\"composition_pixels_checked\":" << composition.compared << ",\"composition_pixels_exact\":" << composition.exact
              << ",\"composition_max_channel_delta\":" << composition.max_channel_delta
              << ",\"visual_pixels_checked\":" << visual.pixels
              << ",\"visual_max_channel_delta\":" << visual.max_channel_delta
              << ",\"visual_max_geometry_upload_bytes\":" << visual.max_geometry_upload
              << ",\"deep_opacity_layers\":" << deep_layer_count << ",\"deep_opacity_alpha\":" << composition.deep_alpha
#ifdef _WIN32
              << ",\"glyph_reference_pixels\":" << glyphs.reference_pixels << ",\"glyph_atlas_pages\":" << glyphs.atlas_pages
              << ",\"glyph_cached_entries\":" << glyphs.cached_glyphs << ",\"glyph_color_layers\":" << glyphs.color_layers
              << ",\"glyph_texture_uploads\":" << glyphs.texture_uploads
#endif
              << "}\n";
}
} // namespace

int main(int argc, char** argv) {
    try {
        const auto mode = argc == 2 ? std::string_view(argv[1]) : std::string_view{};
        if (mode == "--mock") mockContracts();
        else if (mode == "--warp") gpuContracts(sdk::AdapterClass::software, false);
        else if (mode == "--vulkan-hardware") gpuContracts(sdk::AdapterClass::hardware, true, sdk::Backend::vulkan);
        else if (mode == "--vulkan-software") gpuContracts(sdk::AdapterClass::software, true, sdk::Backend::vulkan);
        else if (mode == "--hardware" || mode == "--validation") gpuContracts(sdk::AdapterClass::hardware, mode == "--validation");
        else throw std::runtime_error("Use --mock, --warp, --hardware, --validation, --vulkan-hardware or --vulkan-software");
    } catch (const std::exception& failure) {
        std::cerr << failure.what() << '\n';
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}

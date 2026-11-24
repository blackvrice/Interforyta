#include <graphics-ui/sdk/renderer.hpp>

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
    check(selection.route == sdk::Route::mock && !selection.adapter && !selection.capabilities.rgba8_offscreen &&
          !selection.capabilities.opaque_integer_rectangles && !selection.capabilities.indexed_geometry &&
          !selection.capabilities.rgba8_texture_upload && !selection.capabilities.display_list_source_over && selection.fallback_reason &&
          selection.fallback_reason->code == sdk::ErrorCode::unsupported_backend && selection.sdk_fingerprint.size() == 64,
          "Mock route was reported as a GPU capability");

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
    const GeometryScene scene;
    check(rejected(renderer->renderGeometry(scene.view(), target), sdk::ErrorCode::unsupported_capability),
          "Mock reported a successful geometry render");
    std::cout << "{\"route\":\"mock\",\"sdk_fingerprint\":" << std::quoted(selection.sdk_fingerprint)
              << ",\"recorded_draws\":3,\"unsupported_backend\":true,\"thread_affinity\":true"
              << ",\"invalid_geometry_cases\":" << rejected_cases << ",\"invalid_dpi_cases\":" << invalid_dpi << "}\n";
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
              mixed->selection().route == sdk::Route::d3d12, "Explicit per-frame fallback did not preserve route and reason");
        pixels += verifyPixels(*mixed, list, target, false, false);
    }
    const auto rejected_cases = verifyGeometryRejections(*renderer);
    const auto geometry_pixels = geometryContracts(*renderer, validation);
    const auto invalid_dpi = verifyDpiRejections(*renderer, list);
    const auto composition = compositionContracts(*renderer, validation);
    std::cout << "{\"route\":\"d3d12\",\"adapter\":" << std::quoted(selection.adapter->name)
              << ",\"adapter_id\":" << selection.adapter->id.value << ",\"software\":"
              << (kind == sdk::AdapterClass::software ? "true" : "false") << ",\"sdk_fingerprint\":"
              << std::quoted(selection.sdk_fingerprint) << ",\"validation_errors\":" << (validation ? "0" : "null")
              << ",\"pixels_checked\":" << pixels << ",\"geometry_pixels_checked\":" << geometry_pixels
              << ",\"invalid_geometry_cases\":" << rejected_cases << ",\"invalid_dpi_cases\":" << invalid_dpi
              << ",\"composition_pixels_checked\":" << composition.compared << ",\"composition_pixels_exact\":" << composition.exact
              << ",\"composition_max_channel_delta\":" << composition.max_channel_delta
              << ",\"deep_opacity_layers\":" << deep_layer_count << ",\"deep_opacity_alpha\":" << composition.deep_alpha << "}\n";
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

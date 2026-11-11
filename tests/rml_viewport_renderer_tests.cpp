#include "../benchmarks/competitors/common/runtime_components_gl_frame.hpp"
#include "../benchmarks/competitors/rmlui/components_viewport_renderer.hpp"
#include <array>
#include <iostream>
#include <stdexcept>

namespace {
struct Painted {
    r4::RgbFrame frame;
    std::uint64_t draws;
};

template<class Renderer>
Painted paint(r4::GlCapture& capture, Renderer& renderer, int width, Rml::Vector2f translation,
              const Rml::Matrix4f* transform) {
    std::array<Rml::Vertex, 4> vertices{};
    vertices[0].position = {0, 0};
    vertices[1].position = {40, 0};
    vertices[2].position = {40, 40};
    vertices[3].position = {0, 40};
    for (auto& vertex : vertices)
        vertex.colour = {255, 255, 255, 255};
    const std::array<int, 6> indices{0, 1, 2, 0, 2, 3};
    const auto geometry = renderer.CompileGeometry({vertices.data(), vertices.size()}, {indices.data(), indices.size()});
    if (!geometry)
        throw std::runtime_error("R4 test geometry compilation failed");
    capture.begin(width);
    renderer.SetViewport(width, r4::frame_height);
    renderer.BeginFrame();
    renderer.SetTransform(transform);
    r4::renderer_work_counters = r4::RendererWork{"measured"};
    renderer.RenderGeometry(geometry, translation, {});
    renderer.EndFrame();
    auto frame = capture.readback(width);
    const auto draws = r4::renderer_work_counters.draw_calls;
    renderer.ReleaseGeometry(geometry);
    return {std::move(frame), draws};
}
}

int main() try {
    r4::GlCapture capture;
    RenderInterface_GL2 baseline;
    ViewportRenderer optimized;
    const auto transform = Rml::Matrix4f::Translate(-1450, 0, 0);
    struct Case {
        int width;
        Rml::Vector2f position;
        const Rml::Matrix4f* transform;
        std::uint64_t draws;
        bool visible;
    };
    const std::array<Case, 12> cases{{
        {1440, {40, 40}, nullptr, 1, true},
        {1440, {40, 950}, nullptr, 0, false},
        {1440, {-100, 40}, nullptr, 0, false},
        {1440, {1500, 40}, nullptr, 0, false},
        {1440, {40, -100}, nullptr, 0, false},
        {1440, {1420, 40}, nullptr, 1, true},
        {1440, {40, 880}, nullptr, 1, true},
        {1440, {1440, 40}, nullptr, 1, false},
        {800, {850, 40}, nullptr, 0, false},
        {1440, {850, 40}, nullptr, 1, true},
        {1440, {1500, 40}, &transform, 1, true},
        {1440, {1500, 40}, nullptr, 0, false},
    }};
    for (const auto& test : cases) {
        const auto before = paint(capture, baseline, test.width, test.position, test.transform);
        const auto after = paint(capture, optimized, test.width, test.position, test.transform);
        const bool visible = std::find(before.frame.pixels.begin(), before.frame.pixels.end(), 255) != before.frame.pixels.end();
        if (visible != test.visible || before.frame.pixels != after.frame.pixels || before.draws != 1 || after.draws != test.draws)
            throw std::runtime_error("R4 viewport culling changed pixels or submitted unexpected draws");
    }
    if (optimized.CompileGeometry({}, {}) != 0)
        throw std::runtime_error("R4 empty geometry must return the empty handle");
    optimized.ReleaseGeometry(0);
    std::cout << "R4 viewport renderer passed 12 pixel/draw cases and empty geometry handling\n";
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}

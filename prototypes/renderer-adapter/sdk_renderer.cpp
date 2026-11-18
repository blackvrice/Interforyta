#include "sdk_renderer.hpp"
#include <algorithm>
#include <cstring>

namespace graphics_ui::sdk_study {
namespace {
struct Vertex {
    float x, y, u, v;
    Pixel tint;
};
static_assert(sizeof(Vertex) == 20);

constexpr std::string_view shader = R"(
struct Vertex { float2 position : POSITION; float2 uv : TEXCOORD; float4 tint : COLOR; };
struct Fragment { float4 position : SV_Position; float2 uv : TEXCOORD; float4 tint : COLOR; };
Texture2D image : register(t0);
SamplerState nearest : register(s0);
Fragment VS(Vertex input) {
    Fragment result;
    result.position = float4(input.position, 0.0, 1.0);
    result.uv = input.uv;
    result.tint = input.tint;
    return result;
}
float4 PS(Fragment input) : SV_Target0 {
    float4 color = image.Sample(nearest, input.uv) * input.tint;
    clip(color.a - (0.5 / 255.0));
    return color;
}
)";

gfx::Color linear(Pixel pixel) {
    return {pixel[0] / 255.0f, pixel[1] / 255.0f, pixel[2] / 255.0f, pixel[3] / 255.0f};
}

template<class T>
gfx::BufferPtr upload(gfx::Device& device, std::span<const T> input) {
    const auto bytes = std::as_bytes(input);
    auto buffer = require(device.createBuffer({bytes.size(), gfx::Memory::Upload}), "Create upload buffer");
    require(buffer->write(0, bytes), "Write upload buffer");
    return buffer;
}

struct TextureUpload {
    gfx::TexturePtr texture;
    gfx::BufferPtr buffer;
};
TextureUpload upload_atlas(gfx::Device& device, gfx::CommandList& cmd, const Bitmap& sheet) {
    const auto width = static_cast<std::uint32_t>(sheet.width);
    const auto height = static_cast<std::uint32_t>(sheet.height);
    auto texture = require(device.createTexture({width, height, gfx::Format::RGBA8UNorm}), "Create atlas texture");
    const auto fp = texture->footprint();
    if (fp.height != height || fp.rowBytes != width * sizeof(Pixel) || fp.rowPitch < fp.rowBytes ||
        fp.size < std::uint64_t(fp.rowPitch) * (height - 1) + fp.rowBytes)
        throw std::runtime_error("Unexpected SDK atlas footprint");
    std::vector<std::byte> rows(static_cast<std::size_t>(fp.size));
    for (std::uint32_t y = 0; y < height; ++y)
        std::memcpy(rows.data() + std::size_t(y) * fp.rowPitch, sheet.pixels.data() + std::size_t(y) * width, fp.rowBytes);
    auto buffer = upload(device, std::span<const std::byte>(rows));
    require(cmd.transition(texture, gfx::ResourceState::CopyDestination), "Transition atlas to copy destination");
    require(cmd.copyBufferToTexture(buffer, texture), "Copy atlas to GPU");
    require(cmd.transition(texture, gfx::ResourceState::ShaderRead), "Transition atlas to shader read");
    return {std::move(texture), std::move(buffer)};
}

void geometry(const DrawPlan& plan, std::vector<Vertex>& vertices, std::vector<std::uint32_t>& indices) {
    vertices.reserve(plan.quads.size() * 4);
    indices.reserve(plan.quads.size() * 6);
    for (const auto& quad : plan.quads) {
        const auto d = quad.destination, s = quad.source;
        const auto& sheet = plan.atlas.at(static_cast<unsigned>(quad.page));
        const auto x = [&](int v) { return 2.0f * v / plan.width - 1.0f; };
        const auto y = [&](int v) { return 1.0f - 2.0f * v / plan.height; };
        const float u0 = float(s.x) / sheet.width, u1 = float(s.x + s.width) / sheet.width;
        const float v0 = float(s.y) / sheet.height, v1 = float(s.y + s.height) / sheet.height;
        const float l = x(d.x), r = x(d.x + d.width), t = y(d.y), b = y(d.y + d.height);
        const auto base = static_cast<std::uint32_t>(vertices.size());
        vertices.insert(vertices.end(), {{l, t, u0, v0, quad.tint}, {r, t, u1, v0, quad.tint},
            {r, b, u1, v1, quad.tint}, {l, b, u0, v1, quad.tint}});
        indices.insert(indices.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
    }
}
} // namespace

Renderer::Renderer(gfx::DeviceDesc desc) : device_(require(gfx::createDevice(desc), "Create SDK device")) {
    const auto& caps = device_->caps();
    if (!caps.vertexInput || !caps.indexedDrawing || !caps.bindingLayouts)
        throw std::runtime_error("SDK device lacks indexed textured geometry");
    pipeline_.vertex = require(gfx::compileHlsl(shader, "VS", gfx::ShaderStage::Vertex), "Compile SDK vertex shader");
    pipeline_.fragment = require(gfx::compileHlsl(shader, "PS", gfx::ShaderStage::Fragment), "Compile SDK pixel shader");
    pipeline_.alphaBlend = true;
    pipeline_.vertexLayout.buffers = {{0, sizeof(Vertex)}};
    pipeline_.vertexLayout.attributes = {{"POSITION", 0, gfx::VertexFormat::Float2, 0, offsetof(Vertex, x)},
        {"TEXCOORD", 0, gfx::VertexFormat::Float2, 0, offsetof(Vertex, u)},
        {"COLOR", 0, gfx::VertexFormat::UNorm8x4, 0, offsetof(Vertex, tint)}};
    pipeline_.bindingLayout.entries = {{gfx::BindingType::Texture2D, 0, 1, 0, gfx::ShaderVisibility::Fragment}};
    pipeline_.bindingLayout.samplers = {{0, 0, gfx::ShaderVisibility::Fragment, gfx::SamplerFilter::Point}};
}

Readback Renderer::submit(const DrawPlan& plan, bool measure_render_pass) {
    auto& gpu = *device_;
    auto cmd = require(gpu.createCommandList(), "Create SDK command list");
    auto target = require(gpu.createTexture({static_cast<std::uint32_t>(plan.width), static_cast<std::uint32_t>(plan.height),
                                             gfx::Format::RGBA8UNorm, true}), "Create UI render target");
    const auto footprint = target->footprint();
    auto readback = require(gpu.createBuffer({footprint.size, gfx::Memory::Readback}), "Create UI readback buffer");
    require(cmd->begin(), "Begin SDK command list");

    gfx::PipelinePtr pipeline;
    gfx::BufferPtr vertex_buffer, index_buffer;
    std::array<TextureUpload, static_cast<unsigned>(Page::count)> pages;
    if (!plan.batches.empty()) {
        pipeline = require(gpu.createGraphicsPipeline(pipeline_), "Create textured pipeline");
        std::vector<Vertex> vertices;
        std::vector<std::uint32_t> indices;
        geometry(plan, vertices, indices);
        vertex_buffer = upload(gpu, std::span<const Vertex>(vertices));
        index_buffer = upload(gpu, std::span<const std::uint32_t>(indices));
        require(cmd->transition(vertex_buffer, gfx::ResourceState::VertexBuffer), "Transition vertex upload to vertex read");
        require(cmd->transition(index_buffer, gfx::ResourceState::IndexBuffer), "Transition index upload to index read");
        for (unsigned page = 0; page < pages.size(); ++page) {
            if (std::any_of(plan.batches.begin(), plan.batches.end(), [&](const Batch& batch) {
                    return static_cast<unsigned>(batch.page) == page;
                })) pages[page] = upload_atlas(gpu, *cmd, plan.atlas[page]);
        }
    }
    require(cmd->transition(target, gfx::ResourceState::RenderTarget), "Transition UI render target");
    if (measure_render_pass) require(cmd->writeTimestamp(0), "Write render-pass begin timestamp");
    require(cmd->beginRenderPass(target, linear(background)), "Begin UI render pass");
    if (pipeline) {
        require(cmd->setPipeline(pipeline), "Set textured pipeline");
        require(cmd->bindVertexBuffer(0, vertex_buffer, sizeof(Vertex)), "Bind UI vertices");
        require(cmd->bindIndexBuffer(index_buffer, gfx::IndexFormat::UInt32), "Bind UI indices");
        for (const auto& batch : plan.batches) {
            const auto [x, y, w, h] = batch.clip;
            require(cmd->setScissor(x, y, w, h), "Set ordered UI scissor");
            require(cmd->bindResources({{{0, 0, pages.at(static_cast<unsigned>(batch.page)).texture}}, {}}), "Bind atlas page");
            require(cmd->drawIndexed(batch.count, 1, batch.first_index), "Draw indexed UI batch");
        }
    }
    require(cmd->endRenderPass(), "End UI render pass");
    if (measure_render_pass) {
        require(cmd->writeTimestamp(1), "Write render-pass end timestamp");
        require(cmd->resolveTimestamps(), "Resolve render-pass timestamps");
    }
    require(cmd->transition(target, gfx::ResourceState::CopySource), "Transition UI target to copy source");
    require(cmd->copyTextureToBuffer(target, readback), "Copy UI target to readback");
    require(cmd->end(), "Close SDK command list");
    const auto fence = require(gpu.queue().submit(*cmd), "Submit UI frame");
    // Only the separate timestamp case keeps a caller-owned command list after submission.
    return {fence, std::move(readback), footprint, plan.width, plan.height, measure_render_pass ? std::move(cmd) : nullptr};
}

Bitmap Renderer::finish(const Readback& frame) {
    require(device_->queue().wait(frame.fence), "Wait for UI fence");
    const auto& fp = frame.footprint;
    const auto row_size = static_cast<std::uint32_t>(frame.width) * sizeof(Pixel);
    const auto height = static_cast<std::uint32_t>(frame.height);
    const auto bytes = require(frame.buffer->read(0, fp.size), "Read UI RGBA pixels");
    if (fp.height != height || fp.rowBytes != row_size || fp.rowPitch < row_size ||
        bytes.size() < std::uint64_t(fp.rowPitch) * (height - 1) + row_size)
        throw std::runtime_error("Unexpected SDK readback footprint");
    Bitmap rendered{frame.width, frame.height, std::vector<Pixel>(std::size_t(frame.width) * frame.height)};
    for (std::uint32_t y = 0; y < height; ++y)
        std::memcpy(rendered.pixels.data() + std::size_t(y) * frame.width, bytes.data() + std::size_t(y) * fp.rowPitch, row_size);
    return rendered;
}

void Renderer::recover() { device_ = require(device_->recover(), "Recover SDK device"); }

} // namespace graphics_ui::sdk_study

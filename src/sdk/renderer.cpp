#include <graphics-ui/sdk/renderer.hpp>

#include <graphics/Graphics.hpp>

#include "glyph_atlas.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <exception>
#include <limits>
#include <new>
#include <stdexcept>
#include <string_view>
#include <thread>
#include <type_traits>
#include <utility>

namespace graphics_ui::sdk {
namespace {
using core::LayoutRect;
using core::RenderColor;

ErrorCode translate(gfx::ErrorCode code) noexcept {
    switch (code) {
    case gfx::ErrorCode::InvalidArgument: return ErrorCode::invalid_argument;
    case gfx::ErrorCode::InvalidState: return ErrorCode::invalid_state;
    case gfx::ErrorCode::WrongDevice: return ErrorCode::wrong_device;
    case gfx::ErrorCode::Unsupported: return ErrorCode::unsupported_capability;
    case gfx::ErrorCode::OutOfMemory: return ErrorCode::out_of_memory;
    case gfx::ErrorCode::DeviceLost: return ErrorCode::device_lost;
    case gfx::ErrorCode::Timeout: return ErrorCode::timeout;
    case gfx::ErrorCode::BackendFailure: return ErrorCode::backend_failure;
    }
    return ErrorCode::backend_failure;
}

Error sdkError(std::string_view operation, const gfx::Error& error) {
    return {translate(error.code), std::string(operation) + ": " + error.message, error.nativeCode};
}

struct SdkFailure { Error error; };

template<class T>
T checked(gfx::Result<T> result, std::string_view operation) {
    if (!result) throw SdkFailure{sdkError(operation, result.error())};
    if constexpr (!std::is_void_v<T>) return std::move(*result);
}

bool validBackend(Backend backend) noexcept {
    return backend == Backend::d3d12 || backend == Backend::vulkan || backend == Backend::metal;
}

bool validOptions(const Options& options) noexcept {
    return validBackend(options.backend) && (!options.exact_adapter || options.exact_adapter->backend == options.backend) &&
        (options.adapter_class == AdapterClass::hardware || options.adapter_class == AdapterClass::software) &&
        (options.surface == SurfaceKind::offscreen || options.surface == SurfaceKind::presentation) &&
        (options.fallback == Fallback::none || options.fallback == Fallback::mock);
}

bool mayUseMock(const Options& options) noexcept {
    return options.fallback == Fallback::mock && !options.validation && options.surface == SurfaceKind::offscreen;
}

bool creationFallback(const Options& options, ErrorCode code) noexcept {
    return mayUseMock(options) && !options.exact_adapter &&
        (code == ErrorCode::unsupported_backend || code == ErrorCode::adapter_not_found || code == ErrorCode::unsupported_capability);
}

static_assert(sizeof(RenderColor) == 4 && sizeof(std::uint32_t) == 4 && sizeof(float) == 4);
static_assert(std::is_standard_layout_v<GeometryVertex> && std::is_trivially_copyable_v<GeometryVertex> &&
              offsetof(GeometryVertex, x) == 0 && offsetof(GeometryVertex, y) == 4 &&
              offsetof(GeometryVertex, u) == 8 && offsetof(GeometryVertex, v) == 12 &&
              offsetof(GeometryVertex, color) == 16 && sizeof(GeometryVertex) == 20 &&
              alignof(GeometryVertex) == alignof(float));
constexpr std::size_t max_buffer_view_bytes = std::numeric_limits<std::uint32_t>::max();

constexpr std::string_view shader = R"(
struct Vertex { float2 position : POSITION; float2 uv : TEXCOORD; float4 color : COLOR; };
struct Fragment { float4 position : SV_Position; float2 uv : TEXCOORD; float4 color : COLOR; };
Texture2D image : register(t0);
Texture2D opacity : register(t1);
Texture2D transmittance : register(t2);
SamplerState pointClamp : register(s0);
Fragment VS(Vertex input) {
    Fragment result;
    result.position = float4(input.position, 0.0, 1.0);
    result.uv = input.uv;
    result.color = input.color;
    return result;
}
float4 SolidPS(Fragment input) : SV_Target0 { return input.color; }
float4 TexturedPS(Fragment input) : SV_Target0 { return image.Sample(pointClamp, input.uv) * input.color; }
struct Accumulated { float4 color : SV_Target0; float4 opacity : SV_Target1; float4 transmission : SV_Target2; };
Accumulated accumulate(float4 color) {
    Accumulated result;
    result.color = color;
    result.opacity = float4(1.0, 0.0, 0.0, color.a);
    result.transmission = float4(0.0, 0.0, 0.0, color.a * (2.0 - color.a));
    return result;
}
Accumulated AccumulatePS(Fragment input) { return accumulate(input.color); }
Accumulated GlyphPS(Fragment input) {
    float4 color = input.color;
    if (input.uv.x >= 0.0) color.a *= image.Load(int3(int2(input.uv), 0)).a;
    return accumulate(color);
}
float4 ResolvePS(Fragment input) : SV_Target0 {
    int3 pixel = int3(int2(input.position.xy), 0);
    float coverage = opacity.Load(pixel).r;
    float alpha = coverage > 0.5 ? 1.0 - sqrt(transmittance.Load(pixel).r) : coverage;
    float3 rgb = coverage > 0.0 ? saturate(image.Load(pixel).rgb / coverage) : input.color.rgb;
    return float4(rgb, alpha);
}
)";

gfx::Color clearColor(RenderColor color) noexcept {
    return {color.red / 255.0f, color.green / 255.0f, color.blue / 255.0f, color.alpha / 255.0f};
}

struct Pipelines { gfx::PipelinePtr solid, textured, accumulate, glyphs, resolve; };

Pipelines createPipelines(gfx::Device& device, const gfx::DeviceCaps& caps, bool supports_text) {
    gfx::GraphicsPipelineDesc desc;
    desc.colorFormat = gfx::Format::RGBA8UNorm;
    desc.vertex = checked(gfx::compileHlsl(shader, "VS", gfx::ShaderStage::Vertex), "Compile geometry vertex shader");
    desc.fragment = checked(gfx::compileHlsl(shader, "SolidPS", gfx::ShaderStage::Fragment), "Compile solid pixel shader");
    desc.vertexLayout.buffers = {{0, sizeof(GeometryVertex)}};
    desc.vertexLayout.attributes = {{"POSITION", 0, gfx::VertexFormat::Float2, 0, offsetof(GeometryVertex, x)},
                                    {"TEXCOORD", 0, gfx::VertexFormat::Float2, 0, offsetof(GeometryVertex, u)},
                                    {"COLOR", 0, gfx::VertexFormat::UNorm8x4, 0, offsetof(GeometryVertex, color)}};
    Pipelines pipelines;
    pipelines.solid = checked(device.createGraphicsPipeline(desc), "Create RGBA8 solid pipeline");
    if (caps.bindingLayouts) {
        desc.fragment = checked(gfx::compileHlsl(shader, "TexturedPS", gfx::ShaderStage::Fragment), "Compile textured pixel shader");
        desc.bindingLayout.entries = {{gfx::BindingType::Texture2D, 0, 1, 0, gfx::ShaderVisibility::Fragment}};
        desc.bindingLayout.samplers = {{0, 0, gfx::ShaderVisibility::Fragment, gfx::SamplerFilter::Point, gfx::SamplerAddress::Clamp}};
        pipelines.textured = checked(device.createGraphicsPipeline(desc), "Create RGBA8 textured pipeline");
        if (caps.multipleRenderTargets) {
            // The pinned SDK blends RGB with source-over factors and overwrites the alpha channel.
            // RGB attachments accumulate opacity and squared transmittance using their own source alpha.
            desc.bindingLayout = {};
            desc.renderTargets = gfx::RenderTargetLayout{{gfx::Format::RGBA16Float, gfx::Format::RGBA16Float,
                                                         gfx::Format::RGBA16Float}, {}};
            desc.alphaBlend = true;
            desc.fragment = checked(gfx::compileHlsl(shader, "AccumulatePS", gfx::ShaderStage::Fragment),
                                    "Compile source-over accumulation shader");
            pipelines.accumulate = checked(device.createGraphicsPipeline(desc), "Create source-over accumulation pipeline");
            if (supports_text) {
                desc.bindingLayout.entries = {{gfx::BindingType::Texture2D, 0, 1, 0, gfx::ShaderVisibility::Fragment}};
                desc.fragment = checked(gfx::compileHlsl(shader, "GlyphPS", gfx::ShaderStage::Fragment), "Compile glyph shader");
                pipelines.glyphs = checked(device.createGraphicsPipeline(desc), "Create glyph composition pipeline");
            }
            desc.renderTargets.reset();
            desc.alphaBlend = false;
            desc.bindingLayout.entries = {{gfx::BindingType::Texture2D, 0, 3, 0, gfx::ShaderVisibility::Fragment}};
            desc.fragment = checked(gfx::compileHlsl(shader, "ResolvePS", gfx::ShaderStage::Fragment),
                                    "Compile straight RGBA resolve shader");
            pipelines.resolve = checked(device.createGraphicsPipeline(desc), "Create RGBA8 resolve pipeline");
        }
    }
    return pipelines;
}

std::pair<double, double> clipPosition(double x, double y, OffscreenTarget target) noexcept {
    return {2 * x / target.width - 1, 1 - 2 * y / target.height};
}

bool validFormat(Format format) noexcept {
    return format == Format::rgba8_unorm || format == Format::bgra8_unorm || format == Format::rgba16_float;
}

Result<void> validateTarget(OffscreenTarget target) {
    if (target.width == 0 || target.height == 0 || !validFormat(target.format))
        return std::unexpected(Error{ErrorCode::invalid_argument, "Invalid offscreen target"});
    if (target.width > max_buffer_view_bytes / sizeof(RenderColor) ||
        std::uint64_t{target.width} * target.height > std::numeric_limits<std::size_t>::max() / sizeof(RenderColor))
        return std::unexpected(Error{ErrorCode::limit_exceeded, "Offscreen image dimensions exceed the readback size"});
    return {};
}

struct PixelRect {
    std::uint32_t left, top, right, bottom;
    bool operator==(const PixelRect&) const = default;
};

PixelRect intersect(PixelRect first, PixelRect second) noexcept {
    return {std::max(first.left, second.left), std::max(first.top, second.top),
            std::min(first.right, second.right), std::min(first.bottom, second.bottom)};
}

PixelRect toPixels(LayoutRect bounds, OffscreenTarget target, double scale) noexcept {
    // A pixel is covered when its center is in the half-open logical rectangle.
    const auto edge = [scale](double logical, std::uint32_t limit) {
        return static_cast<std::uint32_t>(std::clamp(std::ceil(logical * scale - 0.5), 0.0, double(limit)));
    };
    return {edge(bounds.x, target.width), edge(bounds.y, target.height),
            edge(bounds.x + bounds.width, target.width), edge(bounds.y + bounds.height, target.height)};
}

struct DrawBatch {
    PixelRect clip;
    std::uint32_t first_index, index_count;
};

struct DisplayGeometry {
    std::vector<GeometryVertex> vertices;
    std::vector<std::uint32_t> indices;
    std::vector<DrawBatch> batches;
    bool source_over{};
    bool uses_glyphs{};
};

struct CachedFrame {
    OffscreenTarget target;
    double dpi_scale;
    std::vector<core::RenderCommand> commands;
    std::vector<RenderColor> pixels;
};

Result<void> appendQuad(DisplayGeometry& geometry, LayoutRect bounds, PixelRect clip, OffscreenTarget target,
                        RenderColor color, std::optional<PixelRect> atlas = {}) {
    if (geometry.vertices.size() > max_buffer_view_bytes / sizeof(GeometryVertex) - 4 ||
        geometry.indices.size() > max_buffer_view_bytes / sizeof(std::uint32_t) - 6)
        return std::unexpected(Error{ErrorCode::limit_exceeded, "Display geometry exceeds the SDK buffer view sizes"});
    const auto [clip_left, clip_top] = clipPosition(bounds.x, bounds.y, target);
    const auto [clip_right, clip_bottom] = clipPosition(bounds.x + bounds.width, bounds.y + bounds.height, target);
    const auto left = static_cast<float>(clip_left), right = static_cast<float>(clip_right);
    const auto top = static_cast<float>(clip_top), bottom = static_cast<float>(clip_bottom);
    // A negative atlas coordinate marks a solid quadrilateral when both draw types share the glyph pipeline.
    const auto u0 = atlas ? static_cast<float>(atlas->left) : -1.0f;
    const auto v0 = atlas ? static_cast<float>(atlas->top) : 0.0f;
    const auto u1 = atlas ? static_cast<float>(atlas->right) : -1.0f;
    const auto v1 = atlas ? static_cast<float>(atlas->bottom) : 0.0f;
    const auto base = static_cast<std::uint32_t>(geometry.vertices.size());
    geometry.vertices.insert(geometry.vertices.end(), {
        {left, top, u0, v0, color}, {right, top, u1, v0, color},
        {right, bottom, u1, v1, color}, {left, bottom, u0, v1, color}});
    if (geometry.batches.empty() || geometry.batches.back().clip != clip)
        geometry.batches.push_back({clip, static_cast<std::uint32_t>(geometry.indices.size()), 0});
    geometry.batches.back().index_count += 6;
    geometry.indices.insert(geometry.indices.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
    return {};
}

Result<DisplayGeometry> prepare(const core::RenderRecording& recording, OffscreenTarget target,
                                DisplayListOptions options, bool supports_source_over, detail::GlyphAtlas* glyph_atlas) {
    if (target.format != Format::rgba8_unorm)
        return std::unexpected(Error{ErrorCode::unsupported_target, "The GPU route supports RGBA8 offscreen targets"});
    checked(gfx::validateTextureDescription({target.width, target.height, gfx::Format::RGBA8UNorm, true}),
            "Validate display target");
    const PixelRect viewport{0, 0, target.width, target.height};
    DisplayGeometry geometry;
    for (const auto& draw : recording.draws()) {
        const auto clip = draw.clip ? toPixels(*draw.clip, target, options.dpi_scale) : viewport;
        const auto bounds = std::visit([&](const auto& command) {
            return toPixels(command.bounds, target, options.dpi_scale);
        }, draw.command);
        const auto visible = intersect(bounds, clip);
        if (visible.left >= visible.right || visible.top >= visible.bottom) continue;
        if (const auto* fill = std::get_if<core::FillRect>(&draw.command)) {
            if (fill->color.alpha != 255) {
                if (!supports_source_over)
                    return std::unexpected(Error{ErrorCode::unsupported_command, "The device lacks the display-list composition path"});
                geometry.source_over = true;
            }
            // The solid has no varying texture coordinates, so clipping its pixel edges preserves coverage.
            const LayoutRect pixels{double(visible.left), double(visible.top), double(visible.right - visible.left),
                                    double(visible.bottom - visible.top)};
            if (auto result = appendQuad(geometry, pixels, viewport, target, fill->color); !result)
                return std::unexpected(std::move(result.error()));
        } else {
            if (!glyph_atlas)
                return std::unexpected(Error{ErrorCode::unsupported_command, "The device lacks the DirectWrite glyph path"});
            const auto glyphs = glyph_atlas->layout(std::get<core::DrawText>(draw.command), options.dpi_scale);
            if (!glyphs) return std::unexpected(glyphs.error());
            for (const auto& glyph : *glyphs) {
                const LayoutRect pixels{double(glyph.left), double(glyph.top), double(glyph.width), double(glyph.height)};
                if (pixels.x >= visible.right || pixels.y >= visible.bottom ||
                    pixels.x + pixels.width <= visible.left || pixels.y + pixels.height <= visible.top) continue;
                const PixelRect texels{glyph.atlas_x, glyph.atlas_y, glyph.atlas_x + glyph.width, glyph.atlas_y + glyph.height};
                const bool needs_clip = pixels.x < visible.left || pixels.y < visible.top ||
                    pixels.x + pixels.width > visible.right || pixels.y + pixels.height > visible.bottom;
                if (auto result = appendQuad(geometry, pixels, needs_clip ? visible : viewport, target, glyph.color, texels); !result)
                    return std::unexpected(std::move(result.error()));
                geometry.source_over = geometry.uses_glyphs = true;
            }
        }
    }
    if (geometry.source_over) {
        if (geometry.vertices.size() > max_buffer_view_bytes / sizeof(GeometryVertex) - 3)
            return std::unexpected(Error{ErrorCode::limit_exceeded, "Display resolve exceeds the SDK vertex buffer size"});
        geometry.vertices.insert(geometry.vertices.end(), {
            {-1, -1, 0, 0, target.clear}, {-1, 3, 0, 0, target.clear}, {3, -1, 0, 0, target.clear}});
    }
    return geometry;
}

Result<void> validateTextureView(TextureView texture) {
    if (!validFormat(texture.format) || !texture.width || !texture.height)
        return std::unexpected(Error{ErrorCode::invalid_argument, "Invalid source texture description"});
    if (texture.format != Format::rgba8_unorm)
        return std::unexpected(Error{ErrorCode::unsupported_target, "Texture upload supports RGBA8 source data"});
    checked(gfx::validateTextureDescription({texture.width, texture.height, gfx::Format::RGBA8UNorm}),
            "Validate source texture");
    const auto row_bytes = std::size_t{texture.width} * sizeof(RenderColor);
    if (texture.row_stride_bytes < row_bytes || texture.row_stride_bytes % sizeof(RenderColor) != 0)
        return std::unexpected(Error{ErrorCode::invalid_argument, "Texture row stride must cover each row and align to a whole RGBA8 pixel"});
    // Compare before multiplying the caller's stride by the row count.
    if (texture.bytes.size() < row_bytes ||
        texture.height - 1 > (texture.bytes.size() - row_bytes) / texture.row_stride_bytes)
        return std::unexpected(Error{ErrorCode::invalid_argument, "Texture source does not contain all rows"});
    return {};
}

Result<void> validateGeometry(GeometryView geometry, OffscreenTarget target) {
    if (geometry.vertices.empty() != geometry.indices.empty() || geometry.indices.size() % 3 ||
        (geometry.indices.empty() && geometry.texture))
        return std::unexpected(Error{ErrorCode::invalid_argument, "Geometry requires vertices and complete indexed triangles"});
    if (geometry.vertices.size() > max_buffer_view_bytes / sizeof(GeometryVertex) ||
        geometry.indices.size() > max_buffer_view_bytes / sizeof(std::uint32_t))
        return std::unexpected(Error{ErrorCode::limit_exceeded, "Geometry exceeds the SDK buffer view sizes"});
    for (const auto index : geometry.indices) {
        if (index >= geometry.vertices.size())
            return std::unexpected(Error{ErrorCode::invalid_argument, "Geometry index is outside the vertex view"});
    }
    constexpr auto max_clip_coordinate = std::numeric_limits<float>::max();
    for (const auto& vertex : geometry.vertices) {
        const auto [x, y] = clipPosition(vertex.x, vertex.y, target);
        if (!std::isfinite(x) || std::abs(x) > max_clip_coordinate || !std::isfinite(y) || std::abs(y) > max_clip_coordinate ||
            !(vertex.u >= 0 && vertex.u <= 1 && vertex.v >= 0 && vertex.v <= 1))
            return std::unexpected(Error{ErrorCode::invalid_argument, "Geometry needs finite positions and UVs in [0, 1]"});
    }
    if (geometry.texture) return validateTextureView(*geometry.texture);
    return {};
}

gfx::TextureFootprint checkedFootprint(const gfx::Texture& texture, std::uint32_t width, std::uint32_t height) {
    const auto footprint = texture.footprint();
    const auto row_bytes = std::uint64_t{width} * sizeof(RenderColor);
    const auto required = std::uint64_t{footprint.rowPitch} * (height - 1) + row_bytes;
    if (footprint.height != height || footprint.rowBytes != row_bytes || footprint.rowPitch < row_bytes ||
        footprint.size < required || footprint.size > std::numeric_limits<std::size_t>::max())
        throw SdkFailure{{ErrorCode::backend_failure, "SDK returned an invalid RGBA8 texture footprint"}};
    return footprint;
}

gfx::BufferPtr uploadBuffer(gfx::Device& device, std::span<const std::byte> bytes) {
    auto buffer = checked(device.createBuffer({bytes.size(), gfx::Memory::Upload}), "Create upload buffer");
    checked(buffer->write(0, bytes), "Write upload buffer");
    return buffer;
}

struct TextureUpload { gfx::TexturePtr texture; gfx::BufferPtr upload; std::uint64_t bytes{}; };

TextureUpload uploadTexture(gfx::Device& device, gfx::CommandList& commands, TextureView source) {
    auto texture = checked(device.createTexture({source.width, source.height, gfx::Format::RGBA8UNorm}), "Create sampled texture");
    const auto footprint = checkedFootprint(*texture, source.width, source.height);
    std::vector<std::byte> rows(static_cast<std::size_t>(footprint.size));
    for (std::size_t row = 0; row < source.height; ++row)
        std::memcpy(rows.data() + row * footprint.rowPitch, source.bytes.data() + row * source.row_stride_bytes,
                    footprint.rowBytes);
    auto upload = uploadBuffer(device, rows);
    checked(commands.transition(texture, gfx::ResourceState::CopyDestination), "Transition texture to copy destination");
    checked(commands.copyBufferToTexture(upload, texture), "Upload RGBA8 texture");
    checked(commands.transition(texture, gfx::ResourceState::ShaderRead), "Transition texture to shader read");
    return {std::move(texture), std::move(upload), footprint.size};
}

void drawGeometry(gfx::CommandList& commands, std::uint32_t index_count, std::span<const DrawBatch> batches,
                  PixelRect active_scissor, FrameStatistics& statistics) {
    if (batches.empty()) {
        checked(commands.drawIndexed(index_count), "Draw indexed geometry");
        ++statistics.draw_calls;
        return;
    }
    for (const auto& batch : batches) {
        // A new pass begins with the full target scissor on the pinned D3D12 route.
        if (batch.clip != active_scissor) {
            const auto [left, top, right, bottom] = batch.clip;
            checked(commands.setScissor(left, top, right - left, bottom - top), "Set display-list scissor");
            active_scissor = batch.clip;
            ++statistics.scissor_calls;
        }
        checked(commands.drawIndexed(batch.index_count, 1, batch.first_index), "Draw ordered display-list batch");
        ++statistics.draw_calls;
    }
}

Error coreError(core::ErrorCode error) {
    if (error == core::ErrorCode::out_of_memory) return {ErrorCode::out_of_memory, {}};
    if (error == core::ErrorCode::limit_exceeded) return {ErrorCode::limit_exceeded, "Display recording exceeds Core limits"};
    return {ErrorCode::invalid_argument, "Core rejected the display commands"};
}
} // namespace

Result<std::vector<AdapterInfo>> enumerateAdapters(Backend backend) {
    try {
        if (!validBackend(backend)) return std::unexpected(Error{ErrorCode::invalid_argument, "Invalid backend"});
        if (backend != Backend::d3d12 || !gfx::backendCompiled(gfx::Backend::D3D12))
            return std::unexpected(Error{ErrorCode::unsupported_backend, "The product GPU route requires D3D12"});
        auto listed = checked(gfx::enumerateAdapters(gfx::Backend::D3D12), "Enumerate D3D12 adapters");
        std::vector<AdapterInfo> result(std::size_t{0});
        result.reserve(listed.size());
        for (auto& adapter : listed) {
            result.push_back({{backend, adapter.id.value}, std::move(adapter.name),
                adapter.softwareAdapter ? AdapterClass::software : AdapterClass::hardware});
        }
        return result;
    } catch (SdkFailure& failure) {
        return std::unexpected(std::move(failure.error));
    } catch (const std::bad_alloc&) {
        return std::unexpected(Error{ErrorCode::out_of_memory, {}});
    }
}

struct Renderer::Impl {
    explicit Impl(Options options)
        : options(options), selection{Route::mock, {}, {}, {}, std::string(gfx::buildFingerprint())} {}

    std::optional<OffscreenImage> cachedImage(const core::DisplayList& list, OffscreenTarget target, double dpi_scale) {
        // Scene revisions describe publication, so different paint can share a revision.
        if (!cached_frame || cached_frame->target != target || cached_frame->dpi_scale != dpi_scale ||
            !std::ranges::equal(cached_frame->commands, list.commands())) return std::nullopt;
        checked(device->checkStatus(), "Check D3D12 device before reusing the frame");
        OffscreenImage image{list.treeRevision(), target.width, target.height, cached_frame->pixels, {}, {}};
        image.statistics.offscreen_cache_hit = true;
        if (options.validation)
            image.validation_errors = checked(device->validationErrorCount(), "Read D3D12 validation count");
        return image;
    }

    void rememberImage(const core::DisplayList& list, OffscreenTarget target, double dpi_scale, const OffscreenImage& image) noexcept {
        constexpr std::size_t max_cached_pixels = 1024 * 1024;
        constexpr std::size_t max_cached_commands = 4096;
        std::size_t text_budget = 128 * 1024;
        const auto commands = list.commands();
        if (image.pixels.size() > max_cached_pixels || commands.size() > max_cached_commands) return;
        for (const auto& command : commands) {
            if (const auto* text = std::get_if<core::DrawText>(&command)) {
                if (text->utf8.size() > text_budget) return;
                text_budget -= text->utf8.size();
            }
        }
        try {
            CachedFrame next{target, dpi_scale, {commands.begin(), commands.end()}, image.pixels};
            cached_frame = std::move(next);
        } catch (const std::bad_alloc&) {
            // A cache allocation failure does not invalidate a completed frame or the previous entry.
        } catch (const std::length_error&) {
        }
    }

    Result<void> select() {
        auto listed = enumerateAdapters(options.backend);
        if (!listed) return std::unexpected(std::move(listed.error()));
        const auto adapter = std::ranges::find_if(*listed, [&](const AdapterInfo& item) {
            return item.kind == options.adapter_class && (!options.exact_adapter || item.id == *options.exact_adapter);
        });
        if (adapter == listed->end())
            return std::unexpected(Error{ErrorCode::adapter_not_found, "Requested adapter identity or class was not enumerated"});

        const auto software = adapter->kind == AdapterClass::software;
        const gfx::AdapterId exact{gfx::Backend::D3D12, adapter->id.value};
        gfx::DeviceDesc desc;
        desc.backend = exact.backend;
        desc.softwareAdapter = software;
        desc.validation = options.validation;
        desc.adapter = exact;
        try {
            auto candidate = checked(gfx::createDevice(desc), "Create exact D3D12 device");
            const auto& caps = candidate->caps();
            if (caps.backend != exact.backend || caps.adapterId != exact || caps.softwareAdapter != software)
                return std::unexpected(Error{ErrorCode::backend_failure, "SDK returned a different adapter than requested"});
            if (!caps.vertexInput || !caps.indexedDrawing)
                return std::unexpected(Error{ErrorCode::unsupported_capability, "The device lacks indexed vertex input"});
            // The pinned API has no format query. Probe the exact color-target format before publishing support.
            (void)checked(candidate->createTexture({1, 1, gfx::Format::RGBA8UNorm, true}), "Probe RGBA8 offscreen color target");
            std::unique_ptr<detail::GlyphAtlas> candidate_atlas;
            if (caps.bindingLayouts && caps.multipleRenderTargets) {
                auto created = detail::GlyphAtlas::create();
                if (created) candidate_atlas = std::move(*created);
                else if (created.error().code != ErrorCode::unsupported_capability)
                    return std::unexpected(std::move(created.error()));
            }
            auto candidate_pipelines = createPipelines(*candidate, caps, bool(candidate_atlas));
            selection.adapter = std::move(*adapter);
            selection.capabilities = {true, true, true, bool(candidate_pipelines.textured), bool(candidate_pipelines.resolve),
                                      bool(candidate_pipelines.glyphs)};
            selection.route = Route::d3d12;
            device = std::move(candidate);
            pipelines = std::move(candidate_pipelines);
            glyph_atlas = std::move(candidate_atlas);
            return {};
        } catch (SdkFailure& failure) {
            return std::unexpected(std::move(failure.error));
        }
    }

    OffscreenImage submit(GeometryView geometry, OffscreenTarget target, std::uint64_t revision,
                          std::span<const DrawBatch> batches = {}, bool source_over = false, bool uses_glyphs = false) {
        checked(device->checkStatus(), "Check D3D12 device");
        const auto color = checked(device->createTexture({target.width, target.height, gfx::Format::RGBA8UNorm, true}),
                                   "Create offscreen color target");
        const auto footprint = checkedFootprint(*color, target.width, target.height);
        auto readback = checked(device->createBuffer({footprint.size, gfx::Memory::Readback}), "Create readback buffer");
        auto commands = checked(device->createCommandList(), "Create geometry command list");
        checked(commands->begin(), "Begin commands");
        FrameStatistics statistics;
        gfx::BufferPtr vertices, indices;
        if (!geometry.indices.empty()) {
            vertices = uploadBuffer(*device, std::as_bytes(geometry.vertices));
            indices = uploadBuffer(*device, std::as_bytes(geometry.indices));
            checked(commands->transition(vertices, gfx::ResourceState::VertexBuffer), "Transition geometry vertices");
            checked(commands->transition(indices, gfx::ResourceState::IndexBuffer), "Transition geometry indices");
            statistics.geometry_upload_bytes = std::uint64_t(geometry.vertices.size_bytes()) + geometry.indices.size_bytes();
        }
        TextureUpload sampled;
        if (geometry.texture) sampled = uploadTexture(*device, *commands, *geometry.texture);
        TextureUpload updated_atlas;
        if (uses_glyphs && uploaded_atlas_revision != glyph_atlas->revision())
            updated_atlas = uploadTexture(*device, *commands, glyph_atlas->texture());
        statistics.texture_upload_bytes = sampled.bytes + updated_atlas.bytes;
        statistics.glyph_atlas_reused = uses_glyphs && !updated_atlas.texture;
        const auto clear = clearColor(target.clear);
        gfx::TexturePtr accumulated_color, accumulated_opacity, squared_transmittance;
        if (source_over) {
            const gfx::TextureDesc plane{target.width, target.height, gfx::Format::RGBA16Float, true};
            accumulated_color = checked(device->createTexture(plane), "Create premultiplied color target");
            accumulated_opacity = checked(device->createTexture(plane), "Create opacity target");
            squared_transmittance = checked(device->createTexture(plane), "Create transmittance target");
            checked(commands->transition(accumulated_color, gfx::ResourceState::RenderTarget), "Transition premultiplied color");
            checked(commands->transition(accumulated_opacity, gfx::ResourceState::RenderTarget), "Transition opacity");
            checked(commands->transition(squared_transmittance, gfx::ResourceState::RenderTarget), "Transition transmittance");
            const gfx::Color premultiplied_clear{clear.r * clear.a, clear.g * clear.a, clear.b * clear.a, 0};
            const gfx::Color opacity_clear{clear.a, 0, 0, 0};
            // Squaring the transmission makes each decrement larger and halves its relative error on resolve.
            const auto transmission = 1.0f - clear.a;
            const gfx::Color transmission_clear{transmission * transmission, 0, 0, 0};
            const gfx::RenderPassDesc pass{{{accumulated_color, gfx::LoadOp::Clear, premultiplied_clear},
                                           {accumulated_opacity, gfx::LoadOp::Clear, opacity_clear},
                                           {squared_transmittance, gfx::LoadOp::Clear, transmission_clear}}, {}};
            checked(commands->beginRenderPass(pass), "Begin source-over accumulation");
        } else {
            checked(commands->transition(color, gfx::ResourceState::RenderTarget), "Transition offscreen color target");
            checked(commands->beginRenderPass(color, clear), "Begin geometry render pass");
        }
        if (indices) {
            const auto& geometry_pipeline = sampled.texture ? pipelines.textured : pipelines.solid;
            const auto& composition_pipeline = uses_glyphs ? pipelines.glyphs : pipelines.accumulate;
            const auto& pipeline = source_over ? composition_pipeline : geometry_pipeline;
            checked(commands->setPipeline(pipeline), "Set geometry pipeline");
            checked(commands->bindVertexBuffer(0, vertices, sizeof(GeometryVertex)), "Bind geometry vertices");
            checked(commands->bindIndexBuffer(indices, gfx::IndexFormat::UInt32), "Bind geometry indices");
            if (sampled.texture)
                checked(commands->bindResources({{{0, 0, sampled.texture}}, {}}), "Bind uploaded texture");
            if (uses_glyphs) {
                const auto& atlas = updated_atlas.texture ? updated_atlas.texture : glyph_texture;
                checked(commands->bindResources({{{0, 0, atlas}}, {}}), "Bind glyph atlas");
            }
            drawGeometry(*commands, static_cast<std::uint32_t>(geometry.indices.size()), batches,
                         {0, 0, target.width, target.height}, statistics);
        }
        checked(commands->endRenderPass(), "End geometry render pass");
        if (source_over) {
            checked(commands->transition(accumulated_color, gfx::ResourceState::ShaderRead), "Read premultiplied color");
            checked(commands->transition(accumulated_opacity, gfx::ResourceState::ShaderRead), "Read opacity");
            checked(commands->transition(squared_transmittance, gfx::ResourceState::ShaderRead), "Read transmittance");
            checked(commands->transition(color, gfx::ResourceState::RenderTarget), "Transition final RGBA8 target");
            checked(commands->beginRenderPass(color, clear), "Begin straight RGBA resolve");
            checked(commands->setPipeline(pipelines.resolve), "Set straight RGBA resolve pipeline");
            checked(commands->bindVertexBuffer(0, vertices, sizeof(GeometryVertex)), "Bind resolve triangle");
            checked(commands->bindResources({{{0, 0, accumulated_color}, {0, 1, accumulated_opacity}, {0, 2, squared_transmittance}}, {}}),
                    "Bind composition targets");
            const auto first_vertex = static_cast<std::uint32_t>(geometry.vertices.size() - 3);
            checked(commands->draw(3, 1, first_vertex), "Resolve straight RGBA8 pixels");
            ++statistics.draw_calls;
            checked(commands->endRenderPass(), "End straight RGBA resolve");
        }
        checked(commands->transition(color, gfx::ResourceState::CopySource), "Transition color target for readback");
        checked(commands->copyTextureToBuffer(color, readback), "Copy offscreen pixels");
        checked(commands->end(), "Close geometry command list");
        const auto fence = checked(device->queue().submit(*commands), "Submit geometry commands");
        checked(device->queue().wait(fence), "Wait for geometry fence");
        statistics.submissions = 1;
        statistics.readback_bytes = footprint.size;
        // Publish the replacement only once its upload and the last use of the old atlas are complete.
        if (updated_atlas.texture) {
            glyph_texture = std::move(updated_atlas.texture);
            uploaded_atlas_revision = glyph_atlas->revision();
            ++atlas_uploads;
        }

        const auto bytes = checked(readback->read(0, footprint.size), "Read offscreen pixels");
        if (bytes.size() != footprint.size)
            throw SdkFailure{{ErrorCode::backend_failure, "SDK readback size disagrees with its reported footprint"}};
        OffscreenImage image{revision, target.width, target.height,
            std::vector<RenderColor>(static_cast<std::size_t>(target.width) * target.height), {}, statistics};
        for (std::size_t row = 0; row < target.height; ++row)
            std::memcpy(image.pixels.data() + row * target.width, bytes.data() + row * footprint.rowPitch,
                        footprint.rowBytes);
        if (options.validation)
            image.validation_errors = checked(device->validationErrorCount(), "Read D3D12 validation count");
        return image;
    }

    Options options;
    Selection selection;
    std::thread::id owner = std::this_thread::get_id();
    std::unique_ptr<gfx::Device> device;
    Pipelines pipelines;
    std::unique_ptr<detail::GlyphAtlas> glyph_atlas;
    gfx::TexturePtr glyph_texture;
    std::uint64_t uploaded_atlas_revision{}, atlas_uploads{};
    std::optional<CachedFrame> cached_frame;
};

Renderer::Renderer(std::unique_ptr<Impl> impl) noexcept : impl_(std::move(impl)) {}

Renderer::~Renderer() noexcept {
    if (impl_->owner != std::this_thread::get_id()) std::terminate();
}

Result<std::unique_ptr<Renderer>> Renderer::create(Options options) {
    try {
        if (!validOptions(options)) return std::unexpected(Error{ErrorCode::invalid_argument, "Invalid renderer options"});
        if (options.surface != SurfaceKind::offscreen)
            return std::unexpected(Error{ErrorCode::unsupported_target, "Presentation is not implemented by this adapter"});
        auto impl = std::make_unique<Impl>(options);
        auto selected = impl->select();
        if (!selected) {
            if (!creationFallback(options, selected.error().code)) return std::unexpected(std::move(selected.error()));
            impl->selection.fallback_reason = std::move(selected.error());
        }
        return std::unique_ptr<Renderer>(new Renderer(std::move(impl)));
    } catch (const std::bad_alloc&) {
        return std::unexpected(Error{ErrorCode::out_of_memory, {}});
    } catch (const std::length_error&) {
        return std::unexpected(Error{ErrorCode::limit_exceeded, {}});
    }
}

const Selection& Renderer::selection() const noexcept { return impl_->selection; }

Result<void> Renderer::registerFont(core::FontId id, std::string_view family) {
    try {
        if (impl_->owner != std::this_thread::get_id())
            return std::unexpected(Error{ErrorCode::wrong_thread, "Register fonts on the creating thread"});
        if (!id || family.empty() || family.contains('\0'))
            return std::unexpected(Error{ErrorCode::invalid_argument, "Font ID and family must be nonempty"});
        if (!impl_->glyph_atlas)
            return std::unexpected(Error{ErrorCode::unsupported_capability, "Font registration requires the DirectWrite glyph path"});
        return impl_->glyph_atlas->registerFont(id, family);
    } catch (const std::bad_alloc&) {
        return std::unexpected(Error{ErrorCode::out_of_memory, {}});
    } catch (const std::length_error&) {
        return std::unexpected(Error{ErrorCode::limit_exceeded, {}});
    }
}

Result<GlyphAtlasStatistics> Renderer::glyphAtlasStatistics() const {
    if (impl_->owner != std::this_thread::get_id())
        return std::unexpected(Error{ErrorCode::wrong_thread, "Inspect the atlas on the creating thread"});
    if (!impl_->glyph_atlas)
        return std::unexpected(Error{ErrorCode::unsupported_capability, "The DirectWrite glyph path is unavailable"});
    auto stats = impl_->glyph_atlas->statistics();
    stats.texture_uploads = impl_->atlas_uploads;
    return stats;
}

Result<void> Renderer::resetGlyphAtlas() {
    if (impl_->owner != std::this_thread::get_id())
        return std::unexpected(Error{ErrorCode::wrong_thread, "Reset the atlas on the creating thread"});
    if (!impl_->glyph_atlas)
        return std::unexpected(Error{ErrorCode::unsupported_capability, "The DirectWrite glyph path is unavailable"});
    impl_->glyph_atlas->reset();
    impl_->glyph_texture.reset();
    impl_->uploaded_atlas_revision = 0;
    impl_->cached_frame.reset();
    return {};
}

Result<RenderOutput> Renderer::render(const core::DisplayList& list, OffscreenTarget target, DisplayListOptions options) {
    try {
        if (impl_->owner != std::this_thread::get_id())
            return std::unexpected(Error{ErrorCode::wrong_thread, "Render on the creating thread"});
        if (auto valid = validateTarget(target); !valid) return std::unexpected(std::move(valid.error()));
        if (!std::isfinite(options.dpi_scale) || options.dpi_scale <= 0.0)
            return std::unexpected(Error{ErrorCode::invalid_argument, "DPI scale must be finite and positive"});
        if (auto cached = impl_->cachedImage(list, target, options.dpi_scale)) return std::move(*cached);

        core::MockRenderer reference;
        const auto replayed = reference.replay(list);
        if (!replayed) return std::unexpected(coreError(replayed.error()));
        const auto& recording = *reference.recording();
        if (impl_->selection.route == Route::mock)
            return MockOutput{recording, *impl_->selection.fallback_reason};

        auto geometry = prepare(recording, target, options, impl_->selection.capabilities.display_list_source_over,
                                impl_->glyph_atlas.get());
        if (!geometry) {
            const auto code = geometry.error().code;
            if (mayUseMock(impl_->options) && (code == ErrorCode::unsupported_command || code == ErrorCode::unsupported_target))
                return MockOutput{recording, std::move(geometry.error())};
            return std::unexpected(std::move(geometry.error()));
        }
        auto image = impl_->submit({geometry->vertices, geometry->indices, {}}, target, list.treeRevision(),
                                   geometry->batches, geometry->source_over, geometry->uses_glyphs);
        impl_->rememberImage(list, target, options.dpi_scale, image);
        return image;
    } catch (SdkFailure& failure) {
        // Once native work starts, preserve its exact error rather than switching routes.
        return std::unexpected(std::move(failure.error));
    } catch (const std::bad_alloc&) {
        return std::unexpected(Error{ErrorCode::out_of_memory, {}});
    } catch (const std::length_error&) {
        return std::unexpected(Error{ErrorCode::limit_exceeded, {}});
    }
}

Result<OffscreenImage> Renderer::renderGeometry(GeometryView geometry, OffscreenTarget target) {
    try {
        if (impl_->owner != std::this_thread::get_id())
            return std::unexpected(Error{ErrorCode::wrong_thread, "Render on the creating thread"});
        if (auto valid = validateTarget(target); !valid) return std::unexpected(std::move(valid.error()));
        if (target.format != Format::rgba8_unorm)
            return std::unexpected(Error{ErrorCode::unsupported_target, "The GPU route supports RGBA8 offscreen targets"});
        checked(gfx::validateTextureDescription({target.width, target.height, gfx::Format::RGBA8UNorm, true}),
                "Validate geometry target");
        if (auto valid = validateGeometry(geometry, target); !valid) return std::unexpected(std::move(valid.error()));
        if (!impl_->selection.capabilities.indexed_geometry)
            return std::unexpected(Error{ErrorCode::unsupported_capability, "Geometry requires an indexed GPU route"});
        if (geometry.texture && !impl_->selection.capabilities.rgba8_texture_upload)
            return std::unexpected(Error{ErrorCode::unsupported_capability, "The device lacks RGBA8 texture bindings"});

        std::vector<GeometryVertex> vertices(geometry.vertices.begin(), geometry.vertices.end());
        for (auto& vertex : vertices) {
            const auto [x, y] = clipPosition(vertex.x, vertex.y, target);
            vertex.x = static_cast<float>(x);
            vertex.y = static_cast<float>(y);
        }
        geometry.vertices = vertices;
        return impl_->submit(geometry, target, 0);
    } catch (SdkFailure& failure) {
        return std::unexpected(std::move(failure.error));
    } catch (const std::bad_alloc&) {
        return std::unexpected(Error{ErrorCode::out_of_memory, {}});
    } catch (const std::length_error&) {
        return std::unexpected(Error{ErrorCode::limit_exceeded, {}});
    }
}

} // namespace graphics_ui::sdk

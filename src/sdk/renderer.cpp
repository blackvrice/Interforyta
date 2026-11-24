#include <graphics-ui/sdk/renderer.hpp>

#include <graphics/Graphics.hpp>

#include "../core/layout_geometry.hpp"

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
)";

gfx::Color clearColor(RenderColor color) noexcept {
    return {color.red / 255.0f, color.green / 255.0f, color.blue / 255.0f, color.alpha / 255.0f};
}

struct Pipelines { gfx::PipelinePtr solid, textured; };

Pipelines createPipelines(gfx::Device& device, bool texture_bindings) {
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
    if (texture_bindings) {
        desc.fragment = checked(gfx::compileHlsl(shader, "TexturedPS", gfx::ShaderStage::Fragment), "Compile textured pixel shader");
        desc.bindingLayout.entries = {{gfx::BindingType::Texture2D, 0, 1, 0, gfx::ShaderVisibility::Fragment}};
        desc.bindingLayout.samplers = {{0, 0, gfx::ShaderVisibility::Fragment, gfx::SamplerFilter::Point, gfx::SamplerAddress::Clamp}};
        pipelines.textured = checked(device.createGraphicsPipeline(desc), "Create RGBA8 textured pipeline");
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

struct IndexedGeometry {
    std::vector<GeometryVertex> vertices;
    std::vector<std::uint32_t> indices;
};

Result<IndexedGeometry> prepare(const core::RenderRecording& recording, OffscreenTarget target) {
    if (target.format != Format::rgba8_unorm)
        return std::unexpected(Error{ErrorCode::unsupported_target, "The GPU route supports RGBA8 offscreen targets"});
    const LayoutRect viewport{0, 0, static_cast<double>(target.width), static_cast<double>(target.height)};
    IndexedGeometry geometry;
    for (const auto& draw : recording.draws()) {
        const auto bounds = core::detail::intersectRects(draw.visible_bounds, viewport);
        if (bounds.width == 0 || bounds.height == 0) continue;
        const auto* fill = std::get_if<core::FillRect>(&draw.command);
        if (!fill) return std::unexpected(Error{ErrorCode::unsupported_command, "GPU text requires the glyph renderer"});
        if (fill->color.alpha != 255)
            return std::unexpected(Error{ErrorCode::unsupported_command, "GPU rectangle blending requires the composition path"});
        if (bounds.x != std::trunc(bounds.x) || bounds.y != std::trunc(bounds.y) ||
            bounds.width != std::trunc(bounds.width) || bounds.height != std::trunc(bounds.height))
            return std::unexpected(Error{ErrorCode::unsupported_command, "GPU rectangle edges must align to integer pixels"});
        if (geometry.vertices.size() > max_buffer_view_bytes / sizeof(GeometryVertex) - 4 ||
            geometry.indices.size() > max_buffer_view_bytes / sizeof(std::uint32_t) - 6)
            return std::unexpected(Error{ErrorCode::limit_exceeded, "Rectangle geometry exceeds the SDK buffer view sizes"});
        const auto [clip_left, clip_top] = clipPosition(bounds.x, bounds.y, target);
        const auto [clip_right, clip_bottom] = clipPosition(bounds.x + bounds.width, bounds.y + bounds.height, target);
        const auto left = static_cast<float>(clip_left), right = static_cast<float>(clip_right);
        const auto top = static_cast<float>(clip_top), bottom = static_cast<float>(clip_bottom);
        const auto base = static_cast<std::uint32_t>(geometry.vertices.size());
        geometry.vertices.insert(geometry.vertices.end(), {
            {left, top, 0, 0, fill->color}, {right, top, 0, 0, fill->color},
            {right, bottom, 0, 0, fill->color}, {left, bottom, 0, 0, fill->color}});
        geometry.indices.insert(geometry.indices.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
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

struct TextureUpload { gfx::TexturePtr texture; gfx::BufferPtr upload; };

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
    return {std::move(texture), std::move(upload)};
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
            auto candidate_pipelines = createPipelines(*candidate, caps.bindingLayouts);
            selection.adapter = std::move(*adapter);
            selection.capabilities = {true, true, true, bool(candidate_pipelines.textured)};
            selection.route = Route::d3d12;
            device = std::move(candidate);
            pipelines = std::move(candidate_pipelines);
            return {};
        } catch (SdkFailure& failure) {
            return std::unexpected(std::move(failure.error));
        }
    }

    OffscreenImage submit(GeometryView geometry, OffscreenTarget target, std::uint64_t revision) {
        checked(device->checkStatus(), "Check D3D12 device");
        const auto color = checked(device->createTexture({target.width, target.height, gfx::Format::RGBA8UNorm, true}),
                                   "Create offscreen color target");
        const auto footprint = checkedFootprint(*color, target.width, target.height);
        auto readback = checked(device->createBuffer({footprint.size, gfx::Memory::Readback}), "Create readback buffer");
        auto commands = checked(device->createCommandList(), "Create geometry command list");
        checked(commands->begin(), "Begin commands");
        gfx::BufferPtr vertices, indices;
        if (!geometry.indices.empty()) {
            vertices = uploadBuffer(*device, std::as_bytes(geometry.vertices));
            indices = uploadBuffer(*device, std::as_bytes(geometry.indices));
            checked(commands->transition(vertices, gfx::ResourceState::VertexBuffer), "Transition geometry vertices");
            checked(commands->transition(indices, gfx::ResourceState::IndexBuffer), "Transition geometry indices");
        }
        TextureUpload sampled;
        if (geometry.texture) sampled = uploadTexture(*device, *commands, *geometry.texture);
        checked(commands->transition(color, gfx::ResourceState::RenderTarget), "Transition offscreen color target");
        checked(commands->beginRenderPass(color, clearColor(target.clear)), "Begin geometry render pass");
        if (indices) {
            checked(commands->setPipeline(sampled.texture ? pipelines.textured : pipelines.solid), "Set geometry pipeline");
            checked(commands->bindVertexBuffer(0, vertices, sizeof(GeometryVertex)), "Bind geometry vertices");
            checked(commands->bindIndexBuffer(indices, gfx::IndexFormat::UInt32), "Bind geometry indices");
            if (sampled.texture)
                checked(commands->bindResources({{{0, 0, sampled.texture}}, {}}), "Bind uploaded texture");
            checked(commands->drawIndexed(static_cast<std::uint32_t>(geometry.indices.size())), "Draw indexed geometry");
        }
        checked(commands->endRenderPass(), "End geometry render pass");
        checked(commands->transition(color, gfx::ResourceState::CopySource), "Transition color target for readback");
        checked(commands->copyTextureToBuffer(color, readback), "Copy offscreen pixels");
        checked(commands->end(), "Close geometry command list");
        const auto fence = checked(device->queue().submit(*commands), "Submit geometry commands");
        checked(device->queue().wait(fence), "Wait for geometry fence");

        const auto bytes = checked(readback->read(0, footprint.size), "Read offscreen pixels");
        if (bytes.size() != footprint.size)
            throw SdkFailure{{ErrorCode::backend_failure, "SDK readback size disagrees with its reported footprint"}};
        OffscreenImage image{revision, target.width, target.height,
            std::vector<RenderColor>(static_cast<std::size_t>(target.width) * target.height), {}};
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

Result<RenderOutput> Renderer::render(const core::DisplayList& list, OffscreenTarget target) {
    try {
        if (impl_->owner != std::this_thread::get_id())
            return std::unexpected(Error{ErrorCode::wrong_thread, "Render on the creating thread"});
        if (auto valid = validateTarget(target); !valid) return std::unexpected(std::move(valid.error()));

        core::MockRenderer reference;
        const auto replayed = reference.replay(list);
        if (!replayed) return std::unexpected(coreError(replayed.error()));
        const auto& recording = *reference.recording();
        if (impl_->selection.route == Route::mock)
            return MockOutput{recording, *impl_->selection.fallback_reason};

        auto geometry = prepare(recording, target);
        if (!geometry) {
            const auto code = geometry.error().code;
            if (mayUseMock(impl_->options) && (code == ErrorCode::unsupported_command || code == ErrorCode::unsupported_target))
                return MockOutput{recording, std::move(geometry.error())};
            return std::unexpected(std::move(geometry.error()));
        }
        return impl_->submit({geometry->vertices, geometry->indices, {}}, target, list.treeRevision());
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

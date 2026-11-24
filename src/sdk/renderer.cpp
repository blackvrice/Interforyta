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

struct Vertex {
    float x, y;
    RenderColor color;
};
static_assert(sizeof(RenderColor) == 4 && offsetof(Vertex, color) == 8 && sizeof(Vertex) == 12);

constexpr std::string_view shader = R"(
struct Vertex { float2 position : POSITION; float4 color : COLOR; };
struct Fragment { float4 position : SV_Position; float4 color : COLOR; };
Fragment VS(Vertex input) {
    Fragment result;
    result.position = float4(input.position, 0.0, 1.0);
    result.color = input.color;
    return result;
}
float4 PS(Fragment input) : SV_Target0 { return input.color; }
)";

gfx::Color clearColor(RenderColor color) noexcept {
    return {color.red / 255.0f, color.green / 255.0f, color.blue / 255.0f, color.alpha / 255.0f};
}

gfx::PipelinePtr createPipeline(gfx::Device& device) {
    gfx::GraphicsPipelineDesc desc;
    desc.colorFormat = gfx::Format::RGBA8UNorm;
    desc.vertex = checked(gfx::compileHlsl(shader, "VS", gfx::ShaderStage::Vertex), "Compile rectangle vertex shader");
    desc.fragment = checked(gfx::compileHlsl(shader, "PS", gfx::ShaderStage::Fragment), "Compile rectangle pixel shader");
    desc.vertexLayout.buffers = {{0, sizeof(Vertex)}};
    desc.vertexLayout.attributes = {{"POSITION", 0, gfx::VertexFormat::Float2, 0, offsetof(Vertex, x)},
                                    {"COLOR", 0, gfx::VertexFormat::UNorm8x4, 0, offsetof(Vertex, color)}};
    return checked(device.createGraphicsPipeline(desc), "Create RGBA8 rectangle pipeline");
}

struct Rectangle { LayoutRect bounds; RenderColor color; };

Result<std::vector<Rectangle>> prepare(const core::RenderRecording& recording, OffscreenTarget target) {
    if (target.format != Format::rgba8_unorm)
        return std::unexpected(Error{ErrorCode::unsupported_target, "The GPU route supports RGBA8 offscreen targets"});
    const LayoutRect viewport{0, 0, static_cast<double>(target.width), static_cast<double>(target.height)};
    std::vector<Rectangle> rectangles(std::size_t{0});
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
        // The SDK vertex view and draw count both have 32-bit fields.
        if (rectangles.size() == std::numeric_limits<std::uint32_t>::max() / (6 * sizeof(Vertex)))
            return std::unexpected(Error{ErrorCode::limit_exceeded, "Rectangle vertex data exceeds the SDK view size"});
        rectangles.push_back({bounds, fill->color});
    }
    return rectangles;
}

std::vector<Vertex> tessellate(std::span<const Rectangle> rectangles, OffscreenTarget target) {
    std::vector<Vertex> vertices(std::size_t{0});
    vertices.reserve(rectangles.size() * 6);
    for (const auto& [rect, color] : rectangles) {
        const auto x = [&](double pixel) { return static_cast<float>(2 * pixel / target.width - 1); };
        const auto y = [&](double pixel) { return static_cast<float>(1 - 2 * pixel / target.height); };
        const Vertex top_left{x(rect.x), y(rect.y), color};
        const Vertex top_right{x(rect.x + rect.width), top_left.y, color};
        const Vertex bottom_left{top_left.x, y(rect.y + rect.height), color};
        const Vertex bottom_right{top_right.x, bottom_left.y, color};
        vertices.insert(vertices.end(), {top_left, top_right, bottom_right, top_left, bottom_right, bottom_left});
    }
    return vertices;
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
            if (!caps.vertexInput)
                return std::unexpected(Error{ErrorCode::unsupported_capability, "The device lacks vertex input"});
            // The pinned API has no format query. Probe the exact color-target format before publishing support.
            (void)checked(candidate->createTexture({1, 1, gfx::Format::RGBA8UNorm, true}), "Probe RGBA8 offscreen color target");
            auto candidate_pipeline = createPipeline(*candidate);
            selection.adapter = std::move(*adapter);
            selection.capabilities = {true, true};
            selection.route = Route::d3d12;
            device = std::move(candidate);
            pipeline = std::move(candidate_pipeline);
            return {};
        } catch (SdkFailure& failure) {
            return std::unexpected(std::move(failure.error));
        }
    }

    OffscreenImage submit(std::span<const Rectangle> rectangles, OffscreenTarget target, std::uint64_t revision) {
        const auto vertices = tessellate(rectangles, target);
        checked(device->checkStatus(), "Check D3D12 device");
        const auto color = checked(device->createTexture({target.width, target.height, gfx::Format::RGBA8UNorm, true}),
                                   "Create offscreen color target");
        const auto footprint = color->footprint();
        const auto row_bytes = std::uint64_t{target.width} * sizeof(RenderColor);
        const auto required = std::uint64_t{footprint.rowPitch} * (target.height - 1) + row_bytes;
        if (footprint.height != target.height || footprint.rowBytes != row_bytes || footprint.rowPitch < row_bytes ||
            footprint.size < required || footprint.size > std::numeric_limits<std::size_t>::max())
            throw SdkFailure{{ErrorCode::backend_failure, "SDK returned an invalid RGBA8 readback footprint"}};
        auto readback = checked(device->createBuffer({footprint.size, gfx::Memory::Readback}), "Create readback buffer");
        auto commands = checked(device->createCommandList(), "Create rectangle command list");
        checked(commands->begin(), "Begin commands");
        gfx::BufferPtr upload;
        if (!vertices.empty()) {
            const auto bytes = std::as_bytes(std::span(vertices));
            upload = checked(device->createBuffer({bytes.size(), gfx::Memory::Upload}), "Create rectangle vertex upload");
            checked(upload->write(0, bytes), "Write rectangle vertex upload");
            checked(commands->transition(upload, gfx::ResourceState::VertexBuffer), "Transition rectangle vertices");
        }
        checked(commands->transition(color, gfx::ResourceState::RenderTarget), "Transition offscreen color target");
        checked(commands->beginRenderPass(color, clearColor(target.clear)), "Begin rectangle render pass");
        if (upload) {
            checked(commands->setPipeline(pipeline), "Set rectangle pipeline");
            checked(commands->bindVertexBuffer(0, upload, sizeof(Vertex)), "Bind rectangle vertices");
            checked(commands->draw(static_cast<std::uint32_t>(vertices.size())), "Draw ordered rectangles");
        }
        checked(commands->endRenderPass(), "End rectangle render pass");
        checked(commands->transition(color, gfx::ResourceState::CopySource), "Transition color target for readback");
        checked(commands->copyTextureToBuffer(color, readback), "Copy offscreen pixels");
        checked(commands->end(), "Close rectangle command list");
        const auto fence = checked(device->queue().submit(*commands), "Submit rectangle commands");
        checked(device->queue().wait(fence), "Wait for rectangle fence");

        const auto bytes = checked(readback->read(0, footprint.size), "Read offscreen pixels");
        if (bytes.size() < required)
            throw SdkFailure{{ErrorCode::backend_failure, "SDK readback was shorter than its reported footprint"}};
        OffscreenImage image{revision, target.width, target.height,
            std::vector<RenderColor>(static_cast<std::size_t>(target.width) * target.height), {}};
        for (std::size_t row = 0; row < target.height; ++row)
            std::memcpy(image.pixels.data() + row * target.width, bytes.data() + row * footprint.rowPitch,
                        static_cast<std::size_t>(row_bytes));
        if (options.validation)
            image.validation_errors = checked(device->validationErrorCount(), "Read D3D12 validation count");
        return image;
    }

    Options options;
    Selection selection;
    std::thread::id owner = std::this_thread::get_id();
    std::unique_ptr<gfx::Device> device;
    gfx::PipelinePtr pipeline;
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
        if (target.width == 0 || target.height == 0 ||
            (target.format != Format::rgba8_unorm && target.format != Format::bgra8_unorm && target.format != Format::rgba16_float))
            return std::unexpected(Error{ErrorCode::invalid_argument, "Invalid offscreen target"});
        if (target.width > std::numeric_limits<std::uint32_t>::max() / sizeof(RenderColor) ||
            std::uint64_t{target.width} * target.height > std::numeric_limits<std::size_t>::max() / sizeof(RenderColor))
            return std::unexpected(Error{ErrorCode::limit_exceeded, "Offscreen image dimensions exceed the readback size"});

        core::MockRenderer reference;
        const auto replayed = reference.replay(list);
        if (!replayed) return std::unexpected(coreError(replayed.error()));
        const auto& recording = *reference.recording();
        if (impl_->selection.route == Route::mock)
            return MockOutput{recording, *impl_->selection.fallback_reason};

        auto rectangles = prepare(recording, target);
        if (!rectangles) {
            const auto code = rectangles.error().code;
            if (mayUseMock(impl_->options) && (code == ErrorCode::unsupported_command || code == ErrorCode::unsupported_target))
                return MockOutput{recording, std::move(rectangles.error())};
            return std::unexpected(std::move(rectangles.error()));
        }
        return impl_->submit(*rectangles, target, list.treeRevision());
    } catch (SdkFailure& failure) {
        // Once native work starts, preserve its exact error rather than switching routes.
        return std::unexpected(std::move(failure.error));
    } catch (const std::bad_alloc&) {
        return std::unexpected(Error{ErrorCode::out_of_memory, {}});
    } catch (const std::length_error&) {
        return std::unexpected(Error{ErrorCode::limit_exceeded, {}});
    }
}

} // namespace graphics_ui::sdk

#include <graphics-ui/core/game_runtime.hpp>
#include <graphics-ui/sdk/external_context.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <cstdlib>
#include <iostream>
#include <iomanip>
#include <string_view>
#include <stdexcept>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

namespace {
namespace core = graphics_ui::core;
namespace sdk = graphics_ui::sdk;
using Color = core::RenderColor;
constexpr Color clear{0, 0, 0, 255}, red{255, 0, 0, 255}, green{0, 255, 0, 255}, blue{0, 0, 255, 255},
    white{255, 255, 255, 255}, yellow{255, 255, 0, 255};
constexpr sdk::OffscreenTarget extent{8, 8, sdk::Format::rgba8_unorm, clear};
std::size_t checks{}, exact_pixels{}, blended_pixels{};
unsigned max_delta{};

void check(bool condition, const char* message) {
    ++checks;
    if (!condition) throw std::runtime_error(message);
}

template<class T> T take(gfx::Result<T> result) {
    if (!result) throw std::runtime_error(result.error().message);
    if constexpr (!std::is_void_v<T>) return std::move(*result);
}
template<class T> T must(sdk::Result<T> result) {
    if (!result) throw std::runtime_error(result.error().message);
    if constexpr (!std::is_void_v<T>) return std::move(*result);
}
template<class T> bool rejected(const sdk::Result<T>& result, sdk::ErrorCode code) {
    return !result && result.error().code == code;
}

gfx::AdapterInfo selectAdapter(gfx::Backend backend, bool software) {
    const auto adapters = take(gfx::enumerateAdapters(backend));
    const auto selected = std::ranges::find_if(adapters, [=](const gfx::AdapterInfo& adapter) {
        return adapter.softwareAdapter == software;
    });
    if (selected == adapters.end()) throw std::runtime_error("Requested graphics adapter class unavailable");
    return *selected;
}

std::shared_ptr<gfx::Device> hostDevice(const gfx::AdapterInfo& adapter, bool validation) {
    gfx::DeviceDesc desc;
    desc.backend = adapter.id.backend;
    desc.softwareAdapter = adapter.softwareAdapter;
    desc.validation = validation;
    desc.adapter = adapter.id;
    auto device = std::shared_ptr<gfx::Device>(take(gfx::createDevice(desc)));
    check(device->caps().adapterId == adapter.id && device->caps().softwareAdapter == adapter.softwareAdapter,
          "Device did not use the selected exact adapter");
    return device;
}

gfx::Fence upload(gfx::Device& device, const gfx::TexturePtr& texture, std::span<const Color> colors);

struct Coordinator {
    std::size_t calls{};
    std::optional<gfx::Fence> fence;
    bool decline{}, mutated{}, callback_error{};
    gfx::Device* device{};
    gfx::TexturePtr mutate;
    std::span<const Color> mutation;
};
void submit(void* data, sdk::HostSubmission& request) noexcept {
    auto& state = *static_cast<Coordinator*>(data);
    ++state.calls;
    state.fence.reset();
    if (state.decline) return;
    if (state.mutate) {
        // Deliberately change the source after UI has recorded it but before
        // its submission. The SDK must reject the old observed version.
        try {
            (void)upload(*state.device, state.mutate, state.mutation);
            state.mutated = true;
            state.mutate.reset();
            state.mutation = {};
        } catch (...) {
            state.callback_error = true;
            return;
        }
    }
    if (const auto result = request.submit()) state.fence = *result;
}

bool sameFence(gfx::Fence a, gfx::Fence b) { return a.value == b.value && a.device == b.device; }

gfx::Fence marker(gfx::Device& device) {
    auto commands = take(device.createCommandList());
    take(commands->begin()); take(commands->end());
    return take(device.queue().submit(*commands));
}

gfx::Fence upload(gfx::Device& device, const gfx::TexturePtr& texture, std::span<const Color> colors) {
    const auto desc = texture->description();
    const auto footprint = texture->footprint();
    check(colors.size() == std::size_t(desc.width) * desc.height && footprint.rowBytes == desc.width * sizeof(Color),
          "Unexpected host texture footprint");
    std::vector<std::byte> padded(footprint.size, std::byte{0x5a});
    for (std::size_t row = 0; row < desc.height; ++row)
        std::memcpy(padded.data() + row * footprint.rowPitch, colors.data() + row * desc.width, footprint.rowBytes);
    auto buffer = take(device.createBuffer({footprint.size, gfx::Memory::Upload}));
    take(buffer->write(0, padded));
    auto commands = take(device.createCommandList());
    take(commands->begin());
    take(commands->transition(texture, gfx::ResourceState::CopyDestination));
    take(commands->copyBufferToTexture(buffer, texture));
    take(commands->end());
    // Deliberately leave CopyDestination; the UI must transition for sampling.
    return take(device.queue().submit(*commands));
}

std::vector<Color> hostReadback(gfx::Device& device, gfx::TexturePtr texture, bool transition = false) {
    const auto desc = texture->description();
    const auto footprint = texture->footprint();
    auto readback = take(device.createBuffer({footprint.size, gfx::Memory::Readback}));
    auto commands = take(device.createCommandList());
    take(commands->begin());
    if (transition) take(commands->transition(texture, gfx::ResourceState::CopySource));
    // Without an explicit transition this validates the UI's requested final state.
    take(commands->copyTextureToBuffer(texture, readback));
    take(commands->end());
    auto fence = take(device.queue().submit(*commands));
    texture.reset(); commands.reset();
    take(device.queue().wait(fence));
    const auto raw = take(readback->read(0, footprint.size));
    std::vector<Color> colors(std::size_t(desc.width) * desc.height);
    for (std::size_t row = 0; row < desc.height; ++row)
        std::memcpy(colors.data() + row * desc.width, raw.data() + row * footprint.rowPitch, footprint.rowBytes);
    return colors;
}

struct Scene {
    core::LayoutFrame frame;
    core::ComponentHandle root;
    explicit Scene(double w = 8.0, double h = 8.0) {
        auto tree = core::ComponentTree::create().value();
        check(tree->commit(std::array{core::ComponentSpec{std::nullopt, 1, 0}}) == 1, "Mount image scene");
        const auto state = tree->snapshot().value();
        root = state.components.front().handle;
        core::LayoutStyle layout; layout.preferred_width = w; layout.preferred_height = h;
        frame = core::arrangeLayout(core::measureLayout(state, std::array{core::LayoutNode{root, layout, {}}}).value()).value();
    }
    core::DisplayList list(std::span<const core::DrawCommand> draws) const {
        return core::buildDisplayList(frame, std::array{core::RenderNode{root, false, draws}}).value();
    }
    core::DisplayList image(core::ImageHandle handle, core::LayoutRect bounds = {0, 0, 8, 8},
                            core::LayoutRect uv = {0, 0, 1, 1}, Color tint = white) const {
        return list(std::array<core::DrawCommand, 1>{core::DrawImage{bounds, handle, uv, tint}});
    }
};

struct Sample {
    core::ImageHandle handle;
    std::uint32_t width, height;
    std::span<const Color> pixels;
};

Color oracle(std::span<const core::DrawCommand> draws, std::span<const Sample> sources, double x, double y, Color background) {
    double alpha = background.alpha / 255.;
    std::array<double, 3> rgb{background.red / 255. * alpha, background.green / 255. * alpha, background.blue / 255. * alpha};
    for (const auto& draw : draws) {
        core::LayoutRect bounds;
        std::array<double, 4> color{};
        if (const auto* fill = std::get_if<core::FillRect>(&draw)) {
            bounds = fill->bounds;
            color = {fill->color.red / 255., fill->color.green / 255., fill->color.blue / 255., fill->color.alpha / 255.};
        } else {
            const auto& image = std::get<core::DrawImage>(draw);
            bounds = image.bounds;
            if (x < bounds.x || y < bounds.y || x >= bounds.x + bounds.width || y >= bounds.y + bounds.height) continue;
            const auto source = std::ranges::find_if(sources, [&](const Sample& sample) { return sample.handle == image.image; });
            check(source != sources.end(), "Missing oracle texture");
            const auto u = image.uv.x + image.uv.width * (x - bounds.x) / bounds.width;
            const auto v = image.uv.y + image.uv.height * (y - bounds.y) / bounds.height;
            const auto column = std::min(source->width - 1, static_cast<std::uint32_t>(u * source->width));
            const auto row = std::min(source->height - 1, static_cast<std::uint32_t>(v * source->height));
            const auto texel = source->pixels[row * source->width + column];
            color = {texel.red / 255. * image.tint.red / 255., texel.green / 255. * image.tint.green / 255.,
                texel.blue / 255. * image.tint.blue / 255., texel.alpha / 255. * image.tint.alpha / 255.};
        }
        if (x < bounds.x || y < bounds.y || x >= bounds.x + bounds.width || y >= bounds.y + bounds.height) continue;
        const auto opacity = color[3];
        for (std::size_t channel = 0; channel < rgb.size(); ++channel)
            rgb[channel] = color[channel] * opacity + rgb[channel] * (1 - opacity);
        alpha = opacity + alpha * (1 - opacity);
    }
    auto byte = [](double value) { return static_cast<std::uint8_t>(std::lround(255 * std::clamp(value, 0., 1.))); };
    if (alpha == 0) return {background.red, background.green, background.blue, 0};
    return {byte(rgb[0] / alpha), byte(rgb[1] / alpha), byte(rgb[2] / alpha), byte(alpha)};
}

void verify(std::span<const Color> pixels, std::span<const core::DrawCommand> draws, std::span<const Sample> sources,
            bool blend = false, Color background = clear, double dpi = 1) {
    check(pixels.size() == 64, "Unexpected image size");
    for (std::size_t y = 0; y < 8; ++y) for (std::size_t x = 0; x < 8; ++x) {
        const auto expected = oracle(draws, sources, (double(x) + 0.5) / dpi, (double(y) + 0.5) / dpi, background);
        const auto actual = pixels[y * 8 + x];
        const auto delta = static_cast<unsigned>(std::max({std::abs(int(actual.red) - expected.red), std::abs(int(actual.green) - expected.green),
            std::abs(int(actual.blue) - expected.blue), std::abs(int(actual.alpha) - expected.alpha)}));
        if (delta > (blend ? 1u : 0u)) {
            std::cerr << "pixel (" << x << "," << y << ") expected " << unsigned(expected.red) << "," << unsigned(expected.green)
                      << "," << unsigned(expected.blue) << "," << unsigned(expected.alpha) << " got " << unsigned(actual.red) << ","
                      << unsigned(actual.green) << "," << unsigned(actual.blue) << "," << unsigned(actual.alpha) << '\n';
        }
        check(delta <= (blend ? 1u : 0u), "Image sample/tint/composition differs from CPU pixel oracle");
        if (delta == 0) ++exact_pixels;
        if (blend) ++blended_pixels;
        max_delta = std::max(max_delta, delta);
    }
}

template<class Desc>
void extendedTextureRejections(gfx::Device& device, sdk::Renderer& renderer) {
    if constexpr (requires(Desc desc) { desc.mipLevels; }) {
        Desc desc{4, 4, gfx::Format::RGBA8UNorm, true};
        desc.mipLevels = 2;
        const auto texture = take(device.createTexture(desc));
        check(rejected(renderer.registerExternalImage(texture), sdk::ErrorCode::unsupported_target),
              "Multi-mip SDK texture accepted as a simple UI image");
        check(rejected(renderer.submitExternalFrame({}, {texture}, clear), sdk::ErrorCode::unsupported_target),
              "Multi-mip SDK texture accepted as a simple UI target");
    }
}

void zeroCopyContracts(const gfx::AdapterInfo& adapter) {
    auto host = hostDevice(adapter, true);
    auto foreign = hostDevice(adapter, false);
    sdk::Options options;
    options.adapter_class = adapter.softwareAdapter ? sdk::AdapterClass::software : sdk::AdapterClass::hardware;
    options.backend = adapter.id.backend == gfx::Backend::Vulkan ? sdk::Backend::vulkan : sdk::Backend::d3d12;
    options.exact_adapter = sdk::AdapterId{options.backend, adapter.id.value};
    options.validation = true;
    options.reuse_prepared_geometry = true; options.reuse_command_lists = true; options.reuse_upload_buffers = true;
    auto coordinator = std::make_shared<Coordinator>();
    coordinator->device = host.get();
    auto renderer = must(sdk::Renderer::createExternal({host, &host->queue(), sdk::SubmissionOwner::host, submit, coordinator}, options));
    check(renderer->selection().capabilities.external_images && renderer->selection().capabilities.external_render_target,
          "External image/target capability was not advertised");
    const auto base_errors = take(host->validationErrorCount());
    auto source_a = take(host->createTexture({4, 4, gfx::Format::RGBA8UNorm}));
    auto source_b = take(host->createTexture({1, 1, gfx::Format::RGBA8UNorm}));
    auto destination = take(host->createTexture({8, 8, gfx::Format::RGBA8UNorm, true}));
    auto wrong_format = take(host->createTexture({8, 8, gfx::Format::RGBA16Float, true}));
    auto foreign_texture = take(foreign->createTexture({8, 8, gfx::Format::RGBA8UNorm, true}));
    const std::array<Color, 16> a{red, green, blue, yellow, green, blue, yellow, red,
        blue, yellow, red, green, yellow, red, green, blue};
    const std::array<Color, 1> b{Color{255, 0, 0, 128}};
    const auto initial = upload(*host, source_a, a);
    const auto second = upload(*host, source_b, b);
    check(initial.device == second.device && second.value == initial.value + 1, "Host texture setup ordering");
    const auto handle_a = must(renderer->registerExternalImage(source_a));
    const auto handle_b = must(renderer->registerExternalImage(source_b));
    const auto target_handle = must(renderer->registerExternalImage(destination));
    check(handle_a && handle_b && handle_b.value != handle_a.value && handle_a.owner == handle_b.owner, "Image handle ownership");
    const std::array samples{Sample{handle_a, 4, 4, a}, Sample{handle_b, 1, 1, b}};
    const Scene scene;
    const std::array<core::DrawCommand, 1> crop{core::DrawImage{{-2, 0, 8, 8}, handle_a, {0.25, 0.25, 0.5, 0.5}, white}};
    const auto crop_list = scene.list(crop);
    check(crop_list.containsImages(), "Core did not report image presence");

    const auto before = marker(*host);
    check(before.value == second.value + 1, "Image registration advanced the queue");
    const auto calls = coordinator->calls;
    check(rejected(renderer->registerExternalImage({}), sdk::ErrorCode::invalid_argument), "Null image accepted");
    auto nonowning = gfx::TexturePtr(gfx::TexturePtr{}, source_a.get());
    check(rejected(renderer->registerExternalImage(nonowning), sdk::ErrorCode::invalid_argument), "Nonowning image accepted");
    check(rejected(renderer->registerExternalImage(wrong_format), sdk::ErrorCode::unsupported_target), "Wrong image format accepted");
    extendedTextureRejections<gfx::TextureDesc>(*host, *renderer);
    check(rejected(renderer->submitExternalFrame(crop_list, {}, clear), sdk::ErrorCode::invalid_argument), "Null target accepted");
    check(rejected(renderer->registerExternalImage(foreign_texture), sdk::ErrorCode::wrong_device), "Foreign image accepted");
    check(rejected(renderer->submitExternalFrame(crop_list, {source_a}, clear), sdk::ErrorCode::unsupported_target), "Non-target image accepted as target");
    check(rejected(renderer->submitExternalFrame(crop_list, {wrong_format}, clear), sdk::ErrorCode::unsupported_target), "Wrong target format accepted");
    check(rejected(renderer->submitExternalFrame(crop_list, {foreign_texture}, clear), sdk::ErrorCode::wrong_device), "Foreign target accepted");
    check(rejected(renderer->submitExternalFrame(crop_list, {destination, gfx::ResourceState::Present}, clear), sdk::ErrorCode::invalid_argument), "Present state accepted");
    check(rejected(renderer->submitExternalFrame(scene.image(target_handle), {destination}, clear), sdk::ErrorCode::invalid_argument), "Source/target feedback accepted");
    auto stale = handle_a; ++stale.generation;
    check(rejected(renderer->render(scene.image(stale), extent), sdk::ErrorCode::stale_image), "Stale generation accepted");
    auto wrong_owner = handle_a; ++wrong_owner.owner;
    check(rejected(renderer->render(scene.image(wrong_owner), extent), sdk::ErrorCode::wrong_device), "Foreign logical handle accepted");
    auto unknown = handle_a; unknown.value += 1000;
    check(rejected(renderer->render(scene.image(unknown), extent), sdk::ErrorCode::stale_image), "Unknown logical handle accepted");
    bool wrong_thread{};
    std::thread thread([&]{ wrong_thread = rejected(renderer->registerExternalImage(source_a), sdk::ErrorCode::wrong_thread) &&
        rejected(renderer->unregisterExternalImage(handle_a), sdk::ErrorCode::wrong_thread); });
    thread.join();
    check(wrong_thread && coordinator->calls == calls, "Rejected cases changed submission ownership");
    const auto after = marker(*host);
    check(after.value == before.value + 1, "Rejected cases submitted work");
    take(host->queue().wait(after));

    // Zero-copy output directly into the consumer texture, followed by a consumer SDK readback.
    auto receipt = must(renderer->submitExternalFrame(crop_list, {destination, gfx::ResourceState::CopySource}, clear));
    check(receipt.width == 8 && receipt.height == 8 && sameFence(receipt.fence, *coordinator->fence) &&
        receipt.statistics.submissions == 1 && receipt.statistics.texture_upload_bytes == 0 && receipt.statistics.readback_bytes == 0,
        "External target did not use a single zero-copy submission");
    verify(hostReadback(*host, destination), crop, samples);

    const std::array<core::DrawCommand, 4> mixed{
        core::DrawImage{{0, 0, 8, 8}, handle_a, {0, 0, 1, 1}, white},
        core::FillRect{{2, 2, 4, 4}, blue},
        core::DrawImage{{3, 1, 4, 5}, handle_b, {0, 0, 1, 1}, {255, 255, 255, 192}},
        core::DrawImage{{5, 5, 3, 3}, handle_a, {0, 0, 0.5, 0.5}, {0, 255, 255, 255}}};
    const auto mixed_list = scene.list(mixed);
    receipt = must(renderer->submitExternalFrame(mixed_list, {destination, gfx::ResourceState::CopySource}, clear));
    check(receipt.statistics.texture_upload_bytes == 0 && receipt.statistics.readback_bytes == 0 &&
          receipt.statistics.draw_calls >= 5, "Image batches lost ordered composition");
    verify(hostReadback(*host, destination), mixed, samples, true);

    // The old mixed case hits an exact texel boundary; these adjacent
    // one-pixel samples also bracket it, so snapping cannot hide a real side.
    const std::array<core::DrawCommand, 3> boundary{
        core::DrawImage{{0, 0, 1, 1}, handle_a, {0.2498, 0, 0.0002, 0.25}, white},
        core::DrawImage{{1, 0, 1, 1}, handle_a, {0.2499, 0, 0.0002, 0.25}, white},
        core::DrawImage{{2, 0, 1, 1}, handle_a, {0.2500, 0, 0.0002, 0.25}, white}};
    receipt = must(renderer->submitExternalFrame(scene.list(boundary), {destination, gfx::ResourceState::CopySource}, clear));
    verify(hostReadback(*host, destination), boundary, samples);

    // A single physical pixel at fractional logical coordinates and a cropped UV.
    const std::array<core::DrawCommand, 1> one{core::DrawImage{{1.1, 1.1, 0.6, 0.6}, handle_a,
        {0.25, 0.25, 0.5, 0.5}, white}};
    receipt = must(renderer->submitExternalFrame(scene.list(one), {destination, gfx::ResourceState::CopySource}, clear, {2.0}));
    verify(hostReadback(*host, destination), one, samples, false, clear, 2.0);

    // Straight alpha on transparent output; target returns to ShaderRead.
    constexpr Color transparent{0, 0, 0, 0};
    const std::array<core::DrawCommand, 1> alpha{core::DrawImage{{2, 2, 4, 4}, handle_b,
        {0, 0, 1, 1}, {255, 255, 255, 128}}};
    receipt = must(renderer->submitExternalFrame(scene.list(alpha), {destination}, transparent));
    {
        auto readback = take(host->createBuffer({destination->footprint().size, gfx::Memory::Readback}));
        auto probe = take(host->createCommandList()); take(probe->begin());
        const auto wrong_state = probe->copyTextureToBuffer(destination, readback);
        check(!wrong_state && wrong_state.error().code == gfx::ErrorCode::InvalidState, "ShaderRead output was left in CopySource");
    }
    verify(hostReadback(*host, destination, true), alpha, samples, true, transparent);

    // A normal consumer target can return to RenderTarget for native host commands.
    receipt = must(renderer->submitExternalFrame(crop_list, {destination, gfx::ResourceState::RenderTarget}, clear));
    {
        auto commands = take(host->createCommandList()); take(commands->begin());
        take(commands->beginRenderPass(destination, {0, 1, 0, 1})); take(commands->endRenderPass());
        take(commands->transition(destination, gfx::ResourceState::CopySource)); take(commands->end());
        take(host->queue().submit(*commands));
    }
    const std::array<core::DrawCommand, 1> full_green{core::FillRect{{0, 0, 8, 8}, green}};
    verify(hostReadback(*host, destination), full_green, samples);

    // The same immutable image list must sample new host pixels, not a stale CPU/geometry cache.
    auto render = must(renderer->render(crop_list, extent));
    auto initial_image = std::get<sdk::OffscreenImage>(std::move(render));
    verify(initial_image.pixels, crop, samples);
    std::array<Color, 16> updated{}; updated.fill(green);
    coordinator->mutate = source_a;
    coordinator->mutation = updated;
    check(rejected(renderer->submitExternalFrame(crop_list, {destination}, clear), sdk::ErrorCode::invalid_state) &&
          coordinator->mutated && !coordinator->callback_error && !coordinator->fence,
          "Stale recording survived a host-side texture update during submission");
    const std::array updated_samples{Sample{handle_a, 4, 4, updated}, Sample{handle_b, 1, 1, b}};
    render = must(renderer->render(crop_list, extent));
    auto refreshed = std::get<sdk::OffscreenImage>(std::move(render));
    check(!refreshed.statistics.offscreen_cache_hit && !refreshed.statistics.prepared_geometry_reused &&
          refreshed.statistics.texture_upload_bytes == 0 && refreshed.pixels != initial_image.pixels, "Mutable source used a stale cache");
    verify(refreshed.pixels, crop, updated_samples);

#if defined(_WIN32) || defined(GRAPHICSUI_EXPECT_LINUX_GLYPHS)
    // The image-specific binding path must interleave with existing glyph batches.
    check(renderer->selection().capabilities.display_list_text, "Configured native glyph provider is unavailable");
#ifdef _WIN32
    must(renderer->registerFont(7, "Segoe UI"));
#else
    must(renderer->registerFont(7, "DejaVu Sans"));
#endif
    const core::DrawText text{{0, 0, 8, 8}, 7, 7, "A", white};
    const std::array<core::DrawCommand, 3> image_text{core::DrawImage{{0, 0, 8, 8}, handle_a},
        text, core::DrawImage{{7, 7, 1, 1}, handle_a}};
    const std::array<core::DrawCommand, 3> solid_text{core::FillRect{{0, 0, 8, 8}, green},
        text, core::FillRect{{7, 7, 1, 1}, green}};
    const auto image_text_pixels = std::get<sdk::OffscreenImage>(must(renderer->render(scene.list(image_text), extent))).pixels;
    const auto solid_text_pixels = std::get<sdk::OffscreenImage>(must(renderer->render(scene.list(solid_text), extent))).pixels;
    check(image_text_pixels == solid_text_pixels && std::ranges::any_of(image_text_pixels, [](Color value){ return value != green; }),
          "Image/glyph/image painter order or atlas binding changed");
    exact_pixels += image_text_pixels.size();
#else
    // Native glyph shaping is still platform-specific; fail explicitly if a
    // backend advertises text without a supported font implementation.
    check(!renderer->selection().capabilities.display_list_text, "Unexpected glyph support without a configured provider");
#endif

    coordinator->decline = true;
    check(rejected(renderer->submitExternalFrame(crop_list, {destination}, clear), sdk::ErrorCode::submission_declined),
          "Host declined external frame was published");
    coordinator->decline = false;
    auto disposable_target = take(host->createTexture({8, 8, gfx::Format::RGBA8UNorm, true}));
    const auto external_pending = must(renderer->submitExternalFrame(mixed_list, {disposable_target, gfx::ResourceState::CopySource}, clear));
    const auto pending = must(renderer->submitFrame(mixed_list, extent));
    const auto pending_fence = must(renderer->frameFence(pending));
    check(external_pending.fence.value + 1 == pending_fence.value, "External and private submission ordering changed");
    must(renderer->unregisterExternalImage(handle_a)); must(renderer->unregisterExternalImage(handle_b));
    nonowning.reset(); source_a.reset(); source_b.reset();
    check(rejected(renderer->render(crop_list, extent), sdk::ErrorCode::stale_image) &&
          rejected(renderer->render(scene.image(handle_a, {20, 20, 1, 1}, {0, 0, 1, 1}, {255,255,255,0}), extent), sdk::ErrorCode::stale_image),
          "Removed or invisible stale image was accepted");
    check(rejected(renderer->unregisterExternalImage(handle_b), sdk::ErrorCode::stale_image), "Double release accepted");
    verify(hostReadback(*host, std::move(disposable_target)), mixed, updated_samples, true);
    verify(must(renderer->finishFrame(pending)).pixels, mixed, updated_samples, true);
    take(host->queue().wait(pending_fence));
    must(renderer->unregisterExternalImage(target_handle));

    // P17-14: 외부 게임 엔진 소유 타깃에 World-Space 3D UI 투영·오클루전·피킹 결과를 Zero-Copy 직접 합성 검증
    {
        auto game_host = core::GameRuntimeHost::create();
        check(game_host.has_value(), "GameRuntimeHost::create failed for external game target test");
        const std::array<core::WorldUiAnchorSpec, 3> world_anchors{{
            {"enemy-front", "Boss", 0.0, 0.0, 0.25, 24.0, 10.0, true, true},
            {"enemy-occluded", "Hidden", 0.0, 0.0, 0.85, 24.0, 10.0, true, true},
            {"enemy-behind", "Behind", 0.0, 0.0, -0.40, 24.0, 10.0, true, true},
        }};
        core::WorldCameraMatrix cam{};
        cam.viewport_width = 64.0;
        cam.viewport_height = 64.0;
        const auto projected = (*game_host)->projectWorldUi(
            world_anchors, cam, [](double, double) -> std::optional<double> { return 0.50; });
        check(projected.has_value() && projected->size() == 3, "External target World-Space projection failed");
        check((*game_host)->hitTestWorldUi(*projected, 32.0, 32.0) == std::optional<std::string>{"enemy-front"},
              "External target World-Space picking mismatch");

        std::vector<core::DrawCommand> world_cmds;
        for (const auto& wi : *projected) {
            if (!wi.visible || wi.occluded) continue;
            world_cmds.push_back(core::FillRect{wi.screen_bounds, yellow});
        }
        check(world_cmds.size() == 1, "Only non-occluded visible World-Space UI must be emitted");

        const Scene world_scene(64.0, 64.0);
        const auto world_dl = world_scene.list(world_cmds);

        auto game_backbuffer = take(host->createTexture({64, 64, gfx::Format::RGBA8UNorm, true}));
        const auto ext_world_receipt = must(renderer->submitExternalFrame(
            world_dl, {game_backbuffer, gfx::ResourceState::CopySource}, clear));
        check(ext_world_receipt.statistics.readback_bytes == 0 &&
                  ext_world_receipt.statistics.texture_upload_bytes == 0 &&
                  ext_world_receipt.width == 64 && ext_world_receipt.height == 64,
              "External World-Space UI frame violated zero-copy contract");
        take(host->queue().wait(ext_world_receipt.fence));
        const auto game_pixels = hostReadback(*host, std::move(game_backbuffer));
        std::size_t yellow_pixels = 0;
        for (const auto& px : game_pixels) {
            if (px == yellow) ++yellow_pixels;
        }
        check(yellow_pixels >= 200, "External game target did not receive World-Space UI pixels");
        exact_pixels += yellow_pixels;
    }

    renderer.reset();
    auto last = marker(*host); take(host->queue().wait(last));
    check(take(host->validationErrorCount()) == base_errors, "External image rendering reported SDK validation errors");

    // Explicit Mock remains SDK-neutral; handles are logical recording data, not guessed native textures.
    sdk::Options mock_options; mock_options.backend = sdk::Backend::metal; mock_options.fallback = sdk::Fallback::mock;
    const auto mock = must(sdk::Renderer::create(mock_options));
    const auto mock_output = must(mock->render(crop_list, extent));
    check(std::holds_alternative<sdk::MockOutput>(mock_output) &&
          std::holds_alternative<core::DrawImage>(std::get<sdk::MockOutput>(mock_output).recording.draws().front().command),
          "Mock could not record the logical DrawImage");
}
} // namespace

int main(int argc, char* argv[]) {
    try {
        const auto mode = argc == 1 ? std::string_view("--warp") : std::string_view(argv[1]);
        if (argc > 2 || (mode != "--warp" && mode != "--hardware" &&
            mode != "--vulkan-hardware" && mode != "--vulkan-software"))
            throw std::runtime_error("Use --warp, --hardware, --vulkan-hardware or --vulkan-software");
        const auto backend = mode.starts_with("--vulkan-") ? gfx::Backend::Vulkan : gfx::Backend::D3D12;
        const bool software = mode == "--warp" || mode == "--vulkan-software";
        const auto adapter = selectAdapter(backend, software);
        zeroCopyContracts(adapter);
        std::cout << "image_fingerprint=" << gfx::buildFingerprint() << " checks=" << checks
                  << " exact_pixels=" << exact_pixels << " blend_pixels=" << blended_pixels << " max_delta=" << max_delta
                  << " zero_copy=pass lifetime=pass validation=pass adapter=" << std::quoted(adapter.name)
                  << " adapter_id=" << adapter.id.value << " software=" << adapter.softwareAdapter
                  << " backend=" << (backend == gfx::Backend::Vulkan ? "vulkan" : "d3d12") << '\n';
        return EXIT_SUCCESS;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return EXIT_FAILURE;
    }
}

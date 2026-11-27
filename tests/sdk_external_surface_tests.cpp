#include <graphics-ui/sdk/external_context.hpp>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#undef DrawText

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace {
namespace core = graphics_ui::core;
namespace sdk = graphics_ui::sdk;
using Color = core::RenderColor;
constexpr Color blue{0, 0, 255, 255}, green{0, 255, 0, 255}, red{255, 0, 0, 255}, white{255, 255, 255, 255},
    clear{0, 0, 0, 255};
std::uint64_t checks{}, pixels{}, exact_pixels{}, presents{}, resizes{};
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

bool sameFence(gfx::Fence a, gfx::Fence b) { return a.value == b.value && a.device == b.device; }

class HiddenWindow {
public:
    HiddenWindow() {
        handle = CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, L"STATIC", L"GraphicsUI external swapchain verification",
                                 WS_OVERLAPPEDWINDOW, 0, 0, 320, 200, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
        check(handle && !IsWindowVisible(handle), "Hidden host window creation failed");
    }
    HiddenWindow(const HiddenWindow&) = delete;
    HiddenWindow& operator=(const HiddenWindow&) = delete;
    ~HiddenWindow() { if (handle) DestroyWindow(handle); }
    HWND handle{};
};

gfx::AdapterInfo selectAdapter(bool software) {
    const auto adapters = take(gfx::enumerateAdapters(gfx::Backend::D3D12));
    const auto found = std::ranges::find_if(adapters, [=](const gfx::AdapterInfo& adapter){ return adapter.softwareAdapter == software; });
    if (found == adapters.end()) throw std::runtime_error("Requested D3D12 adapter class unavailable");
    return *found;
}

std::shared_ptr<gfx::Device> makeDevice(const gfx::AdapterInfo& adapter, bool validation) {
    gfx::DeviceDesc options;
    options.backend = gfx::Backend::D3D12;
    options.validation = validation;
    options.softwareAdapter = adapter.softwareAdapter;
    options.adapter = adapter.id;
    auto result = std::shared_ptr<gfx::Device>(take(gfx::createDevice(options)));
    check(result->caps().adapterId == adapter.id && result->caps().softwareAdapter == adapter.softwareAdapter,
          "Selected exact host adapter changed");
    return result;
}

template<class Desc>
Desc swapDescription(std::uint32_t width, std::uint32_t height) {
    Desc desc{width, height, 2, false};
    if constexpr (requires { desc.format; }) desc.format = gfx::Format::RGBA8UNorm;
    return desc;
}

std::unique_ptr<gfx::SwapChain> makeSwapchain(gfx::Device& device, const HiddenWindow& window,
                                             std::uint32_t width, std::uint32_t height) {
    const gfx::Surface surface{gfx::SurfaceKind::Win32, window.handle};
    take(device.checkSurfaceSupport(surface));
    return take(device.createSwapChain(surface, swapDescription<gfx::SwapChainDesc>(width, height)));
}

gfx::Fence marker(gfx::Device& device) {
    auto commands = take(device.createCommandList());
    take(commands->begin()); take(commands->end());
    return take(device.queue().submit(*commands));
}

gfx::Fence renderHostScene(gfx::Device& device, const gfx::TexturePtr& texture, Color color) {
    auto commands = take(device.createCommandList());
    take(commands->begin());
    take(commands->transition(texture, gfx::ResourceState::RenderTarget));
    take(commands->beginRenderPass(texture, {color.red / 255.0f, color.green / 255.0f, color.blue / 255.0f, 1}));
    take(commands->endRenderPass());
    take(commands->transition(texture, gfx::ResourceState::ShaderRead)); take(commands->end());
    return take(device.queue().submit(*commands));
}

std::vector<Color> readBackbuffer(gfx::Device& device, const gfx::TexturePtr& buffer) {
    const auto desc = buffer->description();
    const auto footprint = buffer->footprint();
    check(footprint.rowBytes == desc.width * sizeof(Color) && footprint.height == desc.height, "Backbuffer footprint mismatch");
    auto readback = take(device.createBuffer({footprint.size, gfx::Memory::Readback}));
    auto commands = take(device.createCommandList());
    take(commands->begin());
    take(commands->transition(buffer, gfx::ResourceState::CopySource));
    take(commands->copyTextureToBuffer(buffer, readback));
    take(commands->transition(buffer, gfx::ResourceState::Present)); take(commands->end());
    const auto fence = take(device.queue().submit(*commands));
    commands.reset();
    take(device.queue().wait(fence));
    const auto raw = take(readback->read(0, footprint.size));
    std::vector<Color> result(std::size_t(desc.width) * desc.height);
    for (std::size_t row = 0; row != desc.height; ++row)
        std::memcpy(result.data() + row * desc.width, raw.data() + row * footprint.rowPitch, footprint.rowBytes);
    return result;
}

void hostPresent(gfx::SwapChain& swapchain) {
    take(swapchain.present());
    ++presents;
}

struct Coordinator {
    gfx::SwapChain* swapchain{};
    bool decline{}, present_first{}, presented{}, callback_error{};
    std::size_t calls{};
    std::optional<gfx::Fence> fence;
    std::optional<sdk::ErrorCode> error;
};
void coordinate(void* data, sdk::HostSubmission& request) noexcept {
    auto& host = *static_cast<Coordinator*>(data);
    ++host.calls;
    host.fence.reset(); host.error.reset();
    if (host.decline) return;
    try {
        if (host.present_first) {
            // Only the host calls Present. Change the SDK backbuffer version
            // after recording, so its old command list may not be submitted.
            auto presented = host.swapchain->present();
            if (!presented) { host.callback_error = true; return; }
            host.presented = true;
            ++presents;
        }
        const auto result = request.submit();
        if (result) host.fence = *result;
        else host.error = result.error().code;
    } catch (...) { host.callback_error = true; }
}

struct Scene {
    std::uint32_t width, height;
    core::LayoutFrame frame;
    core::ComponentHandle root;

    Scene(std::uint32_t w, std::uint32_t h) : width(w), height(h) {
        auto tree = core::ComponentTree::create().value();
        check(tree->commit(std::array{core::ComponentSpec{std::nullopt, 1, 0}}) == 1, "Mount external scene");
        const auto snapshot = tree->snapshot().value();
        root = snapshot.components.front().handle;
        core::LayoutStyle style;
        style.preferred_width = w; style.preferred_height = h;
        frame = core::arrangeLayout(core::measureLayout(snapshot, std::array{core::LayoutNode{root, style, {}}}).value()).value();
    }
    core::LayoutRect rect() const { return {3, 4, double(width / 2), double(height / 2)}; }
    core::LayoutRect overlay() const { return {double(width / 4), double(height / 4), double(width / 2), double(height / 2)}; }
    core::LayoutRect top() const { return {double(width - 5), double(height - 5), 4, 4}; }
    core::DisplayList list(core::ImageHandle image) const {
        const std::array<core::DrawCommand, 4> draws{
            core::DrawImage{{0, 0, double(width), double(height)}, image},
            core::FillRect{rect(), red},
            core::DrawImage{overlay(), image, {0.25, 0.25, 0.5, 0.5}, {255, 255, 255, 128}},
            core::FillRect{top(), white}};
        return core::buildDisplayList(frame, std::array{core::RenderNode{root, false, draws}}).value();
    }
    Color expected(Color background, double x, double y) const {
        auto inside = [=](core::LayoutRect r){ return x >= r.x && y >= r.y && x < r.x + r.width && y < r.y + r.height; };
        Color value = inside(rect()) ? red : background;
        if (inside(overlay())) {
            auto channel = [](unsigned dest, unsigned src) {
                return static_cast<std::uint8_t>(std::lround((dest * 127.0 + src * 128.0) / 255.0));
            };
            value = {channel(value.red, background.red), channel(value.green, background.green),
                     channel(value.blue, background.blue), 255};
        }
        return inside(top()) ? white : value;
    }
};

void verify(std::span<const Color> data, const Scene& scene, Color background) {
    check(data.size() == std::size_t(scene.width) * scene.height, "Readback has incorrect pixel count");
    for (std::uint32_t y = 0; y < scene.height; ++y) for (std::uint32_t x = 0; x < scene.width; ++x) {
        const auto expected = scene.expected(background, double(x) + 0.5, double(y) + 0.5);
        const auto actual = data[y * scene.width + x];
        const auto delta = unsigned(std::max({std::abs(int(expected.red) - actual.red), std::abs(int(expected.green) - actual.green),
            std::abs(int(expected.blue) - actual.blue), std::abs(int(expected.alpha) - actual.alpha)}));
        max_delta = std::max(max_delta, delta);
        if (delta > 1) std::cerr << "Pixel mismatch at " << x << "," << y << " delta=" << delta << '\n';
        check(delta <= 1, "Borrowed swapchain pixel oracle mismatch");
        ++pixels;
        if (!delta) ++exact_pixels;
    }
}

void checkReceipt(const sdk::ExternalFrameReceipt& receipt, const Scene& scene) {
    check(receipt.width == scene.width && receipt.height == scene.height && receipt.fence.value &&
          receipt.statistics.submissions == 1 && receipt.statistics.readback_bytes == 0 &&
          receipt.statistics.texture_upload_bytes == 0,
          "Borrowed surface did not return the real zero-copy submission receipt");
}

void run(const gfx::AdapterInfo& adapter) {
    constexpr std::uint32_t width = 80, height = 48, new_width = 96, new_height = 56;
    HiddenWindow window, foreign_window;
    auto host = makeDevice(adapter, true);
    auto foreign = makeDevice(adapter, false);
    const auto base_errors = take(host->validationErrorCount());
    auto chain = makeSwapchain(*host, window, width, height);
    auto foreign_chain = makeSwapchain(*foreign, foreign_window, width, height);
    auto foreign_buffer = take(foreign_chain->acquire());
    auto scene_texture = take(host->createTexture({8, 8, gfx::Format::RGBA8UNorm, true}));
    auto wrong_target = take(host->createTexture({width, height, gfx::Format::RGBA8UNorm, true}));
    const auto host_scene_fence = renderHostScene(*host, scene_texture, blue);

    sdk::Options options;
    options.adapter_class = adapter.softwareAdapter ? sdk::AdapterClass::software : sdk::AdapterClass::hardware;
    options.exact_adapter = sdk::AdapterId{sdk::Backend::d3d12, adapter.id.value};
    options.validation = true;
    options.reuse_command_lists = true; options.reuse_prepared_geometry = true;
    options.reuse_composition_targets = true; options.reuse_upload_buffers = true;
    auto coordinator = std::make_shared<Coordinator>();
    coordinator->swapchain = chain.get();
    auto renderer = must(sdk::Renderer::createExternal({host, &host->queue(), sdk::SubmissionOwner::host, coordinate, coordinator}, options));
    check(renderer->selection().capabilities.external_surface_frames && !renderer->selection().capabilities.surface_frames,
          "Borrowed surface capability was not separately advertised");
    check(rejected(renderer->attachSurface({window.handle, width, height}), sdk::ErrorCode::unsupported_capability),
          "External renderer took ownership of the host swapchain");
    const auto image = must(renderer->registerExternalImage(scene_texture));
    const Scene scene(width, height);
    const auto list = scene.list(image);
    auto backbuffer = take(chain->acquire());
    check(backbuffer->description().format == gfx::Format::RGBA8UNorm, "Fixture must use RGBA8 swapchain");
    const auto before = marker(*host);
    check(before.value == host_scene_fence.value + 1, "Registration or acquisition submitted UI work");
    const auto callbacks = coordinator->calls;
    check(rejected(renderer->submitExternalSurfaceFrame(list, {}, clear), sdk::ErrorCode::invalid_argument), "Null swapchain buffer accepted");
    check(rejected(renderer->submitExternalSurfaceFrame(list, wrong_target, clear), sdk::ErrorCode::invalid_argument), "Ordinary render target treated as a backbuffer");
    check(rejected(renderer->submitExternalSurfaceFrame(list, foreign_buffer, clear), sdk::ErrorCode::wrong_device), "Foreign swapchain buffer accepted");
    check(rejected(renderer->registerExternalImage(backbuffer), sdk::ErrorCode::invalid_argument), "Backbuffer accepted as a sampled image");
    check(rejected(renderer->submitExternalFrame(list, {backbuffer}, clear), sdk::ErrorCode::invalid_argument), "Backbuffer accepted as an ordinary external target");
    check(coordinator->calls == callbacks, "Rejected target reached host submit callback");
    const auto after = marker(*host);
    check(after.value == before.value + 1, "Rejected surface targets advanced queue");
    take(host->queue().wait(after));
    foreign_buffer.reset(); foreign_chain.reset();

    // Both the host-rendered scene and the output are native resources. UI does
    // not upload the scene, read back the backbuffer, or call Present.
    auto first = must(renderer->submitExternalSurfaceFrame(list, backbuffer, clear));
    checkReceipt(first, scene);
    check(coordinator->fence && sameFence(first.fence, *coordinator->fence) &&
          first.fence.value == after.value + 1 && presents == 0, "UI submitted or presented outside the host contract");
    verify(readBackbuffer(*host, backbuffer), scene, blue);
    hostPresent(*chain);
    backbuffer.reset();

    // Submit and present directly with no readback or CPU wait between them.
    (void)renderHostScene(*host, scene_texture, green);
    backbuffer = take(chain->acquire());
    const auto direct_present = must(renderer->submitExternalSurfaceFrame(list, backbuffer, clear));
    checkReceipt(direct_present, scene);
    hostPresent(*chain);
    backbuffer.reset();
    take(host->queue().wait(direct_present.fence));

    // The host may decline, or Present before accepting the UI request. That
    // invalidates its already recorded backbuffer version.
    backbuffer = take(chain->acquire());
    coordinator->decline = true;
    auto declined = renderer->submitExternalSurfaceFrame(list, backbuffer, clear);
    check(rejected(declined, sdk::ErrorCode::submission_declined) && !coordinator->fence, "Declined surface published a receipt");
    coordinator->decline = false;
    coordinator->present_first = true;
    auto stale = renderer->submitExternalSurfaceFrame(list, backbuffer, clear);
    check(rejected(stale, sdk::ErrorCode::invalid_state) && coordinator->error == sdk::ErrorCode::invalid_state &&
          coordinator->presented && !coordinator->callback_error && !coordinator->fence, "Recorded backbuffer survived host Present");
    coordinator->present_first = false;
    backbuffer.reset();
    backbuffer = take(chain->acquire());
    const auto retry = must(renderer->submitExternalSurfaceFrame(list, backbuffer, clear));
    checkReceipt(retry, scene);
    verify(readBackbuffer(*host, backbuffer), scene, green);
    hostPresent(*chain);
    backbuffer.reset();
    take(host->queue().wait(retry.fence));

    // A renderer configured to reuse command lists must not keep the borrowed
    // backbuffer or tracker. Host resizes while the renderer remains alive.
    check(must(renderer->resourceStatistics()).retained_command_lists == 0, "Borrowed command list was retained");
    take(chain->resize(new_width, new_height)); ++resizes;
    const Scene resized(new_width, new_height);
    const auto resized_list = resized.list(image);
    backbuffer = take(chain->acquire());
    const auto resized_frame = must(renderer->submitExternalSurfaceFrame(resized_list, backbuffer, clear));
    checkReceipt(resized_frame, resized);
    verify(readBackbuffer(*host, backbuffer), resized, green);
    hostPresent(*chain); backbuffer.reset();
    take(host->queue().wait(resized_frame.fence));

    // The explicitly UI-direct submission route uses the identical host queue.
    auto direct = must(sdk::Renderer::createExternal({host, &host->queue(), sdk::SubmissionOwner::renderer, {}, {}}, options));
    const auto direct_image = must(direct->registerExternalImage(scene_texture));
    const auto prior = marker(*host);
    backbuffer = take(chain->acquire());
    const auto direct_frame = must(direct->submitExternalSurfaceFrame(resized.list(direct_image), backbuffer, clear));
    checkReceipt(direct_frame, resized);
    check(direct_frame.fence.value == prior.value + 1 && direct_frame.fence.device == prior.device, "Direct UI route changed host queue");
    verify(readBackbuffer(*host, backbuffer), resized, green);
    hostPresent(*chain);
    backbuffer.reset();
    take(host->queue().wait(direct_frame.fence));
    must(direct->unregisterExternalImage(direct_image)); direct.reset();

    // A host can retire its swapchain independently; a retained stale handle
    // remains unusable. The UI renderer continues offscreen on the same device.
    auto retired_buffer = take(chain->acquire());
    chain.reset();
    coordinator->swapchain = nullptr;
    check(rejected(renderer->submitExternalSurfaceFrame(resized_list, retired_buffer, clear), sdk::ErrorCode::invalid_state),
          "Destroyed host swapchain buffer was accepted");
    retired_buffer.reset();
    const auto offscreen = must(renderer->render(resized_list, {new_width, new_height, sdk::Format::rgba8_unorm, clear}));
    verify(std::get<sdk::OffscreenImage>(offscreen).pixels, resized, green);
    must(renderer->unregisterExternalImage(image));
    renderer.reset();
    scene_texture.reset(); wrong_target.reset();
    take(host->queue().wait(marker(*host)));
    check(take(host->validationErrorCount()) == base_errors, "Borrowed swapchain validation errors increased");
    check(!IsWindowVisible(window.handle) && !IsWindowVisible(foreign_window.handle), "Hidden windows were displayed");
}
} // namespace

int main(int argc, char* argv[]) {
    try {
        const bool hardware = argc == 2 && std::string_view(argv[1]) == "--hardware";
        if (argc != 1 && !hardware && !(argc == 2 && std::string_view(argv[1]) == "--warp"))
            throw std::runtime_error("Use --warp or --hardware");
        const auto adapter = selectAdapter(!hardware);
        run(adapter);
        std::cout << "surface_fingerprint=" << gfx::buildFingerprint() << " checks=" << checks
                  << " pixels=" << pixels << " exact_pixels=" << exact_pixels << " max_delta=" << max_delta
                  << " host_presents=" << presents << " host_resizes=" << resizes
                  << " validation=pass zero_copy=pass lifetime=pass adapter=" << std::quoted(adapter.name)
                  << " adapter_id=" << adapter.id.value << " software=" << adapter.softwareAdapter << '\n';
        return EXIT_SUCCESS;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return EXIT_FAILURE;
    }
}

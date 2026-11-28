#include <graphics/Graphics.hpp>
#include <graphics-ui/sdk/renderer.hpp>

#include <array>
#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <string_view>
#include <utility>

namespace {
namespace core = graphics_ui::core;
namespace sdk = graphics_ui::sdk;

void check(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

template<class T>
T must(sdk::Result<T> result) {
    if (!result) throw std::runtime_error(result.error().message);
    return std::move(*result);
}

void verifyConsumer(std::string_view mode) {
    const bool warp = mode == "--warp";
    const bool vulkan = mode.starts_with("--vulkan-");
    const bool gpu = warp || vulkan;
    const auto fingerprint = gfx::buildFingerprint();
    check(gfx::version == "0.0.1" && fingerprint.size() == 64, "Invalid consumer SDK identity");

    sdk::Options options;
    options.backend = warp ? sdk::Backend::d3d12 : (vulkan ? sdk::Backend::vulkan : sdk::Backend::metal);
    options.adapter_class = mode == "--vulkan-hardware" ? sdk::AdapterClass::hardware : sdk::AdapterClass::software;
    options.validation = vulkan;
    options.fallback = gpu ? sdk::Fallback::none : sdk::Fallback::mock;
    auto renderer = must(sdk::Renderer::create(options));
    check(renderer->selection().sdk_fingerprint == fingerprint,
          "Consumer and renderer did not use the same SDK fingerprint");

    if (gpu) {
        const auto native = vulkan ? gfx::Backend::Vulkan : gfx::Backend::D3D12;
        check(gfx::backendCompiled(native) &&
              renderer->selection().route == (vulkan ? sdk::Route::vulkan : sdk::Route::d3d12),
              "Consumer did not use the requested native GPU route");
        constexpr core::RenderColor color{201, 31, 67, 255}, clear{13, 29, 47, 255};
        const std::array vertices{sdk::GeometryVertex{1, 1, 0, 0, color},
                                  sdk::GeometryVertex{3, 1, 0, 0, color},
                                  sdk::GeometryVertex{3, 3, 0, 0, color},
                                  sdk::GeometryVertex{1, 3, 0, 0, color}};
        constexpr std::array<std::uint32_t, 6> indices{0, 1, 2, 0, 2, 3};
        const auto image = must(renderer->renderGeometry({vertices, indices, {}},
                                                        {4, 4, sdk::Format::rgba8_unorm, clear}));
        check(image.width == 4 && image.height == 4 && image.pixels.size() == 16,
              "External SDK returned invalid image dimensions");
        if (vulkan) check(image.validation_errors == 0, "Vulkan consumer reported validation errors");
        for (std::size_t y = 0; y < 4; ++y) {
            for (std::size_t x = 0; x < 4; ++x) {
                const auto expected = x >= 1 && x < 3 && y >= 1 && y < 3 ? color : clear;
                check(image.pixels[y * 4 + x] == expected, "External SDK pixel mismatch");
            }
        }
    } else {
        check(renderer->selection().route == sdk::Route::mock &&
              renderer->selection().fallback_reason.has_value() &&
              renderer->selection().fallback_reason->code == sdk::ErrorCode::unsupported_backend,
              "Unsupported backend did not select the explicit Mock route");
    }
    std::cout << "provider fingerprint=" << fingerprint
              << " route=" << (warp ? "d3d12-warp pixels=16" : (vulkan ? mode.substr(2) : "mock")) << '\n';
}
} // namespace

int main(int argc, char* argv[]) {
    try {
        const auto mode = argc == 1 ? std::string_view{} : std::string_view(argv[1]);
        check(argc <= 2 && (mode.empty() || mode == "--warp" || mode == "--vulkan-hardware" || mode == "--vulkan-software"),
              "Use --warp, --vulkan-hardware, --vulkan-software or no argument");
        verifyConsumer(mode);
        return EXIT_SUCCESS;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return EXIT_FAILURE;
    }
}

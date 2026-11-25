#include <graphics-ui/sdk/renderer.hpp>

#include "screens.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>

namespace {
namespace core = graphics_ui::core;
namespace sdk = graphics_ui::sdk;
using graphics_ui::example::ScreenCapture;

template<class T>
T checked(sdk::Result<T> result) {
    if (!result) throw std::runtime_error(result.error().message);
    if constexpr (!std::is_void_v<T>) return std::move(*result);
}

void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

void writePpm(const std::filesystem::path& file, const sdk::OffscreenImage& image) {
    std::ofstream output(file, std::ios::binary);
    output << "P6\n" << image.width << ' ' << image.height << "\n255\n";
    std::vector<char> rgb;
    rgb.reserve(3 * image.pixels.size());
    for (const auto& pixel : image.pixels) {
        rgb.push_back(static_cast<char>(pixel.red));
        rgb.push_back(static_cast<char>(pixel.green));
        rgb.push_back(static_cast<char>(pixel.blue));
    }
    output.write(rgb.data(), static_cast<std::streamsize>(rgb.size()));
    require(output.good(), "Write screen capture");
}

void run(bool validation, const std::optional<std::filesystem::path>& destination) {
    if (destination) require(std::filesystem::create_directories(*destination), "Capture directory must be new");
    sdk::Options options;
    options.adapter_class = validation ? sdk::AdapterClass::hardware : sdk::AdapterClass::software;
    options.validation = validation;
    auto renderer = checked(sdk::Renderer::create(options));
    require(renderer->selection().route == sdk::Route::d3d12, "Common screens need a D3D12 image route");
    checked(renderer->registerFont(1, "Segoe UI"));
    std::uint64_t pixels{}, captures{}, probes{};
    constexpr core::RenderColor dark{21, 25, 34}, light{243, 246, 251}, card_accent{167, 120, 237};
    constexpr core::RenderColor settings_dark{24, 32, 48}, settings_light{242, 245, 252};
    constexpr core::RenderColor surface_dark{34, 41, 56}, surface_light{255, 255, 255};
    for (const std::string_view screen : {"settings", "dashboard", "editor", "m1"}) {
        const ScreenCapture capture = [&](std::string_view stage, const core::LayoutFrame& frame, const core::DisplayList& list) {
            const auto layout = frame.boxes().front().bounds;
            const auto width = static_cast<std::uint32_t>(layout.width), height = static_cast<std::uint32_t>(layout.height);
            const auto output = checked(renderer->render(list, {width, height, sdk::Format::rgba8_unorm, {0, 0, 0, 0}}));
            const auto* image = std::get_if<sdk::OffscreenImage>(&output);
            require(image && image->width == width && image->height == height && image->pixels.size() == std::size_t(width) * height &&
                    image->validation_errors.has_value() == validation && image->validation_errors.value_or(0) == 0, "Screen RGBA readback failed");
            require(std::ranges::all_of(image->pixels, [](auto pixel) { return pixel.alpha == 255; }),
                    "Common screen left transparent pixels");
            const bool dark_mode = stage.ends_with("dark");
            const auto verify = [&](std::size_t x, std::size_t y, core::RenderColor color) {
                require(x < width && y < height && image->pixels[y * width + x] == color, "Screen color probe differed from expected role");
                ++probes;
            };
            verify(width - 10, height - 10, screen == "settings" ? (dark_mode ? settings_dark : settings_light) : (dark_mode ? dark : light));
            if (screen == "editor") {
                const auto surface = dark_mode ? surface_dark : surface_light;
                verify(16, height - 40, surface);
                verify(width - 30, height - 40, surface);
            }
            if (screen == "m1" && !stage.starts_with("error")) verify(width == 1440 ? 245 : 25, 150, card_accent);
            if (destination) writePpm(*destination / (std::string(screen) + "-" + std::string(stage) + ".ppm"), *image);
            pixels += image->pixels.size();
            ++captures;
        };
        graphics_ui::example::runScreen(screen, capture);
    }
    const auto atlas = checked(renderer->glyphAtlasStatistics());
    require(captures == 19 && atlas.rasterizations > 0, "Common screen captures or rendered glyphs are missing");
    std::cout << "{\"route\":\"d3d12\",\"adapter\":" << std::quoted(renderer->selection().adapter->name)
              << ",\"captures\":" << captures << ",\"pixels_read\":" << pixels << ",\"color_probes\":" << probes
              << ",\"validation_errors\":" << (validation ? "0" : "null") << "}\n";
}
}

int main(int argc, char* argv[]) {
    try {
        require(argc == 2 || argc == 3, "Usage: gui_sdk_common_screens {--warp|--validation} [new-capture-directory]");
        const std::string_view mode(argv[1]);
        require(mode == "--warp" || mode == "--validation", "Choose the WARP or hardware validation route");
        run(mode == "--validation", argc == 3 ? std::optional{std::filesystem::path(argv[2])} : std::nullopt);
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}

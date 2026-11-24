#include "sdk_renderer.hpp"

#include <fstream>
#include <iostream>
#include <optional>

namespace {
namespace sdk = graphics_ui::sdk_study;
namespace pc = sdk::pc;

constexpr sdk::Pixel shell_color{16, 24, 32, 255};
constexpr sdk::Pixel target_color{40, 64, 96, 255};
constexpr sdk::Pixel marker_color{240, 176, 32, 255};

struct Pending {
    unsigned generation;
    sdk::Readback readback;
};

std::optional<sdk::Bitmap> resolve(sdk::Renderer& renderer, const Pending& pending,
                                   unsigned generation, bool attached) {
    if (!attached || pending.generation != generation) return {};
    return renderer.finish(pending.readback);
}

void check(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

bool contains(sdk::Rect bounds, int x, int y) {
    return x >= bounds.x && x < bounds.x + bounds.width && y >= bounds.y && y < bounds.y + bounds.height;
}

sdk::Pixel child_pixel(int x, int y) {
    return contains({8, 8, 24, 16}, x, y) ? marker_color : target_color;
}

template<class PixelAt>
void verify(const sdk::Bitmap& bitmap, int width, int height, PixelAt expected) {
    check(bitmap.width == width && bitmap.height == height &&
          bitmap.pixels.size() == static_cast<std::size_t>(width) * height, "Unexpected offscreen frame size");
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x)
            check(bitmap.pixels[static_cast<std::size_t>(y) * width + x] == expected(x, y),
                  "Editor Viewport offscreen pixel differs");
}
} // namespace

int main(int argc, char** argv) try {
    if (argc != 3) throw std::invalid_argument("Usage: gui_phase3_viewport hardware|warp geometry.txt");
    const std::string_view mode = argv[1];
    if (mode != "hardware" && mode != "warp") throw std::invalid_argument("Unexpected Editor Viewport backend mode");
    std::ifstream geometry(argv[2]);
    check(geometry.is_open(), "Cannot open Editor Viewport geometry");
    gfx::DeviceDesc device{};
    device.softwareAdapter = mode == "warp";
    sdk::Renderer renderer(device);
    check(renderer.device().caps().softwareAdapter == device.softwareAdapter, "Wrong Editor Viewport adapter");

    constexpr int stage_count = 5;
    std::optional<Pending> last;
    unsigned generation = 0;
    int previous_width = 0, previous_height = 0;
    bool previous_attached = false;
    std::cout << "{\"mode\":";
    pc::detail::string(std::cout, mode);
    std::cout << ",\"adapter\":";
    pc::detail::string(std::cout, renderer.device().caps().adapterName);
    std::cout << ",\"stages\":[";
    for (int stage = 0; stage < stage_count; ++stage) {
        int width{}, height{}, enabled{};
        sdk::Rect bounds;
        check(static_cast<bool>(geometry >> width >> height >> enabled >> bounds.x >> bounds.y >> bounds.width >> bounds.height),
              "Missing Editor Viewport geometry");
        check(width > 0 && width <= 2048 && height > 0 && height <= 2048 && (enabled == 0 || enabled == 1),
              "Invalid Editor Shell surface geometry");
        const bool attached = enabled == 1;
        if (attached)
            check(bounds.x >= 0 && bounds.x < width && bounds.y >= 0 && bounds.y < height &&
                  bounds.width >= 32 && bounds.width <= width - bounds.x &&
                  bounds.height >= 24 && bounds.height <= height - bounds.y, "Invalid attached Viewport bounds");
        else
            check(bounds.x == 0 && bounds.y == 0 && bounds.width == 0 && bounds.height == 0, "Detached Viewport has bounds");

        if (attached != previous_attached || bounds.width != previous_width || bounds.height != previous_height) ++generation;
        previous_attached = attached;
        previous_width = bounds.width;
        previous_height = bounds.height;

        const bool retired = last && (!attached || last->generation != generation);
        if (retired)
            check(!resolve(renderer, *last, generation, attached), "Retired Viewport target was composited");

        pc::Frame shell{"editor", stage, "composite", width, height};
        shell.paint.push_back({"fill_rect", "editor.root", {0, 0, width, height}, "#101820", ""});
        std::map<std::string, sdk::Bitmap> images;
        sdk::Rect clip;
        if (attached) {
            pc::Frame target{"viewport", stage, "render", bounds.width, bounds.height};
            target.paint = {{"fill_rect", "base", {0, 0, bounds.width, bounds.height}, "#284060", ""},
                            {"fill_rect", "marker", {8, 8, 24, 16}, "#f0b020", ""}};
            last = Pending{generation, renderer.submit(sdk::prepare(target, {}))};
            auto image = resolve(renderer, *last, generation, attached);
            check(image.has_value(), "Current Viewport target could not be resolved");
            verify(*image, bounds.width, bounds.height, child_pixel);
            images.emplace("viewport", std::move(*image));
            clip = {bounds.x + 3, bounds.y + 4, bounds.width - 6, bounds.height - 8};
            shell.paint.push_back({"push_clip", "editor.viewport", clip, "", ""});
            shell.paint.push_back({"image", "editor.viewport", bounds, "#ffffff", "viewport"});
            shell.paint.push_back({"pop_clip", "editor.viewport", {}, "", ""});
        }
        const auto frame = renderer.submit(sdk::prepare(shell, images));
        verify(renderer.finish(frame), width, height, [&](int x, int y) {
            return attached && contains(clip, x, y) ? child_pixel(x - bounds.x, y - bounds.y) : shell_color;
        });
        if (stage) std::cout << ',';
        std::cout << "{\"generation\":" << generation << ",\"stale_rejected\":" << (retired ? "true" : "false")
                  << ",\"shell_pixels\":" << width * height << ",\"target_pixels\":" << bounds.width * bounds.height << '}';
    }
    std::string trailing;
    check(!(geometry >> trailing) && geometry.eof(), "Unexpected Editor Viewport geometry suffix");
    last.reset();
    sdk::require(renderer.device().queue().waitIdle(), "Wait for Editor Viewport queue");
    const auto stats = sdk::require(renderer.device().resourceStatistics(), "Check Editor Viewport resources");
    check(stats.uniqueResources == 0 && stats.pendingSubmissions == 0, "Editor Viewport resources remain active");
    std::cout << "],\"resources_after_release\":" << stats.uniqueResources
              << ",\"pending_after_release\":" << stats.pendingSubmissions << "}\n";
    return std::cout ? 0 : 1;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}

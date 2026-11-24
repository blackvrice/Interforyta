#include "../headless/settings.hpp"

#include <graphics-ui/sdk/renderer.hpp>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <windowsx.h>

#include <cmath>
#include <cstdlib>
#include <thread>

namespace {
using namespace graphics_ui::example;
namespace sdk = graphics_ui::sdk;
using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;

constexpr RenderColor background{15, 19, 29};
constexpr RenderColor panel{24, 32, 48};
constexpr RenderColor tile{46, 58, 80};
constexpr RenderColor blue{34, 130, 209};
constexpr RenderColor green{28, 182, 124};
constexpr RenderColor orange{201, 87, 37};
constexpr int scene_width = 520;
constexpr int scene_height = 236;

template<class T>
T native(sdk::Result<T> result) {
    if (!result) throw std::runtime_error(result.error().message);
    if constexpr (!std::is_void_v<T>) return std::move(*result);
}

LRESULT CALLBACK handleWindow(HWND window, UINT message, WPARAM key, LPARAM detail) {
    if (message == WM_CLOSE) {
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(window, message, key, detail);
}

struct DestroyWindowOnExit {
    void operator()(HWND window) const { if (IsWindow(window)) DestroyWindow(window); }
};

auto createWindow(bool observe) {
    WNDCLASSW kind{};
    kind.style = CS_HREDRAW | CS_VREDRAW;
    kind.lpfnWndProc = handleWindow;
    kind.hInstance = GetModuleHandleW(nullptr);
    kind.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
    kind.lpszClassName = L"GraphicsUISettings";
    require(RegisterClassW(&kind) != 0, "Register Settings window");
    const DWORD style = observe ? WS_POPUP : WS_OVERLAPPEDWINDOW;
    const DWORD extended = observe ? WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW : 0;
    RECT extent{0, 0, scene_width, scene_height};
    require(AdjustWindowRectEx(&extent, style, FALSE, extended), "Size Settings window");
    std::unique_ptr<std::remove_pointer_t<HWND>, DestroyWindowOnExit> window(CreateWindowExW(extended,
        kind.lpszClassName, L"GraphicsUI Settings", style, observe ? 40 : CW_USEDEFAULT, observe ? 40 : CW_USEDEFAULT,
        extent.right - extent.left, extent.bottom - extent.top, nullptr, nullptr, kind.hInstance, nullptr));
    require(bool(window), "Create Settings window");
    return window;
}

sdk::ViewportImage makeViewport(sdk::Renderer& renderer, RenderColor right) {
    // The host submits an independent scene before the UI samples the image.
    const std::array<sdk::GeometryVertex, 4> vertices{{
        {48, 0, 0, 0, right}, {96, 0, 0, 0, right}, {96, 64, 0, 0, right}, {48, 64, 0, 0, right},
    }};
    constexpr std::array<std::uint32_t, 6> indices{0, 1, 2, 0, 2, 3};
    return native(renderer.renderViewport({vertices, indices, {}}, {96, 64, sdk::Format::rgba8_unorm, blue}));
}

sdk::DisplayListOptions display(sdk::ViewportImage image, double width, double dpi = 1.0) {
    return {dpi, sdk::ViewportLayer{std::move(image), {320, 26, std::max(1.0, width - 336), 170}}};
}

void checkPixels(const sdk::OffscreenImage& image, RenderColor right) {
    const auto pixel = [&](std::size_t x, std::size_t y) { return image.pixels[y * image.width + x]; };
    require(pixel(1, 1) == panel && pixel(325, 40) == panel && pixel(343, 40) == blue &&
            pixel(image.width - 24, 150) == right && pixel(image.width - 4, 150) == background,
            "Settings or viewport pixels did not match");
    bool text_ink = false;
    for (std::size_t y = 10; y < 28; ++y)
        for (std::size_t x = 16; x < 90; ++x)
            text_ink |= pixel(x, y) != tile;
    require(text_ink && pixel(11, 9) == tile && pixel(310, 9) == panel,
            "Settings text or title clip did not match");
    require(!image.validation_errors || *image.validation_errors == 0, "D3D12 validation reported errors");
}

void printTiming(const sdk::PresentReceipt& receipt, std::optional<double> observed) {
    const auto number = [](std::optional<double> value) {
        if (value) std::cout << *value;
        else std::cout << "null";
    };
    std::cout << "{\"prepare_submit_cpu_ms\":" << receipt.prepare_and_submit_cpu_ms
              << ",\"present_call_cpu_ms\":" << receipt.present_call_cpu_ms << ",\"gpu_pass_ms\":";
    number(receipt.gpu_pass_ms);
    std::cout << ",\"gpu_query_wait_cpu_ms\":";
    number(receipt.gpu_query_wait_cpu_ms);
    std::cout << ",\"present_to_desktop_observation_ms\":";
    number(observed);
    std::cout << ",\"readback_bytes\":" << receipt.statistics.readback_bytes
              << ",\"texture_upload_bytes\":" << receipt.statistics.texture_upload_bytes
              << ",\"draw_calls\":" << receipt.statistics.draw_calls << "}\n";
}

std::optional<double> observeDesktop(HWND window, int width, RenderColor right, Clock::time_point started) {
    const auto rgb = [](RenderColor color) { return RGB(color.red, color.green, color.blue); };
    std::array<POINT, 3> points{{{1, 1}, {343, 40}, {width - 24, 150}}};
    for (auto& point : points) require(ClientToScreen(window, &point), "Locate Settings client pixel");
    const auto deadline = Clock::now() + 1s;
    std::array<COLORREF, 3> sampled{};
    bool owns_points{};
    do {
        MSG message{};
        while (PeekMessageW(&message, window, 0, 0, PM_REMOVE)) DispatchMessageW(&message);
        const auto isClient = [window](POINT point) { return GetAncestor(WindowFromPhysicalPoint(point), GA_ROOT) == window; };
        owns_points = std::ranges::all_of(points, isClient);
        if (!owns_points) {
            std::this_thread::sleep_for(2ms);
            continue;
        }
        const auto screen = GetDC(nullptr);
        require(screen != nullptr, "Acquire desktop observation DC");
        std::ranges::transform(points, sampled.begin(), [screen](POINT point) { return GetPixel(screen, point.x, point.y); });
        ReleaseDC(nullptr, screen);
        if (sampled == std::array{rgb(panel), rgb(blue), rgb(right)})
            return std::chrono::duration<double, std::milli>(Clock::now() - started).count();
        std::this_thread::sleep_for(2ms);
    } while (Clock::now() < deadline);
    if (owns_points)
        std::cerr << "Desktop pixels in Settings client (COLORREF) " << sampled[0] << ' ' << sampled[1] << ' ' << sampled[2] << '\n';
    else {
        std::cerr << "Uncovered Settings probe points";
        for (const auto point : points)
            if (GetAncestor(WindowFromPhysicalPoint(point), GA_ROOT) != window)
                std::cerr << " (" << point.x << ',' << point.y << ')';
        std::cerr << '\n';
    }
    return {};
}

void verify(HWND window, sdk::Renderer& renderer, Settings& settings, bool observe, bool recover) {
    RECT client{};
    require(GetClientRect(window, &client), "Read verification client extent");
    const auto width = static_cast<std::uint32_t>(client.right);
    const auto height = static_cast<std::uint32_t>(client.bottom);
    require(width >= 450 && height >= 218, "Verification client is too small");
    settings.render(340);
    const auto& list = settings.displayList();
    const sdk::OffscreenTarget target{width, height, sdk::Format::rgba8_unorm, background};

    auto layer = display(makeViewport(renderer, green), width);
    auto ticket = native(renderer.submitFrame(list, target, layer));
    layer.viewport.reset();
    const auto composed = native(renderer.finishFrame(ticket));
    require(composed.statistics.texture_upload_bytes != 0, "First frame did not upload its glyph atlas");
    checkPixels(composed, green);

    layer = display(makeViewport(renderer, orange), width);
    const auto replaced = std::get<sdk::OffscreenImage>(native(renderer.render(list, target, layer)));
    checkPixels(replaced, orange);
    require(replaced.statistics.texture_upload_bytes == 0 && !replaced.statistics.offscreen_cache_hit,
            "Viewport replacement reused CPU pixels or uploaded the GPU viewport");
    auto empty = layer;
    empty.viewport->image = {};
    const auto rejected_empty = renderer.submitFrame(list, target, empty);
    require(!rejected_empty && rejected_empty.error().code == sdk::ErrorCode::invalid_argument,
            "Empty viewport was accepted");
    auto invalid = layer;
    invalid.viewport->bounds.width = 0;
    const auto rejected = renderer.submitFrame(list, target, invalid);
    require(!rejected && rejected.error().code == sdk::ErrorCode::invalid_argument, "Invalid viewport bounds were accepted");

    {
        sdk::Options other_options;
        other_options.exact_adapter = renderer.selection().adapter->id;
        other_options.adapter_class = renderer.selection().adapter->kind;
        const auto other = native(sdk::Renderer::create(other_options));
        const auto foreign = other->submitFrame(list, target, layer);
        require(!foreign && foreign.error().code == sdk::ErrorCode::wrong_device, "Foreign viewport was accepted");
    }

    // Cropping the destination must preserve the source coordinates at the visible edge.
    auto cropped = layer;
    cropped.viewport->bounds = {-40, 0, 60, 8};
    const auto clipped = std::get<sdk::OffscreenImage>(native(renderer.render(DisplayList{}, target, cropped)));
    require(clipped.pixels.front() == orange && clipped.pixels[19] == orange && clipped.pixels[20] == background,
            "Clipped viewport stretched the visible source");

    if (observe) {
        require(SetWindowPos(window, HWND_TOPMOST, 0, 0, 0, 0,
                             SWP_NOSIZE | SWP_NOMOVE | SWP_NOACTIVATE | SWP_SHOWWINDOW) && IsWindowVisible(window),
                "Position observation window");
    }
    const auto timed = native(renderer.presentSurface(list, background, layer, true));
    printTiming(timed, {});
    require(timed.statistics.readback_bytes == 0 &&
            timed.gpu_pass_ms.has_value() == renderer.selection().capabilities.gpu_pass_timing &&
            (!timed.gpu_pass_ms || (std::isfinite(*timed.gpu_pass_ms) && *timed.gpu_pass_ms >= 0)),
            "GPU timing capability or no-readback contract failed");
    // Render new content for each observation so a stale desktop frame cannot match.
    const auto verifyPresent = [&](int client_width, RenderColor color) {
        const auto started = Clock::now();
        const auto receipt = native(renderer.presentSurface(list, background, layer));
        auto elapsed = observe ? observeDesktop(window, client_width, color, started) : std::nullopt;
        if (elapsed) *elapsed -= receipt.prepare_and_submit_cpu_ms;
        printTiming(receipt, elapsed);
        require(!receipt.gpu_pass_ms && receipt.statistics.readback_bytes == 0, "Uninstrumented frame requested GPU readback");
        require(!observe || elapsed.has_value(), "Settings desktop pixels were not observed");
    };
    for (const auto color : {green, orange, green}) {
        layer = display(makeViewport(renderer, color), width);
        verifyPresent(static_cast<int>(width), color);
    }

    // Resize must be safe immediately after non-blocking presentation.
    if (observe) {
        RECT outer{};
        require(GetWindowRect(window, &outer) &&
                SetWindowPos(window, nullptr, 0, 0, outer.right - outer.left + 16, outer.bottom - outer.top + 8,
                             SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE),
                "Resize observation window without activation");
    }
    native(renderer.resizeSurface(width + 16, height + 8));
    if (recover) {
        native(renderer.removeDeviceForTesting());
        native(renderer.recoverDevice());
        const auto stale = renderer.presentSurface(list, background, layer);
        require(!stale && stale.error().code == sdk::ErrorCode::stale_viewport, "Recovered device accepted an old viewport");
    }
    layer = display(makeViewport(renderer, orange), width + 16);
    const auto surface = native(renderer.submitSurfaceFrame(list, background, layer));
    auto image = native(renderer.finishFrame(surface));
    require(image.width == width + 16 && image.height == height + 8, "Resized swapchain extent did not match");
    checkPixels(image, orange);
    verifyPresent(static_cast<int>(width + 16), orange);
    native(renderer.detachSurface());
    require(native(renderer.resourceStatistics()).pending_frames == 0, "Frame tickets survived verification");
    std::cout << "{\"status\":\"passed\",\"observed\":" << std::boolalpha << observe << ",\"recovered\":" << recover
              << ",\"adapter\":" << std::quoted(renderer.selection().adapter->name)
              << ",\"sdk_fingerprint\":" << std::quoted(renderer.selection().sdk_fingerprint) << "}\n";
}

void runWindow(HWND window, sdk::Renderer& renderer, Settings& settings, std::uint32_t width, std::uint32_t height) {
    ShowWindow(window, SW_SHOW);
    InvalidateRect(window, nullptr, FALSE);
    auto image = makeViewport(renderer, green);
    for (MSG message{}; GetMessageW(&message, nullptr, 0, 0) > 0;) {
        const auto dpi = GetDpiForWindow(window) / 96.0;
        if ((message.message == WM_LBUTTONDOWN || message.message == WM_LBUTTONUP) && dpi > 0) {
            const bool down = message.message == WM_LBUTTONDOWN;
            if (settings.pointer(down ? PointerAction::down : PointerAction::up,
                                 {GET_X_LPARAM(message.lParam) / dpi, GET_Y_LPARAM(message.lParam) / dpi}))
                InvalidateRect(window, nullptr, FALSE);
        }
        if (message.message == WM_KEYDOWN || message.message == WM_KEYUP) {
            const bool down = message.message == WM_KEYDOWN;
            const bool repeat = down && (message.lParam & (1LL << 30));
            if (message.wParam == VK_TAB && down) {
                checked(settings.input().moveFocus(GetKeyState(VK_SHIFT) < 0 ? FocusDirection::backward :
                    FocusDirection::forward), "move Settings focus");
                InvalidateRect(window, nullptr, FALSE);
            } else if ((message.wParam == VK_RETURN || message.wParam == VK_SPACE) &&
                       GetKeyState(VK_SHIFT) >= 0 && GetKeyState(VK_CONTROL) >= 0 && GetKeyState(VK_MENU) >= 0) {
                const auto key = message.wParam == VK_RETURN ? enter_key : space_key;
                if (settings.keyEvent({down ? KeyAction::down : KeyAction::up, {key}, repeat}))
                    InvalidateRect(window, nullptr, FALSE);
            } else if (down && message.wParam == 'S' && GetKeyState(VK_CONTROL) < 0 && settings.saveWithShortcut()) {
                InvalidateRect(window, nullptr, FALSE);
            }
        }
        TranslateMessage(&message);
        DispatchMessageW(&message);
        if (message.message != WM_PAINT || dpi <= 0 || IsIconic(window)) continue;
        RECT client{};
        require(GetClientRect(window, &client), "Read Settings client extent");
        if (client.right <= 0 || client.bottom <= 0) continue;
        const auto next_width = static_cast<std::uint32_t>(client.right);
        const auto next_height = static_cast<std::uint32_t>(client.bottom);
        if (next_width != width || next_height != height)
            native(renderer.resizeSurface(next_width, next_height));
        width = next_width;
        height = next_height;
        settings.render(std::min(340.0, width / dpi));
        native(renderer.presentSurface(settings.displayList(), background, display(image, width / dpi, dpi)));
    }
    native(renderer.detachSurface());
}
} // namespace

int main(int argc, char** argv) {
    try {
        bool checking = false, observe = false, warp = false, recover = false, validation = false;
        for (int index = 1; index < argc; ++index) {
            const std::string_view argument(argv[index]);
            if (argument == "--verify") checking = true;
            else if (argument == "--observe") checking = observe = true;
            else if (argument == "--warp") warp = true;
            else if (argument == "--recover") recover = true;
            else if (argument == "--validation") validation = true;
            else throw std::runtime_error("Usage: gui_sdk_settings [--verify|--observe] [--warp] [--recover] [--validation]");
        }
        SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        auto window = createWindow(observe);
        sdk::Options options;
        options.adapter_class = warp ? sdk::AdapterClass::software : sdk::AdapterClass::hardware;
        options.validation = validation;
        options.enable_device_loss_testing = recover;
        auto renderer = native(sdk::Renderer::create(options));
        native(renderer->registerFont(1, "Segoe UI"));
        RECT client{};
        require(GetClientRect(window.get(), &client), "Read Settings client extent");
        const auto width = static_cast<std::uint32_t>(client.right);
        const auto height = static_cast<std::uint32_t>(client.bottom);
        native(renderer->attachSurface({window.get(), width, height}));
        Settings settings;
        if (checking) verify(window.get(), *renderer, settings, observe, recover);
        else runWindow(window.get(), *renderer, settings, width, height);
        settings.close();
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}

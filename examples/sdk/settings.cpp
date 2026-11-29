#include "settings_ime.hpp"
#include "../win32_input.hpp"
#include "settings_accessibility_verify.hpp"
#include "settings_frame_profile.hpp"
#include "settings_inspector.hpp"
#include "settings_platform_verify.hpp"
#include "settings_theme_editor.hpp"
#include "product_baseline.hpp"

#include <graphics-ui/sdk/renderer.hpp>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <windowsx.h>

#undef DrawText

#include <cmath>
#include <cstdlib>
#include <thread>

namespace {
using namespace graphics_ui::example;
using namespace graphics_ui::example::win32;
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
constexpr UINT_PTR frame_profile_timer = 1;

template<class T>
T native(sdk::Result<T> result) {
    if (!result) throw std::runtime_error(result.error().message);
    if constexpr (!std::is_void_v<T>) return std::move(*result);
}

LRESULT CALLBACK handleWindow(HWND window, UINT message, WPARAM key, LPARAM detail);

SettingsHwnd createWindow(bool observe, const wchar_t* title = L"GraphicsUI Settings") {
    constexpr auto class_name = L"GraphicsUISettings";
    const auto instance = GetModuleHandleW(nullptr);
    static const ATOM registered = [instance, class_name] {
        WNDCLASSW kind{};
        kind.style = CS_HREDRAW | CS_VREDRAW;
        kind.lpfnWndProc = handleWindow;
        kind.hInstance = instance;
        kind.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
        kind.lpszClassName = class_name;
        return RegisterClassW(&kind);
    }();
    require(registered != 0, "Register Settings window");
    const DWORD style = observe ? WS_POPUP : WS_OVERLAPPEDWINDOW;
    const DWORD extended = observe ? WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW : 0;
    RECT extent{0, 0, scene_width, scene_height};
    require(AdjustWindowRectEx(&extent, style, FALSE, extended), "Size Settings window");
    SettingsHwnd window(CreateWindowExW(extended, class_name, title, style,
        observe ? 40 : CW_USEDEFAULT, observe ? 40 : CW_USEDEFAULT,
        extent.right - extent.left, extent.bottom - extent.top, nullptr, nullptr, instance, nullptr));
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

struct SettingsWindowBinding {
    HWND window;
    ~SettingsWindowBinding() {
        if (GetCapture() == window) ReleaseCapture();
        SetWindowLongPtrW(window, GWLP_USERDATA, 0);
    }
};


struct NameCharacters {
    std::optional<TextInput::EditSession> session;
    wchar_t high_surrogate{};

    bool append(Settings& settings, ApplicationHost& host, HostWindowHandle window, wchar_t code) {
        const auto current = checked(settings.beginNameInput(), "read Settings name input session");
        if (session != current) {
            session = current;
            high_surrogate = 0;
        }
        if (!session || !checked(host.state(window), "read Settings native focus").focused) {
            high_surrogate = 0;
            return false;
        }
        if (code >= 0xd800 && code <= 0xdbff) {
            high_surrogate = code;
            return false;
        }
        const auto high = std::exchange(high_surrogate, wchar_t{});
        if (code == L'\b') return settings.finishHostInput(checked(host.key(window, {KeyAction::down, {backspace_key}}),
            "route Settings character backspace"));
        if (code < 32 || code == 127) return false;
        const bool low = code >= 0xdc00 && code <= 0xdfff;
        if (low && !high) return false;
        const wchar_t encoded[]{high, code};
        char bytes[4]{};
        const auto count = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, low ? encoded : encoded + 1, low ? 2 : 1,
                                               bytes, static_cast<int>(sizeof(bytes)), nullptr, nullptr);
        if (!count) return false;
        const auto changed = host.commitText(window, {bytes, static_cast<std::size_t>(count)});
        if (!changed && (changed.error() == ErrorCode::invalid_argument || changed.error() == ErrorCode::limit_exceeded ||
                         changed.error() == ErrorCode::stale_handle)) return false;
        checked(changed, "commit Settings host text");
        return true;
    }
};

struct WindowInput {
    WindowInput(HWND window, Settings& settings, ApplicationHost& host, HostWindowHandle handle)
        : settings(settings), host(host), handle(handle), native_window(window), ime(host, handle) {}
    Settings& settings;
    ApplicationHost& host;
    HostWindowHandle handle;
    HWND native_window;
    NameCharacters characters;
    NameHitTester hits;
    NameIme ime;
    std::optional<TextInput::EditSession> selection_drag;
    std::optional<SettingsAccessibility> accessibility;
    std::unique_ptr<SettingsInspectorPanel> inspector;
    std::exception_ptr failure;
    std::function<Result<ImeUpdate>(HWND, WPARAM, LPARAM)> read = readIme;
    std::function<void(HWND, RECT, std::uint32_t)> place = placeIme;
    std::function<void(HWND)> cancel_native = cancelIme;
    std::function<Result<std::string>(HWND)> read_clipboard = readClipboard;
    std::function<Result<void>(HWND, std::string_view)> write_clipboard = writeClipboard;
    std::function<double(HWND)> scale = [](HWND window) { return GetDpiForWindow(window) / 96.0; };
    double reported_scale{};
    std::function<void()> paint, update_layout, toggle_profile, poll_profile, toggle_theme;
    std::optional<RECT> last_area;
    std::uint32_t candidates = 1;
    bool queued_result{};
    bool managed{}, close_requested{};
    bool inspector_click{};

    double dpiScale(HWND window) const { return reported_scale > 0 ? reported_scale : scale(window); }

    Result<void> acceptText(const HostTextEvent& event) noexcept {
        try {
            const auto result = ime.accept(settings, event);
            if (event.action == HostTextAction::cancel) {
                characters.high_surrogate = 0;
                last_area.reset();
                candidates = 1;
                queued_result = false;
            }
            return result;
        } catch (const std::bad_alloc&) {
            return std::unexpected(ErrorCode::out_of_memory);
        } catch (...) {
            failure = std::current_exception();
            return std::unexpected(ErrorCode::evaluation_failed);
        }
    }

    void updateMetrics(HWND window, bool minimized = false) {
        RECT client{};
        require(GetClientRect(window, &client), "Read Settings host client extent");
        const auto dpi = dpiScale(window);
        const auto width = static_cast<std::uint32_t>(std::max(0L, client.right - client.left));
        const auto height = static_cast<std::uint32_t>(std::max(0L, client.bottom - client.top));
        if (minimized || !width || !height) {
            cancelComposition(window);
            characters.high_surrogate = 0;
            selection_drag.reset();
            inspector_click = false;
        }
        const auto previous = checked(host.state(handle), "read previous Settings host metrics");
        checked(host.setMetrics(handle, {width, height, dpi, minimized || !width || !height}),
            "update common Settings host metrics");
        if ((minimized || !width || !height) && GetCapture() == window) ReleaseCapture();
        // On restore the HWND may have retained OS focus across the SIZE
        // transition. Do not revive the old component/IME lease.
        if (previous.metrics.minimized && !minimized && width && height && GetFocus() == window)
            checked(host.setFocused(handle, true), "restore Settings native focus");
    }

    void setNativeFocus(HWND window, bool focused) {
        if (!focused) {
            cancelComposition(window);
            inspector_click = false;
            characters.high_surrogate = 0;
            selection_drag.reset();
        }
        checked(host.setFocused(handle, focused), "update common Settings native focus");
        if (!focused && GetCapture() == window) ReleaseCapture();
    }

    void cancelCapture() {
        selection_drag.reset();
        checked(host.cancelPointers(handle), "cancel common Settings host capture");
    }

    void refreshAccessibility(HWND window) {
        if (accessibility) accessibility->refresh(settings, dpiScale(window));
    }

    void refreshInspector() {
        if (inspector && inspector->visible()) inspector->refresh(settings);
    }

    bool nameDropHit(HWND window, POINTL screen) const {
        if (close_requested || !IsWindowVisible(window) || IsIconic(window)) return false;
        POINT client_point{screen.x, screen.y};
        RECT client{};
        const auto dpi = dpiScale(window);
        if (dpi <= 0 || !ScreenToClient(window, &client_point) || !GetClientRect(window, &client) || !PtInRect(&client, client_point)) return false;
        const auto logical = host.toLogical(handle, {double(client_point.x), double(client_point.y)});
        if (!logical) return false;
        const auto point = *logical;
        return settings.frame().hitTest(point) == settings.handle(Control::username);
    }

    bool dropName(HWND window, std::string_view text) {
        const auto result = settings.performSemanticAction(settings.handle(Control::username), SemanticAction::set_text, std::string(text));
        if (!result && (result.error() == ErrorCode::invalid_argument || result.error() == ErrorCode::limit_exceeded)) return false;
        checked(result, "Apply dropped Settings name");
        cancelComposition(window);
        characters.high_surrogate = 0;
        refreshAccessibility(window);
        InvalidateRect(window, nullptr, FALSE);
        return true;
    }

    void routePointer(HWND window, PointerAction action, LayoutPoint physical, KeyModifiers modifiers) {
        const auto point = checked(host.toLogical(handle, physical), "convert Settings physical pointer");
        const auto dpi = checked(host.state(handle), "read Settings host DPI").metrics.dpi_scale;
        if (action == PointerAction::up && std::exchange(inspector_click, false)) return;
        if (action == PointerAction::down && modifiers == KeyModifiers::control && GetCapture() != window &&
            inspector && inspector->visible()) {
            if (!inspector->pick(settings, point)) InvalidateRect(window, nullptr, FALSE);
            inspector_click = true;
            return;
        }
        if (action == PointerAction::down) inspector_click = false;
        if (action == PointerAction::down) cancelComposition(window);
        const auto name = settings.handle(Control::username);
        const auto captor = checked(settings.input().capturedPointer(pointer_id), "read previous selection capture");
        const bool dismissed = settings.dismissPointerPopup(action, settings.frame().hitTest(point));
        const bool handled = settings.finishHostInput(checked(host.pointer(handle,
            {action, pointer_id, physical.x, physical.y, PointerButton::primary, modifiers}), "route common Settings pointer")) || dismissed;
        const auto session = checked(settings.beginNameInput(), "read selection focus");
        if (action == PointerAction::down) {
            const auto captured = checked(settings.input().capturedPointer(pointer_id), "read new selection capture");
            selection_drag = handled && captured == name && settings.frame().hitTest(point) == name ? session : std::nullopt;
        } else if (captor != name || session != selection_drag) selection_drag.reset();
        if (selection_drag && !ime.active()) {
            const auto offset = hits.offsetAt(settings.nameDraw(), point, dpi);
            const auto shift = (static_cast<unsigned>(modifiers) & static_cast<unsigned>(KeyModifiers::shift)) != 0;
            const auto anchor = action == PointerAction::down && !shift ? offset : settings.nameSelection().anchor;
            checked(settings.selectName(*selection_drag, {anchor, offset}), "update Settings selection");
        }
        if (action == PointerAction::up) selection_drag.reset();
        if (handled) {
            refreshAccessibility(window);
            InvalidateRect(window, nullptr, FALSE);
        }
        if (action == PointerAction::down && checked(settings.input().capturedPointer(pointer_id), "read Settings capture") &&
            GetCapture() != window) {
            SetCapture(window);
            if (GetCapture() != window)
                cancelCapture();
        }
        if (action == PointerAction::up && GetCapture() == window) ReleaseCapture();
    }

    bool routeKey(HWND window, UINT message, WPARAM native_key, LPARAM detail, KeyModifiers modifiers) {
        const bool down = message == WM_KEYDOWN || message == WM_SYSKEYDOWN;
        const bool repeat = down && (detail & (1LL << 30));
        if (native_key == VK_F9 && down && modifiers == KeyModifiers::none && toggle_theme) {
            if (!repeat) toggle_theme();
            return true;
        }
        if (native_key == VK_F11 && down && modifiers == KeyModifiers::none && toggle_profile) {
            if (!repeat) toggle_profile();
            return true;
        }
        if (native_key == VK_F12 && down && modifiers == KeyModifiers::none) {
            if (!repeat) {
                if (inspector && inspector->visible()) inspector.reset();
                else {
                    if (!inspector) inspector = std::make_unique<SettingsInspectorPanel>(window);
                    inspector->show(settings);
                }
                settings.captureLayoutDiagnostics(inspector && inspector->visible());
                InvalidateRect(window, nullptr, FALSE);
            }
            return true;
        }
        if (native_key == VK_TAB && down && (modifiers == KeyModifiers::none || modifiers == KeyModifiers::shift)) {
            cancelComposition(window);
            (void)settings.finishHostInput(checked(host.key(handle, {KeyAction::down, {keyCode(LogicalKey::tab), modifiers}, repeat}),
                "route common Settings Tab"));
        } else if (down && native_key == VK_ESCAPE && ime.active()) {
            cancelComposition(window);
        } else if (const auto key = win32LogicalKey(native_key); key && !ime.active()) {
            if (!settings.finishHostInput(checked(host.key(handle, {down ? KeyAction::down : KeyAction::up,
                {keyCode(*key), modifiers}, repeat}), "route common Settings key"))) return false;
            if (down) characters.high_surrogate = 0;
        } else return false;
        refreshAccessibility(window);
        InvalidateRect(window, nullptr, FALSE);
        return down;
    }

    void endComposition() {
        ime.end();
        characters.high_surrogate = 0;
        last_area.reset();
        candidates = 1;
        queued_result = false;
    }

    void cancelComposition(HWND window) {
        if (!ime.active()) return;
        endComposition();
        cancel_native(window);
        InvalidateRect(window, nullptr, FALSE);
    }

    void position(HWND window, bool force = false) {
        if (!ime.active()) return;
        RECT client{};
        if (!GetClientRect(window, &client)) return;
        const auto dpi = dpiScale(window);
        if (dpi <= 0) return;
        const auto preview = ime.preview();
        const auto caret = hits.decoration(settings.nameDraw(preview), preview ? preview->caret : settings.nameSelection(), dpi).caret.bounds;
        const auto area = candidateArea(caret, dpi, client);
        if (area && (force || !last_area || !EqualRect(&*last_area, &*area))) {
            last_area = area;
            place(window, *area, candidates);
        }
    }

    void rethrow() {
        if (const auto error = std::exchange(failure, {})) std::rethrow_exception(error);
    }
};

// The common session owns the one tree/dispatcher used by Settings. The
// native HWND, renderer and IMM32 resources remain outside Core.
class SettingsNativeSession {
    struct WindowLease {
        explicit WindowLease(std::shared_ptr<ApplicationHost> shared, HostWindowCallbacks callbacks)
            : host(shared ? std::move(shared) : std::shared_ptr<ApplicationHost>(checked(ApplicationHost::create(), "create Settings application host"))),
              handle(checked(host->openWindow({1, 1, 1, false}, std::move(callbacks)), "open Settings host window")) {}
        ~WindowLease() noexcept { if (open) (void)host->closeWindow(handle); }
        WindowLease(const WindowLease&) = delete;
        WindowLease& operator=(const WindowLease&) = delete;
        Result<void> retire() {
            if (!std::exchange(open, false)) return {};
            return host->closeWindow(handle);
        }
        std::shared_ptr<ApplicationHost> host;
        HostWindowHandle handle;
        bool open = true;
    };

public:
    explicit SettingsNativeSession(HWND window, std::shared_ptr<ApplicationHost> shared = {})
        : lease_(std::move(shared), {
            [this](LayoutPoint point) { return settings_.frame().hitTest(point); }, {},
            [this](const HostTextEvent& event) noexcept { return input_.acceptText(event); },
            [this]() noexcept -> Result<std::string> {
                try { return input_.read_clipboard(input_.native_window); }
                catch (const std::bad_alloc&) { return std::unexpected(ErrorCode::out_of_memory); }
                catch (...) { input_.failure = std::current_exception(); return std::unexpected(ErrorCode::evaluation_failed); }
            },
            [this](std::string_view text) noexcept -> Result<void> {
                try { return input_.write_clipboard(input_.native_window, text); }
                catch (const std::bad_alloc&) { return std::unexpected(ErrorCode::out_of_memory); }
                catch (...) { input_.failure = std::current_exception(); return std::unexpected(ErrorCode::evaluation_failed); }
            }}),
          settings_(checked(lease_.host->context(lease_.handle), "borrow Settings host context")),
          input_(window, settings_, *lease_.host, lease_.handle) {
        input_.updateMetrics(window);
        // Clipboard editing stays with TextInput, but the native callback is
        // reached only through the focused common-window lease.
        settings_.setNameClipboard({{}, [this] { return lease_.host->readClipboard(lease_.handle); },
            [this](std::string_view value) { return lease_.host->writeClipboard(lease_.handle, value); }});
    }
    SettingsNativeSession(const SettingsNativeSession&) = delete;
    SettingsNativeSession& operator=(const SettingsNativeSession&) = delete;
    ~SettingsNativeSession() noexcept {
        // Retire while Settings and WindowInput (the callback targets) are
        // alive. Explicit close reports failure; destructor is the fallback.
        if (lease_.open) {
            try { close(); }
            catch (...) { (void)lease_.retire(); }
        }
    }

    Settings& settings() noexcept { return settings_; }
    WindowInput& input() noexcept { return input_; }
    void close() {
        if (!lease_.open) return;
        input_.setNativeFocus(input_.native_window, false);
        settings_.close();
        checked(lease_.retire(), "retire common Settings host window");
    }

private:
    WindowLease lease_;
    Settings settings_;
    WindowInput input_;
};

bool recoverableImeError(ErrorCode error) noexcept {
    return error == ErrorCode::stale_handle || error == ErrorCode::invalid_argument ||
           error == ErrorCode::limit_exceeded || error == ErrorCode::evaluation_failed;
}

LRESULT CALLBACK handleWindow(HWND window, UINT message, WPARAM key, LPARAM detail) {
    const auto input = reinterpret_cast<WindowInput*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (message == WM_CLOSE) {
        if (input && input->managed) {
            input->close_requested = true;
            PostMessageW(window, WM_NULL, 0, 0);
        } else PostQuitMessage(0);
        return 0;
    }
    if (!input) return DefWindowProcW(window, message, key, detail);
    auto& settings = input->settings;
    try {
        switch (message) {
        case WM_GETOBJECT:
            if (input->accessibility && static_cast<LONG>(detail) == UiaRootObjectId)
                return input->accessibility->getObject(key, detail);
            break;
        case accessibility_action_message:
            if (!input->accessibility || input->close_requested) return UIA_E_ELEMENTNOTAVAILABLE;
            return input->accessibility->dispatch(key, [&](ComponentHandle target, SemanticAction action, const SemanticValue& value) -> HRESULT {
                const auto result = settings.performSemanticAction(target, action, value);
                if (!result) {
                    switch (result.error()) {
                    case ErrorCode::stale_handle: return UIA_E_ELEMENTNOTAVAILABLE;
                    case ErrorCode::invalid_argument:
                    case ErrorCode::limit_exceeded: return E_INVALIDARG;
                    case ErrorCode::out_of_memory: return E_OUTOFMEMORY;
                    default: return E_FAIL;
                    }
                }
                if (action == SemanticAction::focus || action == SemanticAction::set_text) {
                    input->cancelComposition(window);
                    input->characters.high_surrogate = 0;
                }
                input->refreshAccessibility(window);
                InvalidateRect(window, nullptr, FALSE);
                return S_OK;
            });
        case accessibility_events_message:
            if (input->accessibility) input->accessibility->announce();
            return 0;
        case WM_MOVE:
        case WM_SHOWWINDOW:
            input->refreshAccessibility(window);
            break;
        case WM_SIZE:
            input->updateMetrics(window, key == SIZE_MINIMIZED);
            if (input->update_layout && key != SIZE_MINIMIZED) input->update_layout();
            input->refreshAccessibility(window);
            break;
        case WM_TIMER:
            if (key == frame_profile_timer && input->poll_profile) {
                input->poll_profile();
                return 0;
            }
            break;
        case WM_PAINT:
            if (input->paint) {
                PAINTSTRUCT paint{};
                BeginPaint(window, &paint);
                EndPaint(window, &paint);
                if (!input->close_requested) input->paint();
                return 0;
            }
            break;
        case WM_LBUTTONDOWN:
        case WM_LBUTTONUP:
        case WM_MOUSEMOVE:
            if (input->managed && !input->close_requested && (message != WM_MOUSEMOVE || GetCapture() == window)) {
                const auto dpi = input->dpiScale(window);
                if (dpi <= 0) break;
                const auto action = message == WM_LBUTTONDOWN ? PointerAction::down :
                    message == WM_LBUTTONUP ? PointerAction::up : PointerAction::move;
                input->routePointer(window, action, {double(GET_X_LPARAM(detail)), double(GET_Y_LPARAM(detail))}, nativeKeyModifiers());
                return 0;
            }
            break;
        case WM_SETFOCUS:
            input->setNativeFocus(window, true);
            input->refreshAccessibility(window);
            InvalidateRect(window, nullptr, FALSE);
            break;
        case WM_KILLFOCUS:
            input->setNativeFocus(window, false);
            input->refreshAccessibility(window);
            InvalidateRect(window, nullptr, FALSE);
            break;
        case WM_CAPTURECHANGED:
        case WM_CANCELMODE:
            input->cancelCapture();
            break;
        case WM_DPICHANGED:
            if (const auto dpi = HIWORD(key); dpi > 0) input->reported_scale = dpi / 96.0;
            if (const auto suggested = reinterpret_cast<const RECT*>(detail)) {
                require(SetWindowPos(window, nullptr, suggested->left, suggested->top, suggested->right - suggested->left,
                    suggested->bottom - suggested->top, SWP_NOACTIVATE | SWP_NOZORDER), "Apply Settings DPI bounds");
            }
            input->updateMetrics(window, IsIconic(window) != FALSE);
            input->last_area.reset();
            if (input->update_layout) input->update_layout();
            input->position(window);
            input->refreshAccessibility(window);
            InvalidateRect(window, nullptr, FALSE);
            return 0;
        case WM_IME_SETCONTEXT:
            // The window draws the preedit inline. The default candidate UI keeps its flags.
            detail &= ~static_cast<LPARAM>(ISC_SHOWUICOMPOSITIONWINDOW);
            break;
        case WM_IME_STARTCOMPOSITION:
            input->endComposition();
            input->ime.start(settings);
            input->position(window);
            InvalidateRect(window, nullptr, FALSE);
            return 0;
        case WM_IME_COMPOSITION: {
            if (input->ime.synchronize(settings)) input->endComposition();
            if (!input->ime.active()) return 0;
            const auto ending = std::exchange(input->queued_result, false);
            if (detail == 0 || (ending && !(detail & GCS_RESULTSTR))) {
                input->endComposition();
            } else {
                auto payload = input->read(window, key, detail);
                if (!payload && !recoverableImeError(payload.error())) checked(std::move(payload), "read Windows IME");
                bool continued{};
                if (payload) {
                    const auto outcome = input->ime.update(settings, std::move(*payload));
                    if (!outcome && !recoverableImeError(outcome.error())) checked(outcome, "apply Windows IME");
                    continued = outcome.has_value() && input->ime.preview();
                }
                if (ending && !continued) input->endComposition();
                input->position(window);
            }
            InvalidateRect(window, nullptr, FALSE);
            return 0;
        }
        case WM_IME_ENDCOMPOSITION: {
            // Some IMEs enqueue a final result immediately after the end message.
            MSG next{};
            if (input->ime.active() && PeekMessageW(&next, window, WM_IME_STARTCOMPOSITION, WM_IME_COMPOSITION, PM_NOREMOVE) &&
                next.message == WM_IME_COMPOSITION && (next.lParam & GCS_RESULTSTR)) {
                input->queued_result = true;
                return 0;
            }
            input->endComposition();
            InvalidateRect(window, nullptr, FALSE);
            return 0;
        }
        case WM_IME_NOTIFY:
            if (key == IMN_OPENCANDIDATE || key == IMN_CHANGECANDIDATE) {
                input->candidates = detail ? static_cast<std::uint32_t>(detail) : 1;
                input->position(window, true);
            }
            break;
        case WM_IME_CHAR:
            // GCS_RESULTSTR is the commit route, including when its native session has already ended.
            return 0;
        case WM_CHAR:
            if (!input->ime.active() && input->characters.append(settings, input->host, input->handle, static_cast<wchar_t>(key))) {
                input->refreshAccessibility(window);
                InvalidateRect(window, nullptr, FALSE);
            }
            return 0;
        }
    } catch (...) {
        input->failure = std::current_exception();
        return message == accessibility_action_message ? E_FAIL : 0;
    }
    return DefWindowProcW(window, message, key, detail);
}

void verifyNameCharacters(Settings& settings, WindowInput& input) {
    input.setNativeFocus(input.native_window, true);
    settings.editName("");
    NameCharacters characters;
    require(!characters.append(settings, input.host, input.handle, 0xd83d) && characters.append(settings, input.host, input.handle, 0xde42) &&
            settings.name() == "\xf0\x9f\x99\x82" && characters.append(settings, input.host, input.handle, L'\b') && settings.name().empty(),
            "Settings host did not commit and remove a complete UTF-16 pair");
    require(!characters.append(settings, input.host, input.handle, 0xd83d), "Settings host committed an incomplete UTF-16 pair");
    checked(settings.input().setFocus({}), "clear Settings host input focus");
    checked(settings.input().setFocus(settings.handle(Control::username)), "refocus Settings host input");
    require(!characters.append(settings, input.host, input.handle, 0xde42) && settings.name().empty(), "Settings host reused a stale surrogate");
    settings.editName("Guest");
    checked(settings.input().setFocus({}), "reset Settings host input focus");
}

void verifyNameEditing(Settings& settings, sdk::Renderer& renderer, bool validation) {
    constexpr double dpi = 1.25;
    constexpr std::string_view value = "e\xcc\x81" "\xf0\x9f\x91\xa9\xe2\x80\x8d\xf0\x9f\x92\xbb" "\u0633\u0644\u0627\u0645";
    const NameHitTester hits;
    settings.editName(std::string(value));
    const auto session = checked(settings.beginNameInput(), "begin Settings editing verification").value();
    require(settings.keyEvent({KeyAction::down, {home_key}}) &&
            settings.keyEvent({KeyAction::down, {right_key, KeyModifiers::shift}}) &&
            settings.nameSelection() == TextSelection{0, 3}, "Win32 fixture broke a combining grapheme");
    settings.render(340);
    const auto draw = settings.nameDraw();
    const auto selected = hits.decoration(draw, settings.nameSelection(), dpi);
    require(!selected.selection.empty() && selected.selection.front().bounds.width > 0 &&
            selected.caret.bounds.height > 0, "DirectWrite did not return visible caret and selection geometry");
    const auto edges = checked(textBoundaries(value), "read Win32 fixture boundaries");
    for (int x = -5; x < 140; ++x) {
        const auto at = hits.offsetAt(draw, {draw.bounds.x + x, draw.bounds.y + 6}, dpi);
        require(std::ranges::binary_search(edges.graphemes, at), "DirectWrite hit split a grapheme");
    }
    require(hits.offsetAt(draw, {draw.bounds.x - 5, draw.bounds.y + 6}, dpi) == 0 &&
            settings.selectName(session, {0, value.size()}).has_value() &&
            hits.decoration(draw, settings.nameSelection(), dpi).selection.size() >= 2, "Mixed bidi selection lost its rectangles");
    const auto wide = checked(nameUtf16(value), "convert UTF-8 clipboard fixture");
    const wchar_t broken[]{0xd83d};
    require(clipboardUtf8(wide) == value && clipboardUtf8(std::wstring_view(broken, 1)) == std::unexpected(ErrorCode::invalid_argument) &&
            clipboardUtf8(std::wstring(name_max_bytes + 1, L'x')) == std::unexpected(ErrorCode::limit_exceeded), "UTF-16 clipboard conversion failed");
    std::wstring clipboard;
    settings.setNameClipboard({{}, [&] { return clipboardUtf8(clipboard); },
        [&](std::string_view input) -> Result<void> {
            auto converted = nameUtf16(input);
            if (!converted) return std::unexpected(converted.error());
            clipboard = std::move(*converted);
            return {};
        }});
    require(settings.keyEvent({KeyAction::down, {'X', KeyModifiers::control}}) && settings.name().empty() && clipboard == wide &&
            settings.keyEvent({KeyAction::down, {'V', KeyModifiers::control}}) && settings.name() == value &&
            settings.keyEvent({KeyAction::down, {'Z', KeyModifiers::control}}) && settings.name().empty(),
            "Win32 UTF-16 clipboard round-trip and undo failed");
    settings.setNameClipboard({});
    settings.editName(std::string(value));
    checked(settings.selectName(session, {0, value.size()}), "select text for Win32 pixel verification");
    const auto plain = settings.displayList();
    settings.render(340, {}, [&](const DrawText& name, TextSelection selection) { return hits.decoration(name, selection, dpi); });
    const auto render = [&](const DisplayList& list) {
        const sdk::OffscreenTarget target{425, 295, sdk::Format::rgba8_unorm, background};
        auto image = std::get<sdk::OffscreenImage>(native(renderer.render(list, target, {dpi})));
        require(image.validation_errors.has_value() == validation && image.validation_errors.value_or(0) == 0,
                "D3D12 validation failed for Settings edit overlay");
        return image;
    };
    const auto before = render(plain);
    const auto after = render(settings.displayList());
    const auto name_box = std::ranges::find(settings.frame().boxes(), settings.handle(Control::username), &LayoutBox::component);
    require(name_box != settings.frame().boxes().end() && before.pixels.size() == after.pixels.size(),
            "Settings edit fixture lost its pixel bounds");
    std::size_t changed{};
    for (std::size_t index = 0; index < before.pixels.size(); ++index) {
        if (before.pixels[index] == after.pixels[index]) continue;
        const auto x = (index % before.width + 0.5) / dpi, y = (index / before.width + 0.5) / dpi;
        const auto rect = name_box->bounds;
        require(x >= rect.x && x < rect.x + rect.width && y >= rect.y && y < rect.y + rect.height,
                "Settings edit overlay escaped the clipped input");
        ++changed;
    }
    require(changed > 30, "D3D12 did not draw the Settings caret and selection");
    std::cout << "{\"text_editing\":\"passed\",\"grapheme_hit_probes\":145,\"changed_pixels\":" << changed
              << ",\"clipboard\":\"injected_utf16\",\"validation_errors\":" << (validation ? "0" : "null")
              << ",\"adapter\":" << std::quoted(renderer.selection().adapter->name) << "}\n";
}

void verifyNameIme(HWND window, Settings& settings, WindowInput& input, sdk::Renderer& renderer, bool validation) {
    SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(&input));
    const SettingsWindowBinding binding{window};
    std::optional<ImeUpdate> next;
    unsigned reads{}, cancels{}, positions{};
    double dpi = 1;
    std::optional<RECT> area;
    std::uint32_t mask{};
    input.read = [&](HWND sender, WPARAM, LPARAM) -> Result<ImeUpdate> {
        require(sender == window && next.has_value(), "Unexpected IMM payload read");
        ++reads;
        return std::move(*std::exchange(next, std::nullopt));
    };
    input.cancel_native = [&](HWND sender) {
        require(sender == window && !input.ime.active(), "Native cancellation ran before retiring the edit");
        ++cancels;
    };
    input.place = [&](HWND sender, RECT bounds, std::uint32_t indices) {
        require(sender == window && bounds.left < bounds.right && bounds.top < bounds.bottom,
                "Invalid IME candidate rectangle");
        area = bounds;
        mask = indices;
        ++positions;
    };
    input.scale = [&](HWND) { return dpi; };
    struct RestoreNativeFixture {
        WindowInput& input;
        ~RestoreNativeFixture() {
            input.read = readIme;
            input.cancel_native = cancelIme;
            input.place = placeIme;
            input.scale = [](HWND sender) { return GetDpiForWindow(sender) / 96.0; };
        }
    } restore{input};
    const auto send = [&](UINT message, WPARAM wparam = 0, LPARAM lparam = 0) {
        SendMessageW(window, message, wparam, lparam);
        input.rethrow();
    };
    const auto deliver = [&](LPARAM flags, ImeUpdate value) {
        next = std::move(value);
        send(WM_IME_COMPOSITION, 0, flags);
        require(!next, "Expected IMM payload read was dropped");
    };
    const auto start = [&] {
        input.updateMetrics(window);
        send(WM_SETFOCUS);
        settings.editName("AoldZ");
        const auto session = checked(settings.beginNameInput(), "read fixture name session").value();
        checked(settings.selectName(session, {1, 4}), "select fixture composition range");
        settings.render(340);
        send(WM_IME_STARTCOMPOSITION);
        require(input.ime.token().has_value() && !input.ime.preview() && area.has_value() &&
                checked(input.host.state(input.handle), "read IME fixture host focus").focused,
                "Start did not capture the selected range/common host token");
    };
    const auto render = [&](const DisplayList& list) {
        const sdk::OffscreenTarget target{425, 295, sdk::Format::rgba8_unorm, background};
        auto image = std::get<sdk::OffscreenImage>(native(renderer.render(list, target, {1.25})));
        require(image.validation_errors.has_value() == validation && image.validation_errors.value_or(0) == 0,
                "D3D12 validation failed for IME preedit");
        return image;
    };

    struct Case { double dpi; std::wstring_view preedit, result; };
    const std::array cases{
        Case{1, L"\u314e\u314f", L"\ud55c\uae00"},
        Case{1.25, L"\u306b\u307b\u3093", L"\u65e5\u672c\u8a9e"},
        Case{2, L"zhong", L"\u4e2d\u6587"},
    };
    std::size_t changed_pixels{}, feedback_changed_pixels{};
    for (const auto& fixture : cases) {
        dpi = fixture.dpi;
        start();
        const auto original = settings.displayList();
        deliver(GCS_COMPSTR | GCS_CURSORPOS, {{}, std::wstring(fixture.preedit), fixture.preedit.size()});
        require(input.ime.preview() && input.ime.preview()->text ==
                "A" + checked(clipboardUtf8(fixture.preedit), "convert fixture preedit") + "Z" &&
                settings.name() == "AoldZ" && settings.nameSelection() == TextSelection{1, 4},
                "Preedit escaped its provisional range");
        deliver(GCS_CURSORPOS, {{}, {}, 0});
        require(input.ime.preview()->caret == TextSelection{1, 1}, "UTF-16 cursor-only update did not reach the preview");
        const auto old_pos = positions;
        send(WM_IME_NOTIFY, IMN_OPENCANDIDATE, 0x5);
        require(positions > old_pos && mask == 0x5, "Candidate list indices were not forwarded");
        if (dpi == 1.25) {
            settings.render(340, {}, [&](const DrawText& draw, TextSelection selection) {
                return input.hits.decoration(draw, selection, dpi);
            }, input.ime.preview());
            const auto before = render(original), after = render(settings.displayList());
            const auto name = std::ranges::find(settings.frame().boxes(), settings.handle(Control::username), &LayoutBox::component);
            require(name != settings.frame().boxes().end() && before.pixels.size() == after.pixels.size(),
                    "IME fixture lost its name geometry");
            for (std::size_t i = 0; i < before.pixels.size(); ++i) {
                if (before.pixels[i] == after.pixels[i]) continue;
                const auto x = (i % before.width + 0.5) / dpi, y = (i / before.width + 0.5) / dpi;
                const auto rect = name->bounds;
                require(x >= rect.x && x < rect.x + rect.width && y >= rect.y && y < rect.y + rect.height,
                        "IME preview escaped the input clip");
                ++changed_pixels;
            }
            const auto utf8 = checked(clipboardUtf8(fixture.preedit), "convert feedback fixture preedit");
            const std::array<TextFeedbackSpan, 2> styles{{{0, 3, TextFeedbackStyle::highlight | TextFeedbackStyle::primary},
                {3, utf8.size(), TextFeedbackStyle::secondary}}};
            checked(input.host.updateComposition(input.handle, *input.ime.token(), utf8, {0, 0}, styles),
                "deliver portable feedback to Settings");
            require(input.ime.preview() && input.ime.preview()->feedback == std::vector<TextFeedbackSpan>{
                {1, 4, styles[0].style}, {4, 1 + utf8.size(), styles[1].style}} &&
                settings.name() == "AoldZ", "Feedback escaped preview or lost its projected styles");
            settings.render(340, {}, [&](const DrawText& draw, TextSelection selection) {
                return input.hits.decoration(draw, selection, dpi);
            }, input.ime.preview());
            const auto styled = render(settings.displayList());
            require(after.pixels.size() == styled.pixels.size(), "Feedback render extent changed");
            for (std::size_t i = 0; i < after.pixels.size(); ++i) {
                if (after.pixels[i] == styled.pixels[i]) continue;
                const auto x = (i % after.width + 0.5) / dpi, y = (i / after.width + 0.5) / dpi;
                const auto rect = name->bounds;
                require(x >= rect.x && x < rect.x + rect.width && y >= rect.y && y < rect.y + rect.height,
                    "Feedback paint escaped the input clip");
                ++feedback_changed_pixels;
            }
        }
        send(WM_CHAR, L'x');
        require(settings.name() == "AoldZ", "Ordinary character was admitted during composition");
        const auto old_token = *input.ime.token();
        deliver(GCS_RESULTSTR | GCS_COMPSTR, {std::wstring(fixture.result), std::wstring(L"\u3042"), 1});
        require(input.ime.token() && *input.ime.token() != old_token &&
                input.host.updateComposition(input.handle, old_token, "stale", {5, 5}) == std::unexpected(ErrorCode::stale_handle),
                "IMM result did not retire its common token before starting the next preedit");
        const auto expected = "A" + checked(clipboardUtf8(fixture.result), "convert fixture result") + "Z";
        require(settings.name() == expected && input.ime.preview() &&
                input.ime.preview()->text == expected.substr(0, expected.size() - 1) + "\u3042Z",
                "Combined result and new preedit did not reanchor at the commit");
        send(WM_IME_ENDCOMPOSITION);
        send(WM_IME_CHAR, fixture.result.front());
        send(WM_IME_COMPOSITION, 0, GCS_RESULTSTR);
        require(!input.ime.preview() && settings.name() == expected && settings.keyEvent({KeyAction::down, {'Z', KeyModifiers::control}}) &&
                settings.name() == "AoldZ" && settings.nameSelection() == TextSelection{1, 4},
                "Result appeared twice or lost its single undo boundary");
    }
    require(changed_pixels > 30 && feedback_changed_pixels > 30, "D3D12 did not render preview or styled feedback");

    start();
    deliver(GCS_COMPSTR | GCS_CURSORPOS, {{}, std::wstring(L"\xd83d\xde42"), 1});
    require(input.ime.preview()->caret == TextSelection{1, 1}, "Composition cursor split a UTF-16 surrogate pair");
    const auto rejected_token = *input.ime.token();
    deliver(GCS_RESULTSTR, {std::wstring(33, L'a'), {}, {}});
    require(settings.name() == "AoldZ" && !input.ime.preview() && input.ime.token() == rejected_token,
            "Rejected composition escaped the Settings bound or consumed its token");
    deliver(GCS_COMPSTR, {{}, std::wstring(L"\xd83d"), {}});
    require(!input.ime.preview() && settings.name() == "AoldZ", "Ill-formed UTF-16 entered the preview");
    deliver(GCS_COMPSTR, {{}, std::wstring(L"\u4e2d"), {}});
    const auto reads_before_blur = reads;
    const auto blurred_token = *input.ime.token();
    send(WM_KILLFOCUS);
    require(!input.ime.preview() && !input.ime.token() && cancels == 1 &&
            !checked(input.host.state(input.handle), "read blurred host state").focused &&
            !checked(settings.beginNameInput(), "read blurred Settings focus") &&
            input.host.commitComposition(input.handle, blurred_token, "stale") == std::unexpected(ErrorCode::stale_handle),
            "Focus loss did not retire the common composition/focus session");
    checked(settings.input().setFocus(settings.handle(Control::username)), "refocus Settings after IME blur");
    send(WM_IME_COMPOSITION, 0, GCS_RESULTSTR);
    send(WM_IME_ENDCOMPOSITION);
    require(reads == reads_before_blur && settings.name() == "AoldZ", "Late commit crossed focus generations");

    start();
    deliver(GCS_COMPSTR, {{}, std::wstring(L"\u3042"), {}});
    send(WM_IME_COMPOSITION);
    require(!input.ime.preview() && settings.name() == "AoldZ", "Native cancellation committed the preedit");

    dpi = 1;
    start();
    deliver(GCS_COMPSTR, {{}, std::wstring(L"\ud558"), {}});
    const auto old_area = *area;
    dpi = 1.25;
    RECT window_rect{};
    require(GetWindowRect(window, &window_rect), "Read IME fixture window extent");
    send(WM_DPICHANGED, MAKEWPARAM(120, 120), reinterpret_cast<LPARAM>(&window_rect));
    input.position(window);
    require(area && !EqualRect(&*area, &old_area), "DPI change did not reposition the active composition");
    next = ImeUpdate{std::wstring(L"\ud55c"), {}, {}};
    require(PostMessageW(window, WM_IME_COMPOSITION, 0, GCS_RESULTSTR), "Queue IME result after End");
    send(WM_IME_ENDCOMPOSITION);
    MSG pending{};
    require(input.ime.active() && PeekMessageW(&pending, window, WM_IME_COMPOSITION, WM_IME_COMPOSITION, PM_REMOVE),
            "Queued result did not retain its composition lease");
    DispatchMessageW(&pending);
    input.rethrow();
    require(!next && !input.ime.active() && settings.name() == "A\ud55cZ", "End-before-result lost or duplicated the commit");

    start();
    deliver(GCS_COMPSTR, {{}, std::wstring(L"\u3042"), {}});
    const auto session = checked(settings.beginNameInput(), "read unchanged focus for selection test").value();
    checked(settings.selectName(session, {0, 0}), "change selection during IME preview");
    const auto before_selection_change = reads;
    send(WM_IME_COMPOSITION, 0, GCS_RESULTSTR);
    require(!input.ime.active() && reads == before_selection_change && settings.name() == "AoldZ",
            "A pending commit replaced a superseded selection");

    const auto unit_area = candidateArea({9.25, 13.25, 2, 11}, 1, {0, 0, 200, 200});
    const auto scaled_area = candidateArea({9.25, 13.25, 2, 11}, 1.25, {0, 0, 200, 200});
    const auto edge_area = candidateArea({300, 300, 2, 11}, 2, {0, 0, 200, 200});
    const RECT unit_expected{9, 13, 12, 25}, scaled_expected{11, 16, 15, 31}, edge_expected{199, 199, 200, 200};
    require(unit_area && EqualRect(&*unit_area, &unit_expected) && scaled_area && EqualRect(&*scaled_area, &scaled_expected) &&
            edge_area && EqualRect(&*edge_area, &edge_expected), "Candidate placement failed DPI conversion or client clipping");
    const auto count = GetKeyboardLayoutList(0, nullptr);
    std::vector<HKL> layouts(static_cast<std::size_t>(std::max(count, 0)));
    if (count > 0) layouts.resize(static_cast<std::size_t>(GetKeyboardLayoutList(count, layouts.data())));
    const auto loaded = [&](WORD language) {
        return std::ranges::any_of(layouts, [&](HKL layout) {
            return PRIMARYLANGID(LOWORD(reinterpret_cast<UINT_PTR>(layout))) == language && ImmIsIME(layout);
        });
    };
    const ImmContext native_context(window);
    bool native_candidate{};
    if (native_context.get()) {
        placeIme(window, *scaled_area, 1);
        CANDIDATEFORM native_form{};
        native_candidate = ImmGetCandidateWindow(native_context.get(), 0, &native_form) &&
            native_form.dwStyle == CFS_EXCLUDE && EqualRect(&native_form.rcArea, &*scaled_area);
    }
    std::cout << "{\"ime_bridge\":\"passed\",\"language_fixtures\":[\"ko\",\"ja\",\"zh\"],"
              << "\"dpi_scales\":[1,1.25,2],\"candidate_positions\":" << positions << ",\"changed_pixels\":" << changed_pixels
              << ",\"feedback_changed_pixels\":" << feedback_changed_pixels
              << ",\"loaded_imm_layouts\":{\"ko\":" << std::boolalpha << loaded(LANG_KOREAN)
              << ",\"ja\":" << loaded(LANG_JAPANESE) << ",\"zh\":" << loaded(LANG_CHINESE) << "},\"native_context\":"
              << (native_context.get() != nullptr) << ",\"native_candidate_geometry_roundtrip\":" << native_candidate
              << ",\"end_before_result\":true,\"common_ime_tokens\":true,\"active_ime_verified\":false,\"validation_errors\":"
              << (validation ? "0" : "null") << ",\"adapter\":" << std::quoted(renderer.selection().adapter->name) << "}\n";
}

void verifyAccessibility(HWND window, Settings& settings, WindowInput& input, HDESK desktop) {
    input.accessibility.emplace(window);
    SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(&input));
    const SettingsWindowBinding binding{window};
    settings.render(340);
    ShowWindow(window, SW_SHOWNOACTIVATE);
    SetFocus(window);
    require(GetFocus() == window, "Settings cannot focus on isolated accessibility desktop");
    input.refreshAccessibility(window);
    require(input.routeKey(window, WM_KEYDOWN, VK_TAB, 0, KeyModifiers::none) &&
        checked(settings.input().focus(), "read Tab focus") == settings.handle(Control::volume) &&
        input.routeKey(window, WM_KEYDOWN, VK_TAB, 0, KeyModifiers::none) &&
        checked(settings.input().focus(), "read next Tab focus") == settings.handle(Control::notifications) &&
        input.routeKey(window, WM_KEYDOWN, VK_TAB, 0, KeyModifiers::shift) &&
        checked(settings.input().focus(), "read Shift+Tab focus") == settings.handle(Control::volume),
        "Win32 Settings keyboard navigation disagrees with the dispatcher");
    verifyFromAutomationClient(desktop, window, [&] {
        settings.mount(false);
        settings.mount(true);
        settings.render(340);
        input.refreshAccessibility(window);
    });
    input.rethrow();
    require(settings.name() == "Restored" && settings.volume() == 75 && !settings.notifications() && settings.saveCount() == 1,
        "Windows accessibility actions did not reach the shared Settings model exactly once");
    std::cout << "{\"settings_uia\":\"passed\",\"isolated_desktop\":true,\"keyboard_focus\":true,"
              << "\"native_value_event\":true,\"native_invoke_event\":true,\"retired_provider\":true,\"screen_reader_observed\":false}\n";
}

void verifyInspector(HWND window, Settings& settings, WindowInput& input) {
    input.managed = true;
    SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(&input));
    const SettingsWindowBinding binding{window};
    settings.render(340);
    ShowWindow(window, SW_SHOWNOACTIVATE);
    SetFocus(window);
    settings.editName("Inspector test");
    const auto focus = checked(settings.input().focus(), "read original inspector focus");

    const auto toggle = [&] {
        require(input.routeKey(window, WM_KEYDOWN, VK_F12, 0, KeyModifiers::none), "F12 did not route to the Settings inspector");
    };
    toggle();
    require(input.inspector && input.inspector->visible() && GetWindow(input.inspector->window(), GW_OWNER) == window &&
        GetFocus() == window, "Inspector did not open as a nonactivating owned window");
    settings.render(340);
    input.refreshInspector();
    const auto report = [&] {
        const auto edit = FindWindowExW(input.inspector->window(), nullptr, L"EDIT", nullptr);
        require(edit != nullptr, "Inspector report control is absent");
        const auto length = GetWindowTextLengthW(edit);
        std::wstring text(static_cast<std::size_t>(length) + 1, L'\0');
        require(length > 0 && GetWindowTextW(edit, text.data(), length + 1) == length, "Read native Settings inspector report");
        text.resize(static_cast<std::size_t>(length));
        return text;
    };
    require(report().contains(L"Tree revision 1") && report().contains(L"Selection none") && report().contains(L"Layout rebuilt [capture]"),
        "Native inspector did not show the mounted tree and its initial diagnostic capture");
    const auto pickSave = [&] {
        const auto point = settings.point(Control::save);
        const auto dpi = input.dpiScale(window);
        input.routePointer(window, PointerAction::down, {point.x * dpi, point.y * dpi}, KeyModifiers::control);
        input.routePointer(window, PointerAction::up, {point.x * dpi, point.y * dpi}, KeyModifiers::control);
    };
    const auto selectionLine = [&](ComponentHandle handle) {
        return L"Selection Save [" + std::to_wstring(handle.generation()) + L"]";
    };
    const auto activeBinding = [](ComponentHandle handle) {
        return L"can_save -> Save [" + std::to_wstring(handle.generation()) + L"] active";
    };
    const auto save = settings.handle(Control::save);
    pickSave();
    require(report().contains(selectionLine(save)) && report().contains(L"Hit area ") && report().contains(L"Parent offer ") &&
        report().contains(L"Box limits ") && report().contains(L"username -> can_save [computed]") &&
        report().contains(activeBinding(save)) && report().contains(L"Save eligibility true") && settings.saveCount() == 0 &&
        checked(settings.input().focus(), "read focus after inspection") == focus && GetCapture() != window,
        "Inspector picking affected the live form or omitted selected geometry");
    settings.editName("");
    settings.render(340);
    input.refreshInspector();
    require(report().contains(activeBinding(save)) && report().contains(L"Save eligibility false") &&
        settings.performSemanticAction(save, SemanticAction::invoke) == std::unexpected(ErrorCode::invalid_argument) && settings.saveCount() == 0,
        "Native inspector missed the published Save eligibility or the live button did not receive it");
    settings.editName("Inspector test");
    settings.render(340, 145);
    input.refreshInspector();
    require(report().contains(selectionLine(save)) && report().contains(L"Layout rebuilt [viewport]"), "Native inspector missed a viewport resize");
    settings.render(340, 145);
    input.refreshInspector();
    require(report().contains(L"Layout reused") && report().contains(L"Last rebuild [viewport]"),
        "Native inspector missed frame reuse or forgot the preceding rebuild cause");

    settings.mount(false);
    require(!input.inspector->pick(settings, {1, 1}) && report().contains(selectionLine(save)),
        "A pending layout caused the inspector to read a retired generation");
    settings.render(340);
    input.refreshInspector();
    const auto retired = L"can_save -> component [" + std::to_wstring(save.generation()) + L"] retired target";
    require(!report().contains(L"] Save") && report().contains(L"Selection none") && report().contains(retired) &&
        report().contains(L"Save is unmounted"), "Removed component or its retired subscription was misreported");
    settings.mount(true);
    settings.render(340);
    input.refreshInspector();
    const auto remounted = settings.handle(Control::save);
    require(remounted != save && report().contains(L"Selection none"), "Remounted native node reused the retired selection");
    pickSave();
    require(report().contains(selectionLine(remounted)) && report().contains(activeBinding(remounted)) &&
        report().contains(L"Save eligibility true") && !report().contains(activeBinding(save)), "Remounted component did not have its own binding");

    SendMessageW(input.inspector->window(), WM_CLOSE, 0, 0);
    require(!input.inspector->visible() && IsWindow(window), "Closing inspector affected its owner");
    toggle();
    require(input.inspector->visible() && report().contains(selectionLine(remounted)), "Reopening Inspector lost the selected live node");
    toggle();
    require(!input.inspector && !settings.layoutDiagnostics() && IsWindow(window), "Closing the inspector with F12 did not retire the panel and its diagnostics");
    input.rethrow();
    std::cout << "{\"settings_inspector\":\"passed\",\"owned_native_panel\":true,\"read_only_pick\":true,\"retired_selection\":true,"
              << "\"layout_diagnostics\":true,\"binding_diagnostics\":true}\n";
}

class SettingsHost {
public:
    SettingsHost(const sdk::Options& options, const wchar_t* title, RenderColor viewport_color, bool reuse_layout = false,
                 std::shared_ptr<ApplicationHost> application = {})
        : window_(createWindow(false, title)), session_(window(), std::move(application)),
          settings_(session_.settings()), renderer_(native(sdk::Renderer::create(options))), input_(session_.input()) {
        settings_.enableLayoutReuse(reuse_layout);
        // The initial HWND chooses its monitor. Preserve the desired logical client size on that monitor.
        const auto dpi = GetDpiForWindow(window());
        RECT outer{0, 0, MulDiv(scene_width, dpi, 96), MulDiv(scene_height, dpi, 96)};
        const auto style = static_cast<DWORD>(GetWindowLongPtrW(window(), GWL_STYLE));
        const auto extended = static_cast<DWORD>(GetWindowLongPtrW(window(), GWL_EXSTYLE));
        require(dpi && AdjustWindowRectExForDpi(&outer, style, FALSE, extended, dpi) &&
                SetWindowPos(window(), nullptr, 0, 0, outer.right - outer.left, outer.bottom - outer.top,
                             SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE), "Size Settings window for its DPI");
        const auto [width, height] = clientExtent();
        require(width && height, "Settings window has an empty initial client extent");
        width_ = width;
        height_ = height;
        input_.updateMetrics(window());
        native(renderer_->registerFont(1, "Segoe UI"));
        native(renderer_->attachSurface({window(), width_, height_}));
        viewport_ = makeViewport(*renderer_, viewport_color);

        input_.managed = true;
        input_.accessibility.emplace(window());
        input_.paint = [this] { present(); };
        input_.update_layout = [this] { layout(); };
        input_.toggle_profile = [this] { toggleProfiler(); };
        input_.poll_profile = [this] { updateGpuProfile(); };
        input_.toggle_theme = [this] { toggleThemeEditor(); };
        layout();
        SetWindowLongPtrW(window(), GWLP_USERDATA, reinterpret_cast<LONG_PTR>(&input_));
        binding_.emplace(window());
        drop_.emplace(window(), [this](POINTL point) { return input_.nameDropHit(window(), point); },
            [this](std::string_view value) { return input_.dropName(window(), value); });
    }

    HWND window() const noexcept { return window_.get(); }
    Settings& settings() noexcept { return settings_; }
    WindowInput& input() noexcept { return input_; }
    sdk::Renderer& renderer() noexcept { return *renderer_; }
    IDropTarget& dropTarget() const noexcept { return drop_->target(); }

    void show(int command) {
        ShowWindow(window(), command);
        input_.refreshAccessibility(window());
        InvalidateRect(window(), nullptr, FALSE);
    }

    void close() {
        drop_.reset();
        input_.inspector.reset();
        theme_editor_.reset();
        setProfileMode(FrameProfileMode::off);
        profile_panel_.reset();
        input_.cancelComposition(window());
        binding_.reset();
        input_.accessibility.reset();
        native(renderer_->detachSurface());
        session_.close();
    }

    [[nodiscard]] sdk::FrameTicket submitReadback() {
        const auto frame = prepareFrame();
        require(frame.has_value(), "Cannot read back an empty Settings window");
        return native(renderer_->submitSurfaceFrame(settings_.displayList(), background, *frame));
    }

    void setProfileMode(FrameProfileMode mode) {
        if (mode == profile_mode_) return;
        discardGpuProfile();
        profile_mode_ = mode;
        frame_profile_.reset();
        gpu_profile_.reset();
    }

    const std::optional<SettingsFrameProfile>& frameProfile() const noexcept { return frame_profile_; }
    const std::optional<SettingsGpuSample>& gpuProfile() const noexcept { return gpu_profile_; }
    HWND profilerWindow() const noexcept { return profile_panel_ ? profile_panel_->window() : nullptr; }
    HWND themeEditorWindow() const noexcept { return theme_editor_ ? theme_editor_->window() : nullptr; }

    bool routeThemeEditor(MSG& message) {
        if (!theme_editor_) return false;
        const auto handled = theme_editor_->routeMessage(message);
        theme_editor_->rethrow();
        return handled;
    }

    void updateGpuProfile() {
        if (profile_panel_ && !profile_panel_->visible()) {
            setProfileMode(FrameProfileMode::off);
            profile_panel_.reset();
        }
        if (!pending_profile_) return;
        const auto time = native(renderer_->pollSurfaceTiming(pending_profile_->ticket));
        if (!time) return;
        gpu_profile_ = SettingsGpuSample{pending_profile_->frame, *time};
        pending_profile_.reset();
        stopProfileTimer();
        refreshProfilePanel();
    }

private:
    std::pair<std::uint32_t, std::uint32_t> clientExtent() const {
        RECT client{};
        require(GetClientRect(window(), &client), "Read Settings client extent");
        return {static_cast<std::uint32_t>(client.right), static_cast<std::uint32_t>(client.bottom)};
    }

    void layout(SettingsFrameTiming* timing = nullptr) {
        const auto [width, height] = clientExtent();
        const auto dpi = input_.dpiScale(window());
        if (!width || !height || dpi <= 0) return;
        settings_.captureLayoutDiagnostics(input_.inspector && input_.inspector->visible());
        if (input_.ime.synchronize(settings_)) input_.endComposition();
        settings_.render(std::min(340.0, width / dpi), height / dpi,
            [&](const DrawText& draw, TextSelection selection) { return input_.hits.decoration(draw, selection, dpi); },
            input_.ime.preview(), timing);
        input_.refreshInspector();
        if (theme_editor_) {
            theme_editor_->rethrow();
            if (theme_editor_->visible()) theme_editor_->sync();
        }
    }

    std::optional<sdk::DisplayListOptions> prepareFrame(SettingsFrameTiming* timing = nullptr) {
        if (IsIconic(window())) return {};
        const auto [width, height] = clientExtent();
        const auto dpi = input_.dpiScale(window());
        if (!width || !height || dpi <= 0) return {};
        if (width_ != width || height_ != height) {
            discardGpuProfile();
            native(renderer_->resizeSurface(width, height));
            width_ = width;
            height_ = height;
        }
        layout(timing);
        input_.position(window());
        input_.refreshAccessibility(window());
        return display(viewport_, width_ / dpi, dpi);
    }

    void present() {
        if (profile_panel_ || pending_profile_) updateGpuProfile();
        if (profile_mode_ == FrameProfileMode::off) {
            if (const auto frame = prepareFrame()) native(renderer_->presentSurface(settings_.displayList(), background, *frame));
            return;
        }
        SettingsFrameTiming timing;
        if (const auto frame = prepareFrame(&timing)) {
            const auto receipt = native(renderer_->presentProfiledSurface(settings_.displayList(), background, *frame,
                profile_mode_ == FrameProfileMode::gpu));
            frame_profile_ = SettingsFrameProfile{++profile_frame_, timing, receipt};
            if (receipt.gpu_timing) {
                pending_profile_ = PendingProfile{profile_frame_, *receipt.gpu_timing};
                if (profile_panel_) {
                    require(SetTimer(window(), frame_profile_timer, 16, nullptr) != 0, "Schedule Settings GPU timing poll");
                    profile_timer_active_ = true;
                }
            }
            refreshProfilePanel();
        }
    }

    void toggleProfiler() {
        if (profile_panel_ && profile_panel_->visible()) {
            setProfileMode(FrameProfileMode::off);
            profile_panel_.reset();
        } else {
            setProfileMode(FrameProfileMode::off);
            profile_panel_ = std::make_unique<SettingsToolPanel>(window(), L"GraphicsUI Frame Profiler");
            setProfileMode(FrameProfileMode::gpu);
            refreshProfilePanel();
            profile_panel_->show();
            InvalidateRect(window(), nullptr, FALSE);
        }
    }

    void toggleThemeEditor() {
        if (theme_editor_ && theme_editor_->visible()) theme_editor_.reset();
        else theme_editor_ = std::make_unique<SettingsThemeEditor>(window(), settings_);
    }

    void stopProfileTimer() noexcept {
        if (std::exchange(profile_timer_active_, false)) KillTimer(window(), frame_profile_timer);
    }

    void discardGpuProfile() {
        stopProfileTimer();
        if (auto pending = std::exchange(pending_profile_, {}))
            native(renderer_->discardSurfaceTiming(pending->ticket));
    }

    void refreshProfilePanel() {
        if (profile_panel_) profile_panel_->writeReport(frameProfileReport(frame_profile_, gpu_profile_,
            pending_profile_ ? std::optional(pending_profile_->frame) : std::nullopt,
            renderer_->selection().capabilities.gpu_pass_timing));
    }

    struct PendingProfile { std::uint64_t frame; sdk::FrameTicket ticket; };
    SettingsHwnd window_;
    SettingsNativeSession session_;
    Settings& settings_;
    std::unique_ptr<sdk::Renderer> renderer_;
    WindowInput& input_;
    sdk::ViewportImage viewport_;
    std::optional<SettingsWindowBinding> binding_;
    std::optional<NameDropRegistration> drop_;
    std::uint32_t width_{}, height_{};
    FrameProfileMode profile_mode_ = FrameProfileMode::off;
    std::uint64_t profile_frame_{};
    bool profile_timer_active_{};
    std::unique_ptr<SettingsToolPanel> profile_panel_;
    std::unique_ptr<SettingsThemeEditor> theme_editor_;
    std::optional<SettingsFrameProfile> frame_profile_;
    std::optional<SettingsGpuSample> gpu_profile_;
    std::optional<PendingProfile> pending_profile_;
};

class SettingsWindows {
public:
    explicit SettingsWindows(sdk::Options options, bool reuse_layout = false)
        : options_(options), reuse_layout_(reuse_layout),
          application_(checked(ApplicationHost::create(), "create shared Settings application host")) {}

    SettingsHost& open(int show_command) {
        const auto title = L"GraphicsUI Settings · " + std::to_wstring(next_window_);
        auto host = std::make_unique<SettingsHost>(options_, title.c_str(), next_window_ % 2 ? green : orange, reuse_layout_, application_);
        host->show(show_command);
        host->input().rethrow();
        windows_.push_back(std::move(host));
        ++next_window_;
        return *windows_.back();
    }

    void retireClosed() {
        std::erase_if(windows_, [](const auto& host) {
            host->input().rethrow();
            if (!host->input().close_requested) return false;
            host->close();
            return true;
        });
    }

    bool empty() const noexcept { return windows_.empty(); }

    void dispatch(MSG& message) {
        for (const auto& host : windows_)
            if (host->routeThemeEditor(message)) return;
        WindowInput* input{};
        if ((message.message == WM_KEYDOWN || message.message == WM_KEYUP || message.message == WM_SYSKEYDOWN ||
             message.message == WM_SYSKEYUP) && message.hwnd && GetFocus() == message.hwnd) {
            const auto host = std::ranges::find_if(windows_, [&](const auto& current) { return current->window() == message.hwnd; });
            if (host != windows_.end()) input = &(*host)->input();
        }
        bool translate = true;
        if (input && !input->close_requested) {
            const auto modifiers = nativeKeyModifiers();
            if (message.message == WM_KEYDOWN && message.wParam == 'N' && modifiers == KeyModifiers::control && !input->ime.active()) {
                if (!(message.lParam & (1LL << 30))) {
                    try { open(SW_SHOW); }
                    catch (const std::exception& error) { std::cerr << "Open Settings window: " << error.what() << '\n'; }
                }
                return;
            }
            translate = !input->routeKey(message.hwnd, message.message, message.wParam, message.lParam, modifiers);
        }
        if (translate) TranslateMessage(&message);
        DispatchMessageW(&message);
    }

private:
    sdk::Options options_;
    bool reuse_layout_{};
    std::shared_ptr<ApplicationHost> application_;
    std::vector<std::unique_ptr<SettingsHost>> windows_;
    unsigned next_window_ = 1;
};

void runWindows(const sdk::Options& options, bool multiple, bool reuse_layout) {
    SettingsWindows windows(options, reuse_layout);
    windows.open(SW_SHOW);
    if (multiple) windows.open(SW_SHOW);
    while (!windows.empty()) {
        MSG message{};
        const auto result = GetMessageW(&message, nullptr, 0, 0);
        require(result >= 0, "Read Settings window message");
        if (!result) break;
        windows.dispatch(message);
        windows.retireClosed();
    }
}

void paintSettings(SettingsHost& host) {
    InvalidateRect(host.window(), nullptr, FALSE);
    SendMessageW(host.window(), WM_PAINT, 0, 0);
    host.input().rethrow();
}

void awaitSettingsQueue(SettingsHost& host) {
    const auto deadline = Clock::now() + 5s;
    while (native(host.renderer().resourceStatistics()).native_pending_submissions != 0) {
        require(Clock::now() < deadline, "Settings profile queue did not drain");
        std::this_thread::sleep_for(1ms);
    }
}

void verifyThemeEditor(const sdk::Options& options, bool reuse_layout) {
    SettingsHost host(options, L"GraphicsUI Settings theme verification", green, reuse_layout);
    host.show(SW_SHOWNOACTIVATE);
    host.settings().editName("Theme test");
    paintSettings(host);
    const auto original = native(host.renderer().finishFrame(host.submitReadback()));
    require(!options.validation || original.validation_errors == 0, "Theme editor baseline has validation errors");
    const auto save = host.settings().handle(Control::save);
    const auto open = [&] {
        require(host.input().routeKey(host.window(), WM_KEYDOWN, VK_F9, 0, KeyModifiers::none), "F9 did not route to the theme editor");
        const auto dialog = host.themeEditorWindow();
        require(dialog && IsWindowVisible(dialog) && GetWindow(dialog, GW_OWNER) == host.window(), "Theme editor was not owned by Settings");
        return dialog;
    };
    const auto editor = open();
    const auto findField = [&](const char* name) {
        const auto theme = host.settings().editableTheme();
        const auto found = std::ranges::find(theme.tokens, name, &ThemeToken::name);
        require(found != theme.tokens.end(), "Find theme editor token");
        return SettingsThemeEditor::field_id + static_cast<int>(found - theme.tokens.begin());
    };
    const auto background_id = findField("background"), gap_id = findField("gap");
    const auto edit = [&](int id, const wchar_t* value) {
        const auto field = GetDlgItem(editor, id);
        require(field && SetWindowTextW(field, value), "Edit a native theme field");
        paintSettings(host);
    };
    const auto snapshot = [&] {
        auto result = native(host.renderer().finishFrame(host.submitReadback()));
        require(!options.validation || result.validation_errors == 0, "Theme preview has validation errors");
        return result;
    };
    const auto topLeft = [](const sdk::OffscreenImage& image) { return image.pixels[2 * image.width + 2]; };
    edit(background_id, L"#2a7049");
    const auto accepted = snapshot();
    require(topLeft(original) == RenderColor{24, 32, 48} && topLeft(accepted) == RenderColor{42, 112, 73},
        "A native theme edit did not repaint the Settings surface");

    edit(background_id, L"#broken");
    edit(gap_id, L"12");
    wchar_t status[150]{};
    const auto status_field = GetDlgItem(editor, SettingsThemeEditor::status_id);
    require(status_field && GetWindowTextW(status_field, status, static_cast<int>(std::size(status))) > 0 &&
        std::wstring_view(status).contains(L"background") && snapshot().pixels == accepted.pixels,
        "Invalid input omitted the field diagnostic or partially repainted Settings");
    edit(background_id, L"#304860");
    const auto repaired = snapshot();
    require(topLeft(repaired) == RenderColor{48, 72, 96} &&
        host.settings().styleFrame().find(host.settings().handle(Control::root))->properties.gap == 12,
        "A corrected draft did not publish both valid fields");
    auto reset = GetDlgItem(editor, SettingsThemeEditor::reset_id);
    require(reset != nullptr, "Find the theme reset button");
    SendMessageW(reset, BM_CLICK, 0, 0);
    paintSettings(host);
    require(snapshot().pixels == original.pixels && host.settings().handle(Control::save) == save && host.settings().saveSubscribed() &&
        host.settings().name() == "Theme test", "Reset changed the retained Settings state or default pixels");
    SendMessageW(editor, WM_CLOSE, 0, 0);
    require(!IsWindowVisible(editor) && IsWindow(host.window()), "Closing the editor affected Settings");
    open();
    host.close();
    std::cout << "{\"settings_theme_editor\":\"passed\",\"invalid_pixels_preserved\":true,\"reset_pixels\":"
              << original.pixels.size() << ",\"state_retained\":true,\"validation_errors\":" << (options.validation ? "0" : "null")
              << ",\"adapter\":" << std::quoted(host.renderer().selection().adapter->name) << "}\n";
}

void verifyFrameProfiler(const sdk::Options& options, bool reuse_layout) {
    SettingsHost host(options, L"GraphicsUI Settings profile verification", green, reuse_layout);
    host.show(SW_SHOWNOACTIVATE);
    paintSettings(host);
    require(!host.frameProfile() && !host.gpuProfile(), "Profiling was enabled by default");
    const auto baseline = native(host.renderer().finishFrame(host.submitReadback()));
    require(!options.validation || baseline.validation_errors == 0, "Settings profile baseline has validation errors");
    const auto toggle = [&] {
        require(host.input().routeKey(host.window(), WM_KEYDOWN, VK_F11, 0, KeyModifiers::none), "F11 did not route to the profiler");
    };
    toggle();
    const auto panel_window = host.profilerWindow();
    require(panel_window && IsWindowVisible(panel_window) && GetWindow(panel_window, GW_OWNER) == host.window(),
        "Profiler did not open its owned panel");
    paintSettings(host);
    const bool gpu_supported = host.renderer().selection().capabilities.gpu_pass_timing;
    require(host.frameProfile() && !host.frameProfile()->settings.layout_cpu_ms &&
        host.frameProfile()->presentation.statistics.readback_bytes == 0, "A stable frame rebuilt layout or read pixels");
    const auto stable_frame = host.frameProfile()->frame;
    awaitSettingsQueue(host);
    SendMessageW(host.window(), WM_TIMER, frame_profile_timer, 0);
    host.input().rethrow();
    require(host.gpuProfile().has_value() == gpu_supported && (!host.gpuProfile() ||
        (host.gpuProfile()->frame == stable_frame && std::isfinite(host.gpuProfile()->pass_ms) && host.gpuProfile()->pass_ms >= 0)),
        "GPU polling did not correlate the completed timestamp with its frame");
    if (const auto ticket = host.frameProfile()->presentation.gpu_timing) {
        const auto consumed = host.renderer().pollSurfaceTiming(*ticket);
        require(!consumed && consumed.error().code == sdk::ErrorCode::stale_frame, "A completed timing ticket was accepted twice");
    }
    const auto report = [&] {
        const auto edit = FindWindowExW(panel_window, nullptr, L"EDIT", nullptr);
        require(edit != nullptr, "Profiler report control is absent");
        const auto length = GetWindowTextLengthW(edit);
        std::wstring text(static_cast<std::size_t>(length) + 1, L'\0');
        require(length > 0 && GetWindowTextW(edit, text.data(), length + 1) == length, "Read Settings profiler report");
        text.resize(static_cast<std::size_t>(length));
        return text;
    };
    const auto stable = report();
    require(stable.contains(L"Layout reused") && stable.contains(L"Upload staging") && stable.contains(L"Queue submit") &&
        stable.contains(gpu_supported ? L"GPU render pass" : L"GPU timestamps unavailable"), "Profiler report omitted a frame stage");
    const auto profiled = native(host.renderer().finishFrame(host.submitReadback()));
    require(profiled.pixels == baseline.pixels && (!options.validation || profiled.validation_errors == 0),
        "Profiling changed Settings pixels or triggered validation errors");
    require(host.settings().click(Control::language), "Open the Settings language popup");
    paintSettings(host);
    require(host.frameProfile() && host.frameProfile()->settings.layout_cpu_ms && report().contains(L"Layout ") &&
        !report().contains(L"Layout reused"), "Opening the language popup did not show a layout rebuild");
    paintSettings(host);
    require(host.frameProfile() && !host.frameProfile()->settings.layout_cpu_ms, "The steady popup did not reuse layout");
    SendMessageW(panel_window, WM_CLOSE, 0, 0);
    paintSettings(host);
    require(!host.frameProfile() && !host.gpuProfile() && !host.profilerWindow(), "Closing the panel kept profiling active");
    toggle();
    paintSettings(host);
    toggle();
    paintSettings(host);
    require(!host.frameProfile() && !host.profilerWindow(), "Disabling capture with F11 kept a profile");

    if (gpu_supported) {
        auto& renderer = host.renderer();
        const auto capture = [&] { return native(renderer.presentProfiledSurface(host.settings().displayList(), background)); };
        const auto first = capture();
        const auto busy = capture();
        require(first.gpu_timing && !busy.gpu_timing && busy.statistics.submissions == 1 && busy.statistics.readback_bytes == 0,
            "A queued timing prevented ordinary presentation or exceeded the slot budget");
        const auto no_image = renderer.finishFrame(*first.gpu_timing);
        require(!no_image && no_image.error().code == sdk::ErrorCode::stale_frame, "A timestamp was accepted as a pixel readback ticket");
        const auto foreign = native(sdk::Renderer::create(options))->pollSurfaceTiming(*first.gpu_timing);
        require(!foreign && foreign.error().code == sdk::ErrorCode::wrong_device, "A foreign renderer accepted the timing ticket");
        native(renderer.discardSurfaceTiming(*first.gpu_timing));
        const auto before_resize = capture();
        require(before_resize.gpu_timing.has_value(), "Discarding a pending sample did not free the slot");
        RECT client{};
        require(GetClientRect(host.window(), &client), "Read Settings extent before timing resize");
        native(renderer.resizeSurface(client.right + 32, client.bottom + 16));
        const auto stale = renderer.pollSurfaceTiming(*before_resize.gpu_timing);
        require(!stale && stale.error().code == sdk::ErrorCode::stale_frame, "Resize kept an old surface timing ticket");
        native(renderer.resizeSurface(client.right, client.bottom));
    }
    awaitSettingsQueue(host);
    std::cout << "{\"settings_frame_profiler\":\"passed\",\"layout_rebuild_and_reuse\":true,\"disabled_default\":true,"
              << "\"unchanged_pixels\":" << baseline.pixels.size() << ",\"gpu_timestamp_supported\":" << (gpu_supported ? "true" : "false")
              << ",\"validation_errors\":" << (options.validation ? "0" : "null")
              << ",\"adapter\":" << std::quoted(host.renderer().selection().adapter->name) << "}\n";
    host.close();
}

void measureProductBaseline(const sdk::Options& options, unsigned cycles, bool reuse_layout) {
    constexpr unsigned warmup = 8;
    SettingsHost host(options, L"GraphicsUI Settings product baseline", green, reuse_layout);
    const auto capture = [&] {
        auto image = native(host.renderer().finishFrame(host.submitReadback()));
        require(!options.validation || image.validation_errors == 0, "Settings baseline validation failed");
        return image;
    };
    const auto initial_language = host.settings().language();
    const auto toggle = [&] { require(host.settings().click(Control::language), "Settings language menu click failed"); };
    paintSettings(host);
    for (unsigned index = 0; index < warmup; ++index) {
        paintSettings(host);
        toggle(); paintSettings(host); (void)capture();
        toggle(); paintSettings(host); (void)capture();
    }
    require(host.settings().language() == initial_language, "Settings warmup changed language");
    const auto closed = capture();
    toggle(); paintSettings(host);
    const auto alternate = capture();
    require(alternate.pixels != closed.pixels, "Settings popup workload has no pixel change");
    toggle(); paintSettings(host);
    require(capture().pixels == closed.pixels, "Settings popup reference did not restore");
    awaitSettingsQueue(host);
    host.setProfileMode(FrameProfileMode::gpu);
    baseline::header("settings", "wm_paint", host.window(), host.renderer(), options.validation, warmup, cycles,
        baseline::imageFingerprint(closed), options.reuse_composition_targets, options.reuse_upload_buffers, options.reuse_command_lists,
        options.batch_clipped_glyphs, options.reuse_prepared_geometry, reuse_layout, baseline::imageFingerprint(alternate));
    baseline::checkpoint(0, 0, 0, 0., baseline::memory(host.renderer(), host.settings().layoutCacheEntries()));
    std::uint64_t frames{}, pixels{}, last_frame{};
    const auto profiled = [&](const sdk::OffscreenImage& reference) {
        baseline::Frame value;
        const auto start = Clock::now();
        paintSettings(host);
        value.cpu_ms = baseline::elapsedMs(start);
        const auto wait = Clock::now();
        awaitSettingsQueue(host);
        host.updateGpuProfile();
        value.completion_wait_ms = baseline::elapsedMs(wait);
        const auto& current = host.frameProfile();
        const auto& gpu = host.gpuProfile();
        require(current && current->frame > last_frame && gpu.has_value() == host.renderer().selection().capabilities.gpu_pass_timing &&
            (!gpu || gpu->frame == current->frame), "Settings baseline timing is missing or misattributed");
        last_frame = current->frame;
        value.receipt = current->presentation;
        value.gpu_ms = gpu ? std::optional(gpu->pass_ms) : std::nullopt;
        value.update_ms = current->settings.update_cpu_ms;
        value.layout_ms = current->settings.layout_cpu_ms;
        value.layout_cache_hit = current->settings.layout_cache_hit;
        value.list_ms = current->settings.display_list_cpu_ms;
        const auto image = capture();
        require(image.width == reference.width && image.height == reference.height && image.pixels == reference.pixels,
            "Settings product baseline differs from unprofiled reference");
        pixels += image.pixels.size();
        return value;
    };
    for (unsigned cycle = 1; cycle <= cycles; ++cycle) {
        const auto start = Clock::now();
        const auto steady = profiled(closed);
        toggle(); const auto changed = profiled(alternate);
        toggle(); const auto restored = profiled(closed);
        require(host.settings().language() == initial_language && !steady.layout_ms && changed.layout_ms && restored.layout_ms,
            "Settings baseline did not distinguish steady and popup layout paths");
        const auto cycle_ms = baseline::elapsedMs(start);
        baseline::writeFrame(++frames, cycle, "steady", steady);
        baseline::writeFrame(++frames, cycle, "popup_open", changed);
        baseline::writeFrame(++frames, cycle, "popup_close", restored);
        baseline::checkpoint(cycle, frames, pixels, cycle_ms, baseline::memory(host.renderer(), host.settings().layoutCacheEntries()));
    }
    host.close();
    baseline::complete(frames, pixels);
}

void measureFrameProfiler(const sdk::Options& options, bool reuse_layout) {
    SettingsHost host(options, L"GraphicsUI Settings frame timing", green, reuse_layout);
    const auto& selection = host.renderer().selection();
    constexpr int rounds = 6, warmup = 8, samples = 24;
    RECT client{};
    require(GetClientRect(host.window(), &client), "Read Settings profile workload extent");
    std::cout.imbue(std::locale::classic());
    std::cout << std::fixed << std::setprecision(6) << "{\"settings_profile_run\":1,\"adapter\":" << std::quoted(selection.adapter->name)
              << ",\"sdk_fingerprint\":" << std::quoted(selection.sdk_fingerprint) << ",\"width\":" << client.right
              << ",\"height\":" << client.bottom << ",\"dpi\":" << GetDpiForWindow(host.window())
              << ",\"validation\":" << (options.validation ? "true" : "false")
              << ",\"rounds\":" << rounds << ",\"samples_per_round_and_mode\":" << samples
              << ",\"warmup_per_round_and_mode\":" << warmup << ",\"gpu_supported\":"
              << (selection.capabilities.gpu_pass_timing ? "true" : "false") << "}\n";
    const auto write = [](std::optional<double> duration) {
        if (duration) std::cout << *duration;
        else std::cout << "null";
    };
    const auto run = [&](FrameProfileMode mode, int round) {
        host.setProfileMode(mode);
        for (int index = -warmup; index < samples; ++index) {
            const auto start = Clock::now();
            paintSettings(host);
            const auto elapsed = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
            awaitSettingsQueue(host);
            host.updateGpuProfile();
            if (index < 0) continue;
            const auto& current = host.frameProfile();
            const auto& gpu = host.gpuProfile();
            require(current.has_value() == (mode != FrameProfileMode::off) && gpu.has_value() ==
                (mode == FrameProfileMode::gpu && selection.capabilities.gpu_pass_timing) && (!gpu || gpu->frame == current->frame),
                "Timing sample was missing, unexpected or misattributed");
            if (current) require(!current->settings.layout_cpu_ms && current->presentation.statistics.readback_bytes == 0 &&
                current->presentation.statistics.texture_upload_bytes == 0 && current->presentation.statistics.glyph_atlas_reused,
                "Timing workload did not preserve the warm layout and atlas");
            const auto mode_name = mode == FrameProfileMode::off ? "off" : mode == FrameProfileMode::cpu ? "cpu" : "cpu_gpu";
            std::cout << "{\"mode\":\"" << mode_name << "\",\"round\":" << round << ",\"sample\":" << index
                      << ",\"paint_call_ms\":" << elapsed << ",\"update_cpu_ms\":";
            write(current ? std::optional(current->settings.update_cpu_ms) : std::nullopt);
            std::cout << ",\"layout_cpu_ms\":";
            write(current ? current->settings.layout_cpu_ms : std::nullopt);
            std::cout << ",\"display_list_cpu_ms\":";
            write(current ? std::optional(current->settings.display_list_cpu_ms) : std::nullopt);
            std::cout << ",\"display_prepare_cpu_ms\":";
            write(current ? std::optional(current->presentation.display_prepare_cpu_ms) : std::nullopt);
            std::cout << ",\"upload_cpu_ms\":";
            write(current ? std::optional(current->presentation.upload_cpu_ms) : std::nullopt);
            std::cout << ",\"record_cpu_ms\":";
            write(current ? std::optional(current->presentation.record_cpu_ms) : std::nullopt);
            std::cout << ",\"submit_cpu_ms\":";
            write(current ? std::optional(current->presentation.submit_cpu_ms) : std::nullopt);
            std::cout << ",\"present_call_cpu_ms\":";
            write(current ? std::optional(current->presentation.present_call_cpu_ms) : std::nullopt);
            std::cout << ",\"gpu_pass_ms\":";
            write(gpu ? std::optional(gpu->pass_ms) : std::nullopt);
            std::cout << "}\n";
        }
    };
    for (int round = 0; round < rounds; ++round) {
        const std::array modes{FrameProfileMode::off, FrameProfileMode::cpu, FrameProfileMode::gpu};
        for (int index = 0; index < static_cast<int>(modes.size()); ++index)
            run(modes[(round + index) % modes.size()], round);
    }
    host.close();
}

void verifyPlatform(const sdk::Options& options, bool reuse_layout) {
    SettingsWindows windows(options, reuse_layout);
    auto& first = windows.open(SW_SHOWNOACTIVATE);
    auto& second = windows.open(SW_SHOWNOACTIVATE);
    const auto first_window = first.window(), second_window = second.window();
    const auto adapter = first.renderer().selection().adapter->name;
    require(first_window != second_window && IsWindow(first_window) && IsWindow(second_window), "Separate Settings HWNDs are required");
    auto& application = first.input().host;
    const auto first_handle = first.input().handle, second_handle = second.input().handle;
    const auto first_context = checked(application.context(first_handle), "read first Settings host context");
    const auto second_context = checked(application.context(second_handle), "read second Settings host context");
    require(&application == &second.input().host && first_handle != second_handle &&
            &first_context.tree == &first.settings().tree() && &second_context.tree == &second.settings().tree() &&
            &first_context.input == &first.settings().input() && &second_context.input == &second.settings().input(),
            "Settings product did not use one shared ApplicationHost and its independent contexts");
    const auto pixel = [&](const sdk::OffscreenImage& image, double dpi, RenderColor viewport) {
        const auto inset = static_cast<std::uint32_t>(24 * dpi), row = static_cast<std::uint32_t>(150 * dpi);
        require(image.width > inset && image.height > row && image.pixels[std::size_t(row) * image.width + image.width - inset] == viewport &&
            (!image.validation_errors || *image.validation_errors == 0) && (!options.validation || image.validation_errors == 0),
            "A Settings surface returned incorrect pixels or validation errors");
    };

    SendMessageW(first_window, WM_PAINT, 0, 0);
    SendMessageW(second_window, WM_PAINT, 0, 0);
    first.input().rethrow();
    second.input().rethrow();
    const auto sibling_ticket = second.submitReadback();
    const auto wrong_owner = first.renderer().finishFrame(sibling_ticket);
    require(!wrong_owner && wrong_owner.error().code == sdk::ErrorCode::wrong_device, "A frame ticket crossed Windows renderers");

    RECT current_client{}, current_outer{};
    require(GetClientRect(first_window, &current_client) && GetWindowRect(first_window, &current_outer), "Read initial Settings target geometry");
    const auto chrome_width = current_outer.right - current_outer.left - current_client.right;
    const auto chrome_height = current_outer.bottom - current_outer.top - current_client.bottom;
    const auto sibling_scale = second.input().dpiScale(second_window);
    const auto sibling_state = checked(application.state(second_handle), "read sibling host metrics");
    std::vector<std::pair<std::uint32_t, std::uint32_t>> dpi_extents;
    const auto resizeFirst = [&](UINT dpi) {
        // Keep the 200% outer rectangle within small hosted desktops to avoid native track-size limits.
        constexpr int fixture_width = 384;
        const auto wanted_width = MulDiv(fixture_width, dpi, 96), wanted_height = MulDiv(scene_height, dpi, 96);
        const RECT suggested{current_outer.left, current_outer.top, current_outer.left + wanted_width + chrome_width,
            current_outer.top + wanted_height + chrome_height};
        SendMessageW(first_window, WM_DPICHANGED, MAKEWPARAM(dpi, dpi), reinterpret_cast<LPARAM>(&suggested));
        first.input().rethrow();
        require(first.input().dpiScale(first_window) == dpi / 96.0 && second.input().dpiScale(second_window) == sibling_scale,
            "DPI change did not remain local to its Settings window");
        RECT actual_outer{}, actual_client{};
        require(GetWindowRect(first_window, &actual_outer) && EqualRect(&actual_outer, &suggested) &&
            GetClientRect(first_window, &actual_client) && actual_client.right > 0 && actual_client.bottom > 0,
            "DPI change did not apply the suggested Win32 window rectangle");
        const auto image = native(first.renderer().finishFrame(first.submitReadback()));
        require(image.width == static_cast<std::uint32_t>(actual_client.right) && image.height == static_cast<std::uint32_t>(actual_client.bottom),
            "DPI resize did not match the native client rectangle");
        const auto common = checked(application.state(first_handle), "read scaled Settings host metrics");
        require(common.metrics == HostWindowMetrics{image.width, image.height, dpi / 96.0, false} &&
                checked(application.state(second_handle), "read sibling host metrics").metrics == sibling_state.metrics,
                "Native DPI/extent change did not synchronize only the target common window");
        pixel(image, dpi / 96.0, green);
        dpi_extents.emplace_back(image.width, image.height);
    };
    resizeFirst(96);
    const auto old_ticket = first.submitReadback();
    resizeFirst(120);
    const auto stale = first.renderer().finishFrame(old_ticket);
    require(!stale && stale.error().code == sdk::ErrorCode::stale_frame, "A resized window kept its old surface ticket");
    resizeFirst(192);
    pixel(native(second.renderer().finishFrame(sibling_ticket)), sibling_scale, orange);

    // Focus and capture use the real HWNDs. Composition content is supplied by the fixture.
    SetFocus(first_window);
    first.settings().editName("source");
    first.input().read = [](HWND, WPARAM, LPARAM) -> Result<ImeUpdate> { return ImeUpdate{{}, L"\ud55c", 1}; };
    SendMessageW(first_window, WM_IME_STARTCOMPOSITION, 0, 0);
    SendMessageW(first_window, WM_IME_COMPOSITION, 0, GCS_COMPSTR);
    require(first.input().ime.preview() && first.input().ime.token() && !second.input().ime.preview(),
        "Composition started on the wrong window or lacked a common token");
    const auto old_native_token = *first.input().ime.token();
    SetFocus(second_window);
    require(GetFocus() == second_window && !first.input().ime.preview() && !first.input().ime.token() &&
        !checked(first.settings().beginNameInput(), "Read retired window's input session") &&
        !checked(application.state(first_handle), "read retired common focus").focused &&
        checked(application.state(second_handle), "read new common focus").focused &&
        application.commitComposition(first_handle, old_native_token, "stale") == std::unexpected(ErrorCode::stale_handle),
        "Focus transfer left a name session/common token in the previous window");
    SendMessageW(first_window, WM_IME_COMPOSITION, 0, GCS_RESULTSTR);
    require(first.settings().name() == "source" && second.settings().name() == "Guest", "A late IME result crossed Windows");

    SetFocus(first_window);
    first.settings().editName("");
    SendMessageW(first_window, WM_CHAR, 0xd83d, 0);
    SetFocus(second_window);
    second.settings().editName("receiver");
    SendMessageW(second_window, WM_CHAR, 0xde42, 0);
    SendMessageW(first_window, WM_CHAR, 0xde42, 0);
    require(first.settings().name().empty() && second.settings().name() == "receiver", "Partial surrogate survived a window transfer");
    SendMessageW(second_window, WM_IME_STARTCOMPOSITION, 0, 0);
    second.input().rethrow();
    const auto minimized_token = second.input().ime.token();
    require(minimized_token.has_value(), "Minimize fixture did not start common composition");
    SendMessageW(second_window, WM_SIZE, SIZE_MINIMIZED, 0);
    second.input().rethrow();
    const auto minimized = checked(application.state(second_handle), "read minimized common state");
    require(minimized.metrics.minimized && !minimized.focused && !second.input().ime.token() &&
            application.commitComposition(second_handle, *minimized_token, "stale") == std::unexpected(ErrorCode::stale_handle),
            "Minimize did not retire common native focus and composition");
    SendMessageW(second_window, WM_SIZE, SIZE_RESTORED, 0);
    second.input().rethrow();
    require(!checked(application.state(second_handle), "read restored common state").metrics.minimized &&
            !checked(second.settings().beginNameInput(), "read restored component focus"),
            "Restore revived a minimized component edit session");

    const auto clientPoint = [](SettingsHost& host, Control control) {
        const auto point = host.settings().point(control);
        const auto dpi = host.input().dpiScale(host.window());
        return POINT{std::lround(point.x * dpi), std::lround(point.y * dpi)};
    };
    const auto onScreen = [&](SettingsHost& host, Control control) {
        auto client = clientPoint(host, control);
        require(ClientToScreen(host.window(), &client), "Convert Settings drop point to screen coordinates");
        return POINTL{client.x, client.y};
    };
    SetFocus(first_window);
    const auto click = clientPoint(first, Control::username);
    SendMessageW(first_window, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(click.x, click.y));
    require(GetCapture() == first_window && checked(first.settings().input().capturedPointer(pointer_id), "Read scaled capture") == first.settings().handle(Control::username),
        "200 percent scale did not map pointer capture to the name field");
    SetCapture(second_window);
    require(!checked(first.settings().input().capturedPointer(pointer_id), "Read retired capture") && !first.input().selection_drag,
        "Lost native capture retained Settings selection state");
    ReleaseCapture();

    auto mixed = Microsoft::WRL::Make<DropTextFixture>(L"\u05e9\u05dc\u05d5\u05dd 12 \ud55c\xd83d\xde42");
    auto multiline = Microsoft::WRL::Make<DropTextFixture>(L"bad\nname");
    auto invalid_utf16 = Microsoft::WRL::Make<DropTextFixture>(L"\xd83d");
    auto without_nul = Microsoft::WRL::Make<DropTextFixture>(L"unterminated", true, false);
    auto unsupported = Microsoft::WRL::Make<DropTextFixture>(L"unsupported", false);
    auto too_long = Microsoft::WRL::Make<DropTextFixture>(std::wstring(33, L'x'));
    require(mixed && multiline && invalid_utf16 && without_nul && unsupported && too_long, "Create OLE Unicode data fixtures");
    const auto receiver = onScreen(first, Control::username);
    const auto outside = onScreen(first, Control::title);
    auto& target = first.dropTarget();
    DWORD effect = DROPEFFECT_COPY | DROPEFFECT_MOVE;
    require(target.DragEnter(mixed.Get(), 0, outside, &effect) == S_OK && effect == DROPEFFECT_NONE && first.settings().name().empty(),
        "DragEnter accepted the title or committed the payload");
    effect = DROPEFFECT_COPY | DROPEFFECT_MOVE;
    require(target.DragOver(0, receiver, &effect) == S_OK && effect == DROPEFFECT_COPY, "Scaled Settings name did not accept text drag-over");
    require(target.DragLeave() == S_OK, "Leave Settings drop target");
    effect = DROPEFFECT_COPY;
    require(target.Drop(mixed.Get(), 0, receiver, &effect) == S_OK && effect == DROPEFFECT_NONE, "Canceled drag committed a Settings value");
    const auto drop = [&](IDataObject* data, POINTL point, DWORD allowed = DROPEFFECT_COPY) {
        DWORD response = allowed;
        require(target.DragEnter(data, 0, point, &response) == S_OK, "Route Settings OLE DragEnter");
        response = allowed;
        require(target.Drop(data, 0, point, &response) == S_OK, "Route Settings OLE Drop");
        return response;
    };
    for (auto* data : {multiline.Get(), invalid_utf16.Get(), without_nul.Get(), unsupported.Get(), too_long.Get()})
        require(drop(data, receiver) == DROPEFFECT_NONE && first.settings().name().empty(), "Invalid native drop mutated a Settings value");
    require(drop(mixed.Get(), outside) == DROPEFFECT_NONE && drop(mixed.Get(), receiver, DROPEFFECT_MOVE) == DROPEFFECT_NONE &&
        first.settings().name().empty(), "Drop accepted an invalid target or a move-only source");
    const auto unicode = "\u05e9\u05dc\u05d5\u05dd 12 \ud55c\U0001f642";
    require(drop(mixed.Get(), receiver) == DROPEFFECT_COPY && first.settings().name() == unicode && second.settings().name() == "receiver",
        "Valid mixed-direction drop did not update exactly its target window");
    effect = DROPEFFECT_COPY;
    require(target.Drop(mixed.Get(), 0, receiver, &effect) == S_OK && effect == DROPEFFECT_NONE, "Repeated Drop reused an expired drag");
    const auto boundaries = checked(textBoundaries(first.settings().name()), "Read mixed-direction grapheme boundaries");
    const auto draw = first.settings().nameDraw();
    for (double x = draw.bounds.x; x < draw.bounds.x + draw.bounds.width; x += 4) {
        const auto hit = first.input().hits.offsetAt(draw, {x, draw.bounds.y + 3}, 2.0);
        require(std::ranges::binary_search(boundaries.graphemes, hit), "Mixed-direction hit left a valid grapheme boundary");
    }

    std::wstring fixture_clipboard;
    first.input().write_clipboard = [&](HWND sender, std::string_view value) -> Result<void> {
        require(sender == first_window, "Clipboard write used another native window");
        auto encoded = nameUtf16(value);
        if (!encoded) return std::unexpected(encoded.error());
        fixture_clipboard = std::move(*encoded);
        return {};
    };
    second.input().read_clipboard = [&](HWND sender) -> Result<std::string> {
        require(sender == second_window, "Clipboard read used another native window");
        return clipboardUtf8(fixture_clipboard);
    };
    const auto shortcut = [](SettingsHost& host, WPARAM key) {
        require(host.input().routeKey(host.window(), WM_KEYDOWN, key, 0, KeyModifiers::control), "Run Settings edit shortcut");
    };
    shortcut(first, 'A');
    shortcut(first, 'C');
    shortcut(first, 'Z');
    require(first.settings().name().empty(), "Dropped name did not create exactly one undo step");
    SetFocus(second_window);
    second.settings().editName("receiver");
    shortcut(second, 'A');
    shortcut(second, 'V');
    require(first.settings().name().empty() && second.settings().name() == unicode, "Clipboard fixture did not use the focused window's edit session");

    Microsoft::WRL::ComPtr<IDropTarget> retired_target(&target);
    const auto survivor = second.submitReadback();
    SendMessageW(first_window, WM_CLOSE, 0, 0);
    windows.retireClosed();
    require(!IsWindow(first_window) && IsWindow(second_window) && !windows.empty() &&
        application.state(first_handle) == std::unexpected(ErrorCode::stale_handle) &&
        application.state(second_handle).has_value(), "Closing one Settings window retained its common session or terminated the other");
    effect = DROPEFFECT_COPY;
    require(retired_target->DragEnter(mixed.Get(), 0, receiver, &effect) == S_OK && effect == DROPEFFECT_NONE,
        "A retired OLE target accessed its former window");
    pixel(native(second.renderer().finishFrame(survivor)), sibling_scale, orange);
    SendMessageW(second_window, WM_CLOSE, 0, 0);
    windows.retireClosed();
    require(windows.empty() && !IsWindow(second_window) &&
        application.state(second_handle) == std::unexpected(ErrorCode::stale_handle), "Last common Settings window did not retire");
    std::cout << "{\"settings_platform\":\"passed\",\"independent_hwnds\":2,\"dpi_percent\":[100,125,200],\"client_extents\":[";
    for (std::size_t index = 0; index < dpi_extents.size(); ++index) {
        if (index != 0) std::cout << ',';
        const auto [width, height] = dpi_extents[index];
        std::cout << '[' << width << ',' << height << ']';
    }
    std::cout << "],"
              << "\"drag_drop\":\"registered_ole_fixture\",\"clipboard\":\"utf16_fixture\",\"physical_monitor_move\":false,"
              << "\"common_application_host\":true,\"common_ime_tokens\":true,\"minimize_restore_protocol\":true,"
              << "\"adapter\":" << std::quoted(adapter) << ",\"validation_errors\":" << (options.validation ? "0" : "null") << "}\n";
}

} // namespace

int main(int argc, char** argv) {
    try {
        bool checking = false, checking_edit = false, checking_ime = false, checking_accessibility = false;
        bool observe = false, warp = false, recover = false, validation = false;
        bool checking_platform = false, checking_inspector = false, multiple = false;
        bool checking_profiler = false, measuring_profiler = false, checking_theme_editor = false;
        unsigned product_baseline_cycles{};
        bool reuse_composition_targets{}, reuse_upload_buffers{}, reuse_command_lists{};
        bool batch_clipped_glyphs{}, reuse_prepared_geometry{}, reuse_layout{};
        for (int index = 1; index < argc; ++index) {
            const std::string_view argument(argv[index]);
            if (argument == "--verify") checking = true;
            else if (argument == "--verify-text") checking_edit = true;
            else if (argument == "--verify-ime") checking_ime = true;
            else if (argument == "--verify-accessibility") checking_accessibility = true;
            else if (argument == "--verify-platform") checking_platform = true;
            else if (argument == "--verify-inspector") checking_inspector = true;
            else if (argument == "--verify-frame-profiler") checking_profiler = true;
            else if (argument == "--profile-frames") measuring_profiler = true;
            else if (argument == "--product-baseline" && index + 1 < argc) {
                const std::string_view value(argv[++index]);
                unsigned count{};
                for (const auto digit : value) {
                    require(digit >= '0' && digit <= '9' && count <= 3600, "Invalid product baseline cycle count");
                    count = count * 10 + static_cast<unsigned>(digit - '0');
                }
                require(count > 0 && count <= 3600, "Product baseline cycles must be 1..3600");
                product_baseline_cycles = count;
            }
            else if (argument == "--verify-theme-editor") checking_theme_editor = true;
            else if (argument == "--multi-window") multiple = true;
            else if (argument == "--observe") checking = observe = true;
            else if (argument == "--reuse-composition-targets") reuse_composition_targets = true;
            else if (argument == "--reuse-upload-buffers") reuse_upload_buffers = true;
            else if (argument == "--reuse-command-lists") reuse_command_lists = true;
            else if (argument == "--batch-clipped-glyphs") batch_clipped_glyphs = true;
            else if (argument == "--reuse-prepared-geometry") reuse_prepared_geometry = true;
            else if (argument == "--reuse-settings-layout") reuse_layout = true;
            else if (argument == "--warp") warp = true;
            else if (argument == "--recover") recover = true;
            else if (argument == "--validation") validation = true;
            else throw std::runtime_error("Usage: gui_sdk_settings [--multi-window|--verify|--verify-text|--verify-ime|--verify-accessibility|--verify-platform|--verify-inspector|--verify-frame-profiler|--profile-frames|--product-baseline N|--verify-theme-editor|--observe] [--warp] [--recover] [--validation]");
        }
        require(!(checking_edit || checking_ime) || (!checking && !recover && !(checking_edit && checking_ime)),
                "Choose a single Settings verification mode");
        require(!checking_accessibility || !(checking || checking_edit || checking_ime || warp || recover || validation),
                "Choose the standalone accessibility verification mode");
        require(!checking_inspector || !(checking || checking_edit || checking_ime || checking_accessibility || checking_platform ||
            multiple || warp || recover || validation), "Choose the standalone inspector verification mode");
        require(!(checking_platform || multiple) || !(checking || checking_edit || checking_ime || checking_accessibility || recover ||
            (checking_platform && multiple)), "Choose a single Settings window or verification mode");
        const bool using_profiler = checking_profiler || measuring_profiler || product_baseline_cycles;
        require(!(using_profiler || checking_theme_editor) || !(checking || checking_edit || checking_ime || checking_accessibility || checking_platform ||
            checking_inspector || multiple || recover || (using_profiler && checking_theme_editor) || (checking_profiler && measuring_profiler) ||
            (product_baseline_cycles && (checking_profiler || measuring_profiler))),
            "Choose a single Settings developer tool mode");
        if (!SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2)) {
            require(AreDpiAwarenessContextsEqual(GetThreadDpiAwarenessContext(), DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2),
                "Settings requires Per-Monitor DPI Awareness V2");
        }
        std::optional<AutomationDesktop> desktop;
        if (checking_accessibility || checking_platform || checking_inspector || using_profiler || checking_theme_editor) desktop.emplace();
        OleApartment ole;
        sdk::Options options;
        options.adapter_class = warp ? sdk::AdapterClass::software : sdk::AdapterClass::hardware;
        options.validation = validation;
        options.enable_device_loss_testing = recover;
        options.reuse_composition_targets = reuse_composition_targets;
        options.reuse_upload_buffers = reuse_upload_buffers;
        options.reuse_command_lists = reuse_command_lists;
        options.batch_clipped_glyphs = batch_clipped_glyphs;
        options.reuse_prepared_geometry = reuse_prepared_geometry;
        if (checking_theme_editor) {
            verifyThemeEditor(options, reuse_layout);
            return EXIT_SUCCESS;
        }
        if (using_profiler) {
            if (checking_profiler) verifyFrameProfiler(options, reuse_layout);
            else if (product_baseline_cycles) measureProductBaseline(options, product_baseline_cycles, reuse_layout);
            else measureFrameProfiler(options, reuse_layout);
            return EXIT_SUCCESS;
        }
        if (checking_platform) {
            verifyPlatform(options, reuse_layout);
            return EXIT_SUCCESS;
        }
        if (!(checking || checking_accessibility || checking_inspector || checking_edit || checking_ime)) {
            runWindows(options, multiple, reuse_layout);
            return EXIT_SUCCESS;
        }
        auto window = createWindow(observe);
        SettingsNativeSession session(window.get());
        auto& settings = session.settings();
        auto& input = session.input();
        settings.enableLayoutReuse(reuse_layout);
        if (desktop) {
            if (checking_inspector) verifyInspector(window.get(), settings, input);
            else verifyAccessibility(window.get(), settings, input, desktop->current);
            session.close();
            return EXIT_SUCCESS;
        }
        auto renderer = native(sdk::Renderer::create(options));
        native(renderer->registerFont(1, "Segoe UI"));
        if (checking_edit || checking_ime) {
            if (checking_ime) verifyNameIme(window.get(), settings, input, *renderer, validation);
            else verifyNameEditing(settings, *renderer, validation);
            session.close();
            return EXIT_SUCCESS;
        }
        RECT client{};
        require(GetClientRect(window.get(), &client), "Read Settings client extent");
        const auto width = static_cast<std::uint32_t>(client.right);
        const auto height = static_cast<std::uint32_t>(client.bottom);
        native(renderer->attachSurface({window.get(), width, height}));
        verifyNameCharacters(settings, input);
        verify(window.get(), *renderer, settings, observe, recover);
        session.close();
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}

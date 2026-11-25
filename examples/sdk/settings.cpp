#include "settings_text.hpp"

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
    if (message == WM_KILLFOCUS || message == WM_CAPTURECHANGED) {
        auto* settings = reinterpret_cast<Settings*>(GetWindowLongPtrW(window, GWLP_USERDATA));
        if (settings && message == WM_KILLFOCUS) {
            (void) settings->input().setFocus({});
            if (GetCapture() == window) ReleaseCapture();
            InvalidateRect(window, nullptr, FALSE);
        } else if (settings) {
            (void) settings->input().dispatchPointer({PointerAction::cancel, pointer_id});
        }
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

struct SettingsWindowBinding {
    HWND window;
    ~SettingsWindowBinding() {
        if (GetCapture() == window) ReleaseCapture();
        SetWindowLongPtrW(window, GWLP_USERDATA, 0);
    }
};

std::optional<KeyCode> logicalControlKey(WPARAM key) noexcept {
    switch (key) {
    case VK_BACK: return backspace_key;
    case VK_RETURN: return enter_key;
    case VK_SPACE: return space_key;
    case VK_ESCAPE: return escape_key;
    case VK_HOME: return home_key;
    case VK_END: return end_key;
    case VK_LEFT: return left_key;
    case VK_UP: return up_key;
    case VK_RIGHT: return right_key;
    case VK_DOWN: return down_key;
    case VK_DELETE: return delete_key;
    case 'A': case 'C': case 'S': case 'V': case 'X': case 'Y': case 'Z': return static_cast<KeyCode>(key);
    default: return {};
    }
}

KeyModifiers keyModifiers() noexcept {
    auto modifiers = KeyModifiers::none;
    if (GetKeyState(VK_SHIFT) < 0) modifiers = modifiers | KeyModifiers::shift;
    if (GetKeyState(VK_CONTROL) < 0) modifiers = modifiers | KeyModifiers::control;
    if (GetKeyState(VK_MENU) < 0) modifiers = modifiers | KeyModifiers::alt;
    return modifiers;
}

struct NameCharacters {
    std::optional<TextInput::EditSession> session;
    wchar_t high_surrogate{};

    bool append(Settings& settings, wchar_t code) {
        const auto current = checked(settings.beginNameInput(), "read Settings name input session");
        if (session != current) {
            session = current;
            high_surrogate = 0;
        }
        if (!session) return false;
        if (code >= 0xd800 && code <= 0xdbff) {
            high_surrogate = code;
            return false;
        }
        const auto high = std::exchange(high_surrogate, wchar_t{});
        if (code == L'\b') return apply(settings, {TextEditAction::erase_previous});
        if (code < 32 || code == 127) return false;
        const bool low = code >= 0xdc00 && code <= 0xdfff;
        if (low && !high) return false;
        const wchar_t encoded[]{high, code};
        char bytes[4]{};
        const auto count = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, low ? encoded : encoded + 1, low ? 2 : 1,
                                               bytes, static_cast<int>(sizeof(bytes)), nullptr, nullptr);
        if (!count) return false;
        return apply(settings, {TextEditAction::replace_selection, {bytes, static_cast<std::size_t>(count)}});
    }

    bool apply(Settings& settings, TextEdit edit) const {
        auto changed = settings.editName(*session, edit);
        if (!changed && (changed.error() == ErrorCode::invalid_argument || changed.error() == ErrorCode::limit_exceeded ||
                         changed.error() == ErrorCode::stale_handle)) return false;
        return checked(std::move(changed), "edit Settings name input");
    }
};

void verifyNameCharacters(Settings& settings) {
    settings.editName("");
    NameCharacters characters;
    require(!characters.append(settings, 0xd83d) && characters.append(settings, 0xde42) &&
            settings.name() == "\xf0\x9f\x99\x82" && characters.append(settings, L'\b') && settings.name().empty(),
            "Settings host did not commit and remove a complete UTF-16 pair");
    require(!characters.append(settings, 0xd83d), "Settings host committed an incomplete UTF-16 pair");
    checked(settings.input().setFocus({}), "clear Settings host input focus");
    checked(settings.input().setFocus(settings.handle(Control::username)), "refocus Settings host input");
    require(!characters.append(settings, 0xde42) && settings.name().empty(), "Settings host reused a stale surrogate");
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

void runWindow(HWND window, sdk::Renderer& renderer, Settings& settings, std::uint32_t width, std::uint32_t height) {
    SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(&settings));
    const SettingsWindowBinding window_binding{window};
    NameCharacters name_characters;
    const NameHitTester name_hit;
    std::optional<TextInput::EditSession> selection_drag;
    settings.setNameClipboard({{}, [window] { return readClipboard(window); },
        [window](std::string_view value) { return writeClipboard(window, value); }});
    const auto initial_dpi = std::max(1u, GetDpiForWindow(window)) / 96.0;
    settings.render(std::min(340.0, width / initial_dpi));
    ShowWindow(window, SW_SHOW);
    InvalidateRect(window, nullptr, FALSE);
    auto image = makeViewport(renderer, green);
    for (MSG message{}; GetMessageW(&message, nullptr, 0, 0) > 0;) {
        const auto dpi = GetDpiForWindow(window) / 96.0;
        const auto modifiers = keyModifiers();
        bool translate = true;
        if ((message.message == WM_LBUTTONDOWN || message.message == WM_LBUTTONUP ||
             (message.message == WM_MOUSEMOVE && GetCapture() == window)) && dpi > 0) {
            const auto action = message.message == WM_LBUTTONDOWN ? PointerAction::down :
                message.message == WM_LBUTTONUP ? PointerAction::up : PointerAction::move;
            const LayoutPoint point{GET_X_LPARAM(message.lParam) / dpi, GET_Y_LPARAM(message.lParam) / dpi};
            const auto name = settings.handle(Control::username);
            const auto captor = checked(settings.input().capturedPointer(pointer_id), "read previous selection capture");
            const bool handled = settings.pointer(action, point, modifiers);
            const auto session = checked(settings.beginNameInput(), "read selection focus");
            if (action == PointerAction::down) {
                const auto captured = checked(settings.input().capturedPointer(pointer_id), "read new selection capture");
                selection_drag = handled && captured == name && settings.frame().hitTest(point) == name
                    ? session : std::nullopt;
            } else if (captor != name || session != selection_drag) {
                selection_drag.reset();
            }
            if (selection_drag) {
                const auto offset = name_hit.offsetAt(settings.nameDraw(), point, dpi);
                const auto shift = (static_cast<unsigned>(modifiers) & static_cast<unsigned>(KeyModifiers::shift)) != 0;
                const auto anchor = action == PointerAction::down && !shift ? offset : settings.nameSelection().anchor;
                checked(settings.selectName(*selection_drag, {anchor, offset}), "update Settings selection");
            }
            if (action == PointerAction::up) selection_drag.reset();
            if (handled) InvalidateRect(window, nullptr, FALSE);
            if (action == PointerAction::down &&
                checked(settings.input().capturedPointer(pointer_id), "read Settings pointer capture") &&
                GetCapture() != window) {
                SetCapture(window);
                if (GetCapture() != window)
                    checked(settings.input().dispatchPointer({PointerAction::cancel, pointer_id}), "cancel uncaptured Settings pointer");
            }
            if (action == PointerAction::up && GetCapture() == window) ReleaseCapture();
        }
        if (message.message == WM_CHAR && GetFocus() == window &&
            name_characters.append(settings, static_cast<wchar_t>(message.wParam)))
            InvalidateRect(window, nullptr, FALSE);
        if ((message.message == WM_KEYDOWN || message.message == WM_KEYUP) && GetFocus() == window) {
            const bool down = message.message == WM_KEYDOWN;
            const bool repeat = down && (message.lParam & (1LL << 30));
            if (message.wParam == VK_TAB && down && (modifiers == KeyModifiers::none || modifiers == KeyModifiers::shift)) {
                checked(settings.input().moveFocus(modifiers == KeyModifiers::shift ? FocusDirection::backward :
                    FocusDirection::forward), "move Settings focus");
                InvalidateRect(window, nullptr, FALSE);
                translate = false;
            } else if (const auto key = logicalControlKey(message.wParam)) {
                if (settings.keyEvent({down ? KeyAction::down : KeyAction::up, {*key, modifiers}, repeat})) {
                    if (down) name_characters.high_surrogate = 0;
                    InvalidateRect(window, nullptr, FALSE);
                    translate = !down;
                }
            }
        }
        if (translate) TranslateMessage(&message);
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
        settings.render(std::min(340.0, width / dpi), {}, [&](const DrawText& draw, TextSelection selection) {
            return name_hit.decoration(draw, selection, dpi);
        });
        native(renderer.presentSurface(settings.displayList(), background, display(image, width / dpi, dpi)));
    }
    native(renderer.detachSurface());
}
} // namespace

int main(int argc, char** argv) {
    try {
        bool checking = false, checking_edit = false, observe = false, warp = false, recover = false, validation = false;
        for (int index = 1; index < argc; ++index) {
            const std::string_view argument(argv[index]);
            if (argument == "--verify") checking = true;
            else if (argument == "--verify-text") checking_edit = true;
            else if (argument == "--observe") checking = observe = true;
            else if (argument == "--warp") warp = true;
            else if (argument == "--recover") recover = true;
            else if (argument == "--validation") validation = true;
            else throw std::runtime_error("Usage: gui_sdk_settings [--verify|--verify-text|--observe] [--warp] [--recover] [--validation]");
        }
        require(!checking_edit || (!checking && !recover), "Choose a single Settings verification mode");
        SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        auto window = createWindow(observe);
        sdk::Options options;
        options.adapter_class = warp ? sdk::AdapterClass::software : sdk::AdapterClass::hardware;
        options.validation = validation;
        options.enable_device_loss_testing = recover;
        auto renderer = native(sdk::Renderer::create(options));
        native(renderer->registerFont(1, "Segoe UI"));
        Settings settings;
        if (checking_edit) {
            verifyNameEditing(settings, *renderer, validation);
            settings.close();
            return EXIT_SUCCESS;
        }
        RECT client{};
        require(GetClientRect(window.get(), &client), "Read Settings client extent");
        const auto width = static_cast<std::uint32_t>(client.right);
        const auto height = static_cast<std::uint32_t>(client.bottom);
        native(renderer->attachSurface({window.get(), width, height}));
        if (checking) {
            verifyNameCharacters(settings);
            verify(window.get(), *renderer, settings, observe, recover);
        } else runWindow(window.get(), *renderer, settings, width, height);
        settings.close();
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}

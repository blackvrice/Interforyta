#pragma once

#include <graphics-ui/core/application_host.hpp>

#include <chrono>
#include <memory>
#include <string>

namespace graphics_ui::x11 {

struct Options {
    // Empty selects DISPLAY. Locale/locale modifiers are owned by the
    // application; the library never mutates process-global locale settings.
    std::string display;
    bool require_xim{};
    std::chrono::milliseconds clipboard_timeout{250};
    bool require_inline_preedit{};
};

struct WindowDesc {
    std::string title;
    std::uint16_t width{}, height{};
    std::int16_t x{}, y{};
    double dpi_scale = 1;
};

struct NativeSurface {
    // Borrowed XCB connection and XID. Xlib exclusively owns this
    // connection's event queue. Detach GPU surfaces before closeWindow.
    void* connection{};
    std::uint32_t window{};
};

struct WindowCapabilities {
    bool xim_utf8_commit{};
    // True only for a negotiated callback-style IC.
    bool inline_preedit{};
    // The profile and build-time Xlib version permit a spot request.
    // This does not guarantee that a particular IME displays a candidate window.
    bool ime_spot_request{};
};

enum class EventKind { input, resized, mapped, unmapped, exposed, focus, close_requested, destroyed };
struct WindowEvent {
    core::HostWindowHandle window;
    EventKind kind;
    bool handled{};
};

inline constexpr std::size_t clipboard_byte_limit = 64 * 1024;

// Optional Linux X11 host. The UI thread owns its Display, XICs and common
// ApplicationHost. A consumer may use the common contexts and rendering
// APIs but must not independently close/open their native-owned sessions.
class Host {
public:
    [[nodiscard]] static core::Result<std::unique_ptr<Host>> create(Options options = {});
    Host(const Host&) = delete;
    Host& operator=(const Host&) = delete;
    ~Host() noexcept;

    [[nodiscard]] core::ApplicationHost& application() noexcept;
    [[nodiscard]] core::Result<core::HostWindowHandle> openWindow(WindowDesc desc, core::HostWindowCallbacks callbacks = {});
    [[nodiscard]] core::Result<void> resizeWindow(core::HostWindowHandle window, std::uint16_t width, std::uint16_t height);
    [[nodiscard]] core::Result<void> setDpiScale(core::HostWindowHandle window, double scale);
    // Submit the current text caret baseline, in logical client coordinates,
    // outside callbacks. Resubmit after layout/DPI or native focus changes.
    // The component must be the current focus in this native window.
    [[nodiscard]] core::Result<void> setImeSpot(core::HostWindowHandle window,
        core::ComponentHandle target, core::LayoutPoint baseline);
    [[nodiscard]] core::Result<NativeSurface> nativeSurface(core::HostWindowHandle window) const noexcept;
    [[nodiscard]] core::Result<WindowCapabilities> capabilities(core::HostWindowHandle window) const noexcept;
    // Process one native event, servicing selection/IME protocol internally.
    // No unbounded wait; nullopt means no actionable window event in the interval.
    [[nodiscard]] core::Result<std::optional<WindowEvent>> dispatchNext(std::chrono::milliseconds timeout = {});
    [[nodiscard]] core::Result<void> closeWindow(core::HostWindowHandle window);
    [[nodiscard]] core::Result<void> close();

private:
    struct Impl;
    explicit Host(std::unique_ptr<Impl> impl) noexcept;
    std::unique_ptr<Impl> impl_;
};

} // namespace graphics_ui::x11

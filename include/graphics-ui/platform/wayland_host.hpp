#pragma once

#include <graphics-ui/core/application_host.hpp>

#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>

namespace graphics_ui::wayland {

struct Options {
    // 비어 있으면 WAYLAND_DISPLAY 환경 변수를 사용한다.
    std::string display;
    bool allow_headless_fallback{false};
};

struct WindowDesc {
    std::string title;
    std::uint16_t width{800}, height{600};
    double dpi_scale{1.0};
};

struct NativeSurface {
    // 빌려온 wl_display* 및 wl_surface* 핸들이다. Host가 수명을 소유하므로 closeWindow 전에 GPU Surface를 분리해야 한다.
    void* display{};
    void* surface{};
};

struct WindowCapabilities {
    bool wl_compositor{};
    bool wl_seat_pointer{};
    bool wl_seat_keyboard{};
    bool wl_data_device_clipboard{};
    bool wl_output_scale{};
    bool xdg_wm_base{};
};

enum class EventKind { input, resized, focus, close_requested, destroyed };
struct WindowEvent {
    core::HostWindowHandle window;
    EventKind kind;
    bool handled{};
};

// P33-02: 선택형 Linux Wayland ApplicationHost다.
// 실제 libwayland-client 프로토콜(wl_display/wl_registry/wl_compositor/wl_seat/wl_pointer/wl_keyboard/wl_data_device)을
// core::ApplicationHost와 연결한다.
class Host {
public:
    [[nodiscard]] static core::Result<std::unique_ptr<Host>> create(Options options = {});
    Host(const Host&) = delete;
    Host& operator=(const Host&) = delete;
    ~Host() noexcept;

    [[nodiscard]] core::ApplicationHost& application() noexcept;
    [[nodiscard]] core::Result<core::HostWindowHandle> openWindow(
        WindowDesc desc, core::HostWindowCallbacks callbacks = {});
    [[nodiscard]] core::Result<void> resizeWindow(
        core::HostWindowHandle window, std::uint16_t width, std::uint16_t height);
    [[nodiscard]] core::Result<void> setDpiScale(core::HostWindowHandle window, double scale);
    [[nodiscard]] core::Result<NativeSurface> nativeSurface(core::HostWindowHandle window) const noexcept;
    [[nodiscard]] core::Result<WindowCapabilities> capabilities(core::HostWindowHandle window) const noexcept;
    [[nodiscard]] core::Result<std::optional<WindowEvent>> dispatchNext(std::chrono::milliseconds timeout = {});
    [[nodiscard]] core::Result<void> closeWindow(core::HostWindowHandle window);
    [[nodiscard]] core::Result<void> close();

private:
    struct Impl;
    explicit Host(std::unique_ptr<Impl> impl) noexcept;
    std::unique_ptr<Impl> impl_;
};

} // namespace graphics_ui::wayland

#pragma once

#include <graphics-ui/core/application_host.hpp>
#include <graphics-ui/core/semantic_tree.hpp>

#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>

namespace graphics_ui::appkit {

struct Options {
    bool activate_application{false}; // 테스트/백그라운드 실행에서는 false 유지
};

struct WindowDesc {
    std::string title;
    std::uint16_t width{800}, height{600};
    std::int16_t x{100}, y{100};
    bool initially_visible{false};
    bool resizable{true};
};

struct NativeSurface {
    // 빌려온 CAMetalLayer* 및 NSWindow* 핸들이다. Host가 수명을 소유하므로 closeWindow 전에 GPU Surface를 분리해야 한다.
    void* metal_layer{};
    void* ns_window{};
};

struct WindowCapabilities {
    bool metal_layer_backed{};
    bool retina_dpi_aware{};
    bool nstextinputclient_ime{};
    bool nsaccessibility_semantic_bridge{};
    bool os_drag_and_drop{};
};

enum class EventKind { input, ime_composition, resized, dpi_changed, focus, close_requested, destroyed };
struct WindowEvent {
    core::HostWindowHandle window;
    EventKind kind;
    bool handled{};
};

// P33-03: 실제 macOS AppKit ApplicationHost다.
// NSApplication, NSWindow, CAMetalLayer 기반 NSView, NSTextInputClient(한글/IME 조합 및 후보창 위치),
// NSDraggingDestination, NSAccessibility <-> core::SemanticTree 연동을 메인 스레드 계약하에 제공한다.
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
    [[nodiscard]] core::Result<void> setImeCaretRect(
        core::HostWindowHandle window, core::LayoutRect logical_caret_rect);
    [[nodiscard]] core::Result<void> attachSemanticTree(
        core::HostWindowHandle window, const core::SemanticTree* semantic_tree);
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

} // namespace graphics_ui::appkit

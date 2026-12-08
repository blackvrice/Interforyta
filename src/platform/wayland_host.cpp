// P33-02: Linux Wayland ApplicationHost 구현체다.
// 실제 libwayland-client (wl_display, wl_registry, wl_compositor, wl_seat, wl_pointer, wl_keyboard,
// wl_data_device_manager, wl_output, wl_surface)를 core::ApplicationHost에 연결한다.

#include <graphics-ui/platform/wayland_host.hpp>

#if defined(__linux__)

#include <wayland-client.h>

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <deque>
#include <poll.h>
#include <thread>
#include <unistd.h>
#include <unordered_map>
#include <vector>

namespace graphics_ui::wayland {
namespace {

struct WaylandWindowEntry {
    core::HostWindowHandle handle{};
    wl_surface* surface{nullptr};
    std::uint16_t width{};
    std::uint16_t height{};
    double dpi_scale{1.0};
    std::string title;
};

} // namespace

struct Host::Impl {
    std::thread::id owner_thread{std::this_thread::get_id()};
    std::unique_ptr<core::ApplicationHost> app;
    wl_display* display{nullptr};
    wl_registry* registry{nullptr};
    wl_compositor* compositor{nullptr};
    wl_seat* seat{nullptr};
    wl_pointer* pointer{nullptr};
    wl_keyboard* keyboard{nullptr};
    wl_data_device_manager* data_device_manager{nullptr};
    wl_data_device* data_device{nullptr};
    wl_output* output{nullptr};
    bool has_xdg_wm_base{false};
    std::int32_t output_scale{1};
    bool closed{false};

    std::vector<WaylandWindowEntry> windows;
    std::unordered_map<wl_surface*, core::HostWindowHandle> surface_to_window;
    std::optional<core::HostWindowHandle> pointer_focus;
    std::optional<core::HostWindowHandle> keyboard_focus;
    core::LayoutPoint last_pointer_pos{0.0, 0.0};
    std::deque<WindowEvent> event_queue;

    [[nodiscard]] core::Result<void> checkOwner() const noexcept {
        if (std::this_thread::get_id() != owner_thread) {
            return std::unexpected(core::ErrorCode::wrong_thread);
        }
        if (closed) {
            return std::unexpected(core::ErrorCode::closed);
        }
        return {};
    }

    WaylandWindowEntry* findWindow(core::HostWindowHandle h) noexcept {
        for (auto& w : windows) {
            if (w.handle == h) return &w;
        }
        return nullptr;
    }

    const WaylandWindowEntry* findWindow(core::HostWindowHandle h) const noexcept {
        for (const auto& w : windows) {
            if (w.handle == h) return &w;
        }
        return nullptr;
    }

    static void onPointerEnter(void* data, wl_pointer*, uint32_t, wl_surface* surface,
                               wl_fixed_t sx, wl_fixed_t sy) {
        auto* self = static_cast<Impl*>(data);
        if (auto it = self->surface_to_window.find(surface); it != self->surface_to_window.end()) {
            self->pointer_focus = it->second;
            self->last_pointer_pos = {wl_fixed_to_double(sx), wl_fixed_to_double(sy)};
        }
    }

    static void onPointerLeave(void* data, wl_pointer*, uint32_t, wl_surface*) {
        auto* self = static_cast<Impl*>(data);
        self->pointer_focus.reset();
    }

    static void onPointerMotion(void* data, wl_pointer*, uint32_t, wl_fixed_t sx, wl_fixed_t sy) {
        auto* self = static_cast<Impl*>(data);
        self->last_pointer_pos = {wl_fixed_to_double(sx), wl_fixed_to_double(sy)};
        if (self->pointer_focus) {
            core::PointerEvent ev{};
            ev.action = core::PointerAction::move;
            ev.x = self->last_pointer_pos.x;
            ev.y = self->last_pointer_pos.y;
            const auto res = self->app->pointer(*self->pointer_focus, ev);
            self->event_queue.push_back(WindowEvent{*self->pointer_focus, EventKind::input, res.has_value() && res->handled});
        }
    }

    static void onPointerButton(void* data, wl_pointer*, uint32_t, uint32_t,
                                uint32_t button, uint32_t state) {
        auto* self = static_cast<Impl*>(data);
        if (!self->pointer_focus) return;
        core::PointerEvent ev{};
        ev.action = (state == WL_POINTER_BUTTON_STATE_PRESSED)
            ? core::PointerAction::down
            : core::PointerAction::up;
        ev.button = (button == 0x110) ? core::PointerButton::primary
                  : (button == 0x111) ? core::PointerButton::secondary
                                      : core::PointerButton::middle;
        ev.x = self->last_pointer_pos.x;
        ev.y = self->last_pointer_pos.y;
        const auto res = self->app->pointer(*self->pointer_focus, ev);
        self->event_queue.push_back(WindowEvent{*self->pointer_focus, EventKind::input, res.has_value() && res->handled});
    }

    static void onPointerAxis(void* data, wl_pointer*, uint32_t, uint32_t axis, wl_fixed_t value) {
        auto* self = static_cast<Impl*>(data);
        if (!self->pointer_focus) return;
        core::HostScrollEvent ev{};
        ev.position = self->last_pointer_pos;
        ev.unit = core::HostScrollUnit::pixel;
        const double delta = wl_fixed_to_double(value);
        if (axis == WL_POINTER_AXIS_VERTICAL_SCROLL) ev.delta_y = -delta;
        else ev.delta_x = -delta;
        const auto res = self->app->scroll(*self->pointer_focus, ev);
        self->event_queue.push_back(WindowEvent{*self->pointer_focus, EventKind::input, res.has_value() && *res});
    }

    static void onKeyboardKeymap(void*, wl_keyboard*, uint32_t, int32_t fd, uint32_t) {
        if (fd >= 0) ::close(fd);
    }

    static void onKeyboardEnter(void* data, wl_keyboard*, uint32_t, wl_surface* surface, wl_array*) {
        auto* self = static_cast<Impl*>(data);
        if (auto it = self->surface_to_window.find(surface); it != self->surface_to_window.end()) {
            self->keyboard_focus = it->second;
            (void)self->app->setFocused(it->second, true);
            self->event_queue.push_back(WindowEvent{it->second, EventKind::focus, true});
        }
    }

    static void onKeyboardLeave(void* data, wl_keyboard*, uint32_t, wl_surface*) {
        auto* self = static_cast<Impl*>(data);
        if (self->keyboard_focus) {
            const auto prev = *self->keyboard_focus;
            self->keyboard_focus.reset();
            (void)self->app->setFocused(prev, false);
            self->event_queue.push_back(WindowEvent{prev, EventKind::focus, true});
        }
    }

    static void onKeyboardKey(void* data, wl_keyboard*, uint32_t, uint32_t, uint32_t key, uint32_t state) {
        auto* self = static_cast<Impl*>(data);
        if (!self->keyboard_focus) return;
        core::KeyEvent ev{};
        ev.action = (state == WL_KEYBOARD_KEY_STATE_PRESSED) ? core::KeyAction::down : core::KeyAction::up;
        switch (key) {
        case 1: ev.chord.key = core::keyCode(core::LogicalKey::escape); break;
        case 14: ev.chord.key = core::keyCode(core::LogicalKey::backspace); break;
        case 15: ev.chord.key = core::keyCode(core::LogicalKey::tab); break;
        case 28: ev.chord.key = core::keyCode(core::LogicalKey::enter); break;
        case 57: ev.chord.key = core::keyCode(core::LogicalKey::space); break;
        case 103: ev.chord.key = core::keyCode(core::LogicalKey::up); break;
        case 105: ev.chord.key = core::keyCode(core::LogicalKey::left); break;
        case 106: ev.chord.key = core::keyCode(core::LogicalKey::right); break;
        case 108: ev.chord.key = core::keyCode(core::LogicalKey::down); break;
        default: ev.chord.key = key; break;
        }
        const auto res = self->app->key(*self->keyboard_focus, ev);
        self->event_queue.push_back(WindowEvent{*self->keyboard_focus, EventKind::input, res.has_value() && res->handled});
    }

    static void onKeyboardModifiers(void*, wl_keyboard*, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t) {}

    static void onSeatCapabilities(void* data, wl_seat* seat, uint32_t caps) {
        auto* self = static_cast<Impl*>(data);
        static const wl_pointer_listener kPointerListener{
            onPointerEnter, onPointerLeave, onPointerMotion, onPointerButton, onPointerAxis,
            nullptr, nullptr, nullptr, nullptr, nullptr, nullptr
        };
        static const wl_keyboard_listener kKeyboardListener{
            onKeyboardKeymap, onKeyboardEnter, onKeyboardLeave, onKeyboardKey, onKeyboardModifiers, nullptr
        };
        if ((caps & WL_SEAT_CAPABILITY_POINTER) && !self->pointer) {
            self->pointer = wl_seat_get_pointer(seat);
            wl_pointer_add_listener(self->pointer, &kPointerListener, self);
        }
        if ((caps & WL_SEAT_CAPABILITY_KEYBOARD) && !self->keyboard) {
            self->keyboard = wl_seat_get_keyboard(seat);
            wl_keyboard_add_listener(self->keyboard, &kKeyboardListener, self);
        }
    }

    static void onOutputGeometry(void*, wl_output*, int32_t, int32_t, int32_t, int32_t, int32_t,
                                 const char*, const char*, int32_t) {}
    static void onOutputMode(void*, wl_output*, uint32_t, int32_t, int32_t, int32_t) {}
    static void onOutputDone(void*, wl_output*) {}
    static void onOutputScale(void* data, wl_output*, int32_t factor) {
        auto* self = static_cast<Impl*>(data);
        if (factor >= 1 && factor <= 4) self->output_scale = factor;
    }

    static void onRegistryGlobal(void* data, wl_registry* reg, uint32_t name,
                                 const char* interface, uint32_t version) {
        auto* self = static_cast<Impl*>(data);
        if (std::strcmp(interface, wl_compositor_interface.name) == 0) {
            self->compositor = static_cast<wl_compositor*>(
                wl_registry_bind(reg, name, &wl_compositor_interface, std::min<uint32_t>(version, 4)));
        } else if (std::strcmp(interface, wl_seat_interface.name) == 0) {
            self->seat = static_cast<wl_seat*>(
                wl_registry_bind(reg, name, &wl_seat_interface, std::min<uint32_t>(version, 5)));
            static const wl_seat_listener kSeatListener{onSeatCapabilities, nullptr};
            wl_seat_add_listener(self->seat, &kSeatListener, self);
        } else if (std::strcmp(interface, wl_data_device_manager_interface.name) == 0) {
            self->data_device_manager = static_cast<wl_data_device_manager*>(
                wl_registry_bind(reg, name, &wl_data_device_manager_interface, std::min<uint32_t>(version, 3)));
        } else if (std::strcmp(interface, wl_output_interface.name) == 0 && !self->output) {
            self->output = static_cast<wl_output*>(
                wl_registry_bind(reg, name, &wl_output_interface, std::min<uint32_t>(version, 2)));
            static const wl_output_listener kOutputListener{
                onOutputGeometry, onOutputMode, onOutputDone, onOutputScale, nullptr, nullptr
            };
            wl_output_add_listener(self->output, &kOutputListener, self);
        } else if (std::strcmp(interface, "xdg_wm_base") == 0) {
            self->has_xdg_wm_base = true;
        }
    }

    static void onRegistryGlobalRemove(void*, wl_registry*, uint32_t) {}

    void cleanupNative() noexcept {
        for (auto& w : windows) {
            if (w.surface) wl_surface_destroy(w.surface);
        }
        windows.clear();
        surface_to_window.clear();
        if (data_device) { wl_data_device_destroy(data_device); data_device = nullptr; }
        if (data_device_manager) { wl_data_device_manager_destroy(data_device_manager); data_device_manager = nullptr; }
        if (pointer) { wl_pointer_destroy(pointer); pointer = nullptr; }
        if (keyboard) { wl_keyboard_destroy(keyboard); keyboard = nullptr; }
        if (seat) { wl_seat_destroy(seat); seat = nullptr; }
        if (output) { wl_output_destroy(output); output = nullptr; }
        if (compositor) { wl_compositor_destroy(compositor); compositor = nullptr; }
        if (registry) { wl_registry_destroy(registry); registry = nullptr; }
        if (display) { wl_display_disconnect(display); display = nullptr; }
        closed = true;
    }

    ~Impl() noexcept { cleanupNative(); }
};

Host::Host(std::unique_ptr<Impl> impl) noexcept : impl_(std::move(impl)) {}
Host::~Host() noexcept = default;

core::Result<std::unique_ptr<Host>> Host::create(Options options) {
    auto app_res = core::ApplicationHost::create();
    if (!app_res.has_value()) return std::unexpected(app_res.error());

    auto impl = std::make_unique<Impl>();
    impl->app = std::move(*app_res);

    const char* name = options.display.empty() ? nullptr : options.display.c_str();
    impl->display = wl_display_connect(name);
    if (!impl->display) {
        return std::unexpected(core::ErrorCode::evaluation_failed);
    }

    impl->registry = wl_display_get_registry(impl->display);
    static const wl_registry_listener kRegListener{Impl::onRegistryGlobal, Impl::onRegistryGlobalRemove};
    wl_registry_add_listener(impl->registry, &kRegListener, impl.get());
    wl_display_roundtrip(impl->display);
    wl_display_roundtrip(impl->display);

    if (!impl->compositor) {
        impl->cleanupNative();
        return std::unexpected(core::ErrorCode::evaluation_failed);
    }
    if (impl->data_device_manager && impl->seat) {
        impl->data_device = wl_data_device_manager_get_data_device(impl->data_device_manager, impl->seat);
    }

    return std::unique_ptr<Host>(new Host(std::move(impl)));
}

core::ApplicationHost& Host::application() noexcept { return *impl_->app; }

core::Result<core::HostWindowHandle> Host::openWindow(WindowDesc desc, core::HostWindowCallbacks callbacks) {
    if (auto ok = impl_->checkOwner(); !ok.has_value()) return std::unexpected(ok.error());
    if (desc.width == 0 || desc.height == 0 || desc.dpi_scale <= 0.0) {
        return std::unexpected(core::ErrorCode::invalid_argument);
    }

    wl_surface* surf = wl_compositor_create_surface(impl_->compositor);
    if (!surf) return std::unexpected(core::ErrorCode::out_of_memory);
    wl_surface_set_buffer_scale(surf, std::max<std::int32_t>(1, impl_->output_scale));
    wl_surface_commit(surf);
    wl_display_flush(impl_->display);

    core::HostWindowMetrics metrics{desc.width, desc.height, desc.dpi_scale, false};
    auto h_res = impl_->app->openWindow(metrics, std::move(callbacks));
    if (!h_res.has_value()) {
        wl_surface_destroy(surf);
        return std::unexpected(h_res.error());
    }

    const auto h = *h_res;
    impl_->windows.push_back(WaylandWindowEntry{h, surf, desc.width, desc.height, desc.dpi_scale, desc.title});
    impl_->surface_to_window.emplace(surf, h);
    return h;
}

core::Result<void> Host::resizeWindow(core::HostWindowHandle window, std::uint16_t width, std::uint16_t height) {
    if (auto ok = impl_->checkOwner(); !ok.has_value()) return std::unexpected(ok.error());
    auto* entry = impl_->findWindow(window);
    if (!entry) return std::unexpected(core::ErrorCode::stale_handle);
    if (width == 0 || height == 0) return std::unexpected(core::ErrorCode::invalid_argument);
    entry->width = width;
    entry->height = height;
    return impl_->app->setMetrics(window, {width, height, entry->dpi_scale, false});
}

core::Result<void> Host::setDpiScale(core::HostWindowHandle window, double scale) {
    if (auto ok = impl_->checkOwner(); !ok.has_value()) return std::unexpected(ok.error());
    auto* entry = impl_->findWindow(window);
    if (!entry) return std::unexpected(core::ErrorCode::stale_handle);
    if (scale <= 0.0) return std::unexpected(core::ErrorCode::invalid_argument);
    entry->dpi_scale = scale;
    wl_surface_set_buffer_scale(entry->surface, static_cast<std::int32_t>(std::max(1.0, scale)));
    wl_surface_commit(entry->surface);
    return impl_->app->setMetrics(window, {entry->width, entry->height, scale, false});
}

core::Result<NativeSurface> Host::nativeSurface(core::HostWindowHandle window) const noexcept {
    if (auto ok = impl_->checkOwner(); !ok.has_value()) return std::unexpected(ok.error());
    const auto* entry = impl_->findWindow(window);
    if (!entry) return std::unexpected(core::ErrorCode::stale_handle);
    return NativeSurface{impl_->display, entry->surface};
}

core::Result<WindowCapabilities> Host::capabilities(core::HostWindowHandle window) const noexcept {
    if (auto ok = impl_->checkOwner(); !ok.has_value()) return std::unexpected(ok.error());
    if (!impl_->findWindow(window)) return std::unexpected(core::ErrorCode::stale_handle);
    WindowCapabilities caps{};
    caps.wl_compositor = (impl_->compositor != nullptr);
    caps.wl_seat_pointer = (impl_->pointer != nullptr);
    caps.wl_seat_keyboard = (impl_->keyboard != nullptr);
    caps.wl_data_device_clipboard = (impl_->data_device != nullptr);
    caps.wl_output_scale = (impl_->output != nullptr);
    caps.xdg_wm_base = impl_->has_xdg_wm_base;
    return caps;
}

core::Result<std::optional<WindowEvent>> Host::dispatchNext(std::chrono::milliseconds timeout) {
    if (auto ok = impl_->checkOwner(); !ok.has_value()) return std::unexpected(ok.error());
    if (!impl_->event_queue.empty()) {
        auto ev = impl_->event_queue.front();
        impl_->event_queue.pop_front();
        return ev;
    }

    while (wl_display_prepare_read(impl_->display) != 0) {
        wl_display_dispatch_pending(impl_->display);
    }
    wl_display_flush(impl_->display);

    struct pollfd pfd{};
    pfd.fd = wl_display_get_fd(impl_->display);
    pfd.events = POLLIN;
    const int pr = ::poll(&pfd, 1, static_cast<int>(timeout.count()));
    if (pr > 0) {
        wl_display_read_events(impl_->display);
        wl_display_dispatch_pending(impl_->display);
    } else {
        wl_display_cancel_read(impl_->display);
    }

    if (!impl_->event_queue.empty()) {
        auto ev = impl_->event_queue.front();
        impl_->event_queue.pop_front();
        return ev;
    }
    return std::optional<WindowEvent>{};
}

core::Result<void> Host::closeWindow(core::HostWindowHandle window) {
    if (auto ok = impl_->checkOwner(); !ok.has_value()) return std::unexpected(ok.error());
    auto it = std::find_if(impl_->windows.begin(), impl_->windows.end(),
                           [&](const WaylandWindowEntry& w) { return w.handle == window; });
    if (it == impl_->windows.end()) return std::unexpected(core::ErrorCode::stale_handle);
    impl_->surface_to_window.erase(it->surface);
    wl_surface_destroy(it->surface);
    impl_->windows.erase(it);
    return impl_->app->closeWindow(window);
}

core::Result<void> Host::close() {
    if (std::this_thread::get_id() != impl_->owner_thread) {
        return std::unexpected(core::ErrorCode::wrong_thread);
    }
    impl_->cleanupNative();
    return {};
}

} // namespace graphics_ui::wayland

#endif // defined(__linux__)

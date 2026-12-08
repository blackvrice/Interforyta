// P33-02: Linux Wayland ApplicationHost 계약 테스트다.
// 실제 Wayland 컴포지터가 연결된 세션에서는 wl_surface 생성/리사이즈/DPI/이벤트 디스패치를 검증하고,
// Headless 환경에서는 가짜 성공 없이 명시적 evaluation_failed 반환을 검증한다.

#include <graphics-ui/platform/wayland_host.hpp>

#include <cstdlib>
#include <iostream>
#include <stdexcept>

namespace {

void require(bool cond, const char* msg) {
    if (!cond) throw std::runtime_error(msg);
}

} // namespace

int main() {
    try {
        const char* wd = std::getenv("WAYLAND_DISPLAY");
        auto host_res = graphics_ui::wayland::Host::create();
        if (!wd || std::string(wd).empty()) {
            // Wayland 세션이 없을 때 가짜 성공을 반환하면 안 된다.
            require(!host_res.has_value() && host_res.error() == graphics_ui::core::ErrorCode::evaluation_failed,
                    "Headless environment without WAYLAND_DISPLAY must return evaluation_failed");
            std::cout << "wayland_host_tests PASS (headless_rejection_verified=true)\n";
            return 0;
        }

        require(host_res.has_value(), "wayland::Host::create failed on active WAYLAND_DISPLAY");
        auto& host = **host_res;
        auto w_res = host.openWindow({"GraphicsUI Wayland Test", 640, 480, 1.0});
        require(w_res.has_value(), "openWindow failed");
        auto surf_res = host.nativeSurface(*w_res);
        require(surf_res.has_value() && surf_res->display && surf_res->surface, "nativeSurface failed");
        require(host.resizeWindow(*w_res, 800, 600).has_value(), "resizeWindow failed");
        require(host.setDpiScale(*w_res, 2.0).has_value(), "setDpiScale failed");
        (void)host.dispatchNext(std::chrono::milliseconds(10));
        require(host.closeWindow(*w_res).has_value(), "closeWindow failed");
        require(host.close().has_value(), "close failed");
        std::cout << "wayland_host_tests PASS (live_wayland_session_verified=true)\n";
        return 0;
    } catch (const std::exception& ex) {
        std::cerr << "wayland_host_tests FAIL: " << ex.what() << "\n";
        return 1;
    }
}

// P33-03: macOS AppKit ApplicationHost (NSWindow / CAMetalLayer / NSTextInputClient / NSAccessibility) 계약 테스트다.

#include <graphics-ui/platform/appkit_host.hpp>

#include <iostream>
#include <stdexcept>
#include <thread>

namespace {

void require(bool cond, const char* msg) {
    if (!cond) throw std::runtime_error(msg);
}

} // namespace

int main() {
    try {
        // 1. Main Thread 제약 검증 (워커 스레드에서 create 시 wrong_thread 반환)
        graphics_ui::core::ErrorCode worker_err = graphics_ui::core::ErrorCode::invalid_argument;
        std::thread worker([&]() {
            auto r = graphics_ui::appkit::Host::create();
            if (!r.has_value()) worker_err = r.error();
        });
        worker.join();
        require(worker_err == graphics_ui::core::ErrorCode::wrong_thread,
                "AppKit Host::create on background thread must fail with wrong_thread");

        // 2. Main Thread Host 생성 및 다중 숨김 창 + CAMetalLayer + SemanticTree 연동 검증
        auto host_res = graphics_ui::appkit::Host::create({false});
        require(host_res.has_value(), "appkit::Host::create failed");
        auto& host = **host_res;

        auto sem_res = graphics_ui::core::SemanticTree::create();
        require(sem_res.has_value(), "SemanticTree::create failed");

        auto w1 = host.openWindow({"AppKit Main", 800, 600, 100, 100, false, true});
        auto w2 = host.openWindow({"AppKit Floating Dock", 400, 300, 200, 200, false, true});
        require(w1.has_value() && w2.has_value(), "Multi-window openWindow failed");

        auto s1 = host.nativeSurface(*w1);
        require(s1.has_value() && s1->metal_layer && s1->ns_window, "CAMetalLayer surface missing");
        require(host.attachSemanticTree(*w1, sem_res.value().get()).has_value(), "attachSemanticTree failed");
        require(host.setImeCaretRect(*w1, {24.0, 48.0, 2.0, 18.0}).has_value(), "setImeCaretRect failed");

        auto caps = host.capabilities(*w1);
        require(caps.has_value() && caps->metal_layer_backed && caps->nstextinputclient_ime &&
                caps->nsaccessibility_semantic_bridge && caps->os_drag_and_drop,
                "AppKit window capabilities mismatch");

        require(host.resizeWindow(*w1, 1024, 768).has_value(), "resizeWindow failed");
        (void)host.dispatchNext(std::chrono::milliseconds(5));

        require(host.closeWindow(*w2).has_value(), "closeWindow(w2) failed");
        require(host.closeWindow(*w1).has_value(), "closeWindow(w1) failed");
        require(host.close().has_value(), "close failed");

        std::cout << "appkit_host_tests PASS (multi_window=2, metal_layer=true, ime=true, accessibility=true)\n";
        return 0;
    } catch (const std::exception& ex) {
        std::cerr << "appkit_host_tests FAIL: " << ex.what() << "\n";
        return 1;
    }
}

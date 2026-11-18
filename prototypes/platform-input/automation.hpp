#pragma once

#include "input.hpp"
#include <windows.h>
#include <ole2.h>
#include <UIAutomation.h>
#include <atomic>
#include <memory>

namespace graphics_ui::platform_input {

struct AutomationView {
    HWND window{};
    bool offscreen{};
    std::vector<Semantic> elements;
};
struct Automation {
    std::atomic<std::shared_ptr<const AutomationView>> current;
};

void publish(const std::shared_ptr<Automation>& bridge, HWND hwnd, const Input& model);
HRESULT automation_root(const std::shared_ptr<Automation>& bridge, IRawElementProviderSimple** out) noexcept;

} // namespace graphics_ui::platform_input

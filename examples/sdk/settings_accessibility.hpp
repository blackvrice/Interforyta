#pragma once

#include "settings_text.hpp"

#include <UIAutomation.h>

namespace graphics_ui::example::win32 {

inline constexpr UINT accessibility_action_message = WM_APP + 0x31;
inline constexpr UINT accessibility_events_message = WM_APP + 0x32;

struct AccessibilityState;

class SettingsAccessibility {
public:
    explicit SettingsAccessibility(HWND window);
    ~SettingsAccessibility();
    SettingsAccessibility(const SettingsAccessibility&) = delete;
    SettingsAccessibility& operator=(const SettingsAccessibility&) = delete;

    void refresh(const Settings& settings, double scale);
    void announce() noexcept;
    LRESULT getObject(WPARAM key, LPARAM object) noexcept;
    HRESULT dispatch(WPARAM id, const std::function<HRESULT(ComponentHandle, SemanticAction, const SemanticValue&)>& act);

private:
    std::shared_ptr<AccessibilityState> state_;
    Microsoft::WRL::ComPtr<IRawElementProviderSimple> root_;
};

} // namespace graphics_ui::example::win32

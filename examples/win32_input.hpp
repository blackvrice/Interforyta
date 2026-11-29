#pragma once

#include <graphics-ui/core/application_host.hpp>

#include <windows.h>

namespace graphics_ui::example::win32 {

using core::LogicalKey;
using core::KeyModifiers;

inline std::optional<LogicalKey> win32LogicalKey(WPARAM key) noexcept {
    // Only canonical key IDs are forwarded. OEM virtual key values are not
    // portable logical IDs, and text comes through WM_CHAR/IME separately.
    if ((key >= 'A' && key <= 'Z') || (key >= '0' && key <= '9') || (key >= VK_F1 && key <= VK_F24))
        return static_cast<LogicalKey>(key);
    switch (key) {
    case VK_BACK: return LogicalKey::backspace;
    case VK_TAB: return LogicalKey::tab;
    case VK_RETURN: return LogicalKey::enter;
    case VK_SHIFT: case VK_LSHIFT: case VK_RSHIFT: return LogicalKey::shift;
    case VK_CONTROL: case VK_LCONTROL: case VK_RCONTROL: return LogicalKey::control;
    case VK_MENU: case VK_LMENU: case VK_RMENU: return LogicalKey::alt;
    case VK_LWIN: case VK_RWIN: return LogicalKey::meta;
    case VK_ESCAPE: return LogicalKey::escape;
    case VK_SPACE: return LogicalKey::space;
    case VK_PRIOR: return LogicalKey::page_up;
    case VK_NEXT: return LogicalKey::page_down;
    case VK_HOME: return LogicalKey::home;
    case VK_END: return LogicalKey::end;
    case VK_LEFT: return LogicalKey::left;
    case VK_RIGHT: return LogicalKey::right;
    case VK_UP: return LogicalKey::up;
    case VK_DOWN: return LogicalKey::down;
    case VK_INSERT: return LogicalKey::insert;
    case VK_DELETE: return LogicalKey::delete_key;
    case VK_OEM_MINUS: return LogicalKey::minus;
    case VK_OEM_PLUS: return LogicalKey::equal;
    case VK_OEM_4: return LogicalKey::left_bracket;
    case VK_OEM_6: return LogicalKey::right_bracket;
    case VK_OEM_5: return LogicalKey::backslash;
    case VK_OEM_1: return LogicalKey::semicolon;
    case VK_OEM_7: return LogicalKey::apostrophe;
    case VK_OEM_3: return LogicalKey::grave;
    case VK_OEM_COMMA: return LogicalKey::comma;
    case VK_OEM_PERIOD: return LogicalKey::period;
    case VK_OEM_2: return LogicalKey::slash;
    default: return {};
    }
}

inline KeyModifiers nativeKeyModifiers() noexcept {
    auto modifiers = KeyModifiers::none;
    if (GetKeyState(VK_SHIFT) < 0) modifiers = modifiers | KeyModifiers::shift;
    if (GetKeyState(VK_CONTROL) < 0) modifiers = modifiers | KeyModifiers::control;
    if (GetKeyState(VK_MENU) < 0) modifiers = modifiers | KeyModifiers::alt;
    if (GetKeyState(VK_LWIN) < 0 || GetKeyState(VK_RWIN) < 0) modifiers = modifiers | KeyModifiers::meta;
    return modifiers;
}

} // namespace graphics_ui::example::win32

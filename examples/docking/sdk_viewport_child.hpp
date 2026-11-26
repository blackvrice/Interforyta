#pragma once

#include "win32_host.hpp"

namespace graphics_ui::example::docking::win32 {

// The child and both parents belong to the same Per-Monitor-V2 UI thread.
// Hide before moving so the previous surface cannot flash in a new pane.
inline void moveViewportChild(HWND child, HWND parent) {
    ShowWindow(child, SW_HIDE);
    if (GetParent(child) != parent) {
        const auto previous = SetParent(child, parent);
        require(previous && GetParent(child) == parent, "Reparent the GPU viewport child");
    }
}

} // namespace graphics_ui::example::docking::win32

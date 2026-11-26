#pragma once

#include "workspace.hpp"

#include <windows.h>

namespace graphics_ui::example::docking {

inline constexpr UINT refresh_content = WM_APP + 2;

struct NativePane {
    HWND parent;
    LayoutRect area;
    UINT dpi;
};

struct Content {
    virtual ~Content() = default;
    virtual void paint(DockPaneId pane, LayoutRect area, HDC dc, UINT dpi) const = 0;
    virtual bool press(DockPaneId pane, LayoutRect area, LayoutPoint point, bool shift) = 0;
    virtual void motion(LayoutPoint point) = 0;
    virtual void release(LayoutPoint point) = 0;
    virtual void cancel() = 0;
    virtual void wheel(DockPaneId pane, LayoutRect area, LayoutPoint point, int delta, bool zoom, bool vertical) = 0;
    virtual void key(DockPaneId pane, WPARAM key) = 0;
    virtual DockPaneId nativePane() const noexcept { return 0; }
    virtual void refreshNativePane(HWND, std::optional<NativePane>) {}
    virtual void releaseNativePane(HWND) noexcept {}
};

} // namespace graphics_ui::example::docking

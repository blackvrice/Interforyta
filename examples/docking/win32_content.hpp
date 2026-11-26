#pragma once

#include "workspace.hpp"

#include <windows.h>

namespace graphics_ui::example::docking {

struct Content {
    virtual ~Content() = default;
    virtual void paint(DockPaneId pane, LayoutRect area, HDC dc, UINT dpi) const = 0;
    virtual bool press(DockPaneId pane, LayoutRect area, LayoutPoint point, bool shift) = 0;
    virtual void motion(LayoutPoint point) = 0;
    virtual void release(LayoutPoint point) = 0;
    virtual void cancel() = 0;
    virtual void wheel(DockPaneId pane, LayoutRect area, LayoutPoint point, int delta, bool zoom, bool vertical) = 0;
    virtual void key(DockPaneId pane, WPARAM key) = 0;
};

} // namespace graphics_ui::example::docking

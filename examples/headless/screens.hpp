#pragma once

#include <graphics-ui/core/render.hpp>

#include <functional>
#include <stdexcept>
#include <string_view>

namespace graphics_ui::example {

using ScreenCapture = std::function<void(std::string_view, const core::LayoutFrame&, const core::DisplayList&)>;

void settingsFixture(const ScreenCapture& capture);
void dashboardFixture(bool modified, const ScreenCapture& capture);
void editorFixture(const ScreenCapture& capture);

inline void runScreen(std::string_view name, const ScreenCapture& capture) {
    if (name == "settings") settingsFixture(capture);
    else if (name == "dashboard" || name == "m1") dashboardFixture(name == "m1", capture);
    else if (name == "editor") editorFixture(capture);
    else throw std::invalid_argument("Expected settings, dashboard, editor or m1");
}

} // namespace graphics_ui::example

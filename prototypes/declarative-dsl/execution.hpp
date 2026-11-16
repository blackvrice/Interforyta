#pragma once
#include "app.hpp"
#ifdef GUI_DSL_AOT
#include "generated_renderers.hpp"
#else
#include "interpreted.hpp"
#endif
namespace graphics_ui::declarative_dsl::selected {
#ifdef GUI_DSL_AOT
inline constexpr bool compiled = true;
inline constexpr const char* mode = "cpp-aot";
inline Session settings() { return Session("settings.gui", "settings", settings_environment(), settings_actions(), generated::render_settings); }
inline Session dashboard() { return Session("dashboard.gui", "dashboard", dashboard_environment(), dashboard_actions(), generated::render_dashboard); }
#else
inline constexpr bool compiled = false;
inline constexpr const char* mode = "ast-interpreter";
inline Session settings() { return settings_session(); }
inline Session dashboard() { return dashboard_session(); }
#endif
}

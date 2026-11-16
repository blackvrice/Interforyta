#pragma once
#include "app.hpp"
#include "authoring_source.hpp"
namespace graphics_ui::declarative_dsl {
inline Session settings_session() {
    return Session(authoring_source::settings, "settings.gui", settings_environment(), settings_actions());
}
inline Session dashboard_session() {
    return Session(authoring_source::dashboard, "dashboard.gui", dashboard_environment(), dashboard_actions());
}
}

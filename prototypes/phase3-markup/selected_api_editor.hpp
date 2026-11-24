#pragma once

#include "../declarative-dsl/app.hpp"
#include "editor_model.hpp"
#include "selected_api_views.hpp"

namespace selected_api {

inline dsl::Environment editor_environment() {
    auto environment = editor_study::initial_environment(dsl::settings_environment());
    environment.values["dock_left"] = false;
    environment.values["wide_viewport"] = false;
    environment.values["viewport_attached"] = true;
    return environment;
}

inline dsl::Actions dock_actions() {
    auto actions = editor_study::actions();
    for (const auto& [action, field] : {std::pair{"move_dock", "dock_left"},
                                       {"resize_viewport", "wide_viewport"}, {"toggle_viewport", "viewport_attached"}}) {
        actions.emplace(action, dsl::Action{dsl::Type::null_value, [field](auto& env, const dsl::pc::Value&) {
            auto& value = env.values.at(field);
            value = !std::get<bool>(value);
        }});
    }
    return actions;
}

} // namespace selected_api

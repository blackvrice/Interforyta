#pragma once
#include "language.hpp"
#include "authoring_input.hpp"

namespace graphics_ui::declarative_dsl {
namespace input = ::authoring_input;
inline void colors(Environment& env) {
    for (const auto& [key, value] : input::dark) env.values["dark." + key] = value;
    for (const auto& [key, value] : input::light) env.values["light." + key] = value;
}
inline void settings_validity(Environment& env) {
    const auto& name = std::get<std::string>(env.values.at("username"));
    auto count = research::utf8_length(name);
    auto volume = std::get<std::int64_t>(env.values.at("volume"));
    env.values["valid"] = count > 0 && count <= 32 && volume >= 0 && volume <= 100;
}
inline Environment settings_environment() {
    Environment env;
    env.values = {{"volume", std::int64_t(input::initial_volume)}, {"notifications", input::initial_notifications},
        {"language", std::string(input::initial_language)}, {"username", std::string(input::initial_username)},
        {"dark", input::initial_dark}, {"save_count", std::int64_t(input::initial_save_count)},
        {"width", std::int64_t(input::settings_width)}, {"height", std::int64_t(input::settings_height)},
        {"margin", std::int64_t(input::settings_margin)}, {"control_y", std::int64_t(input::settings_first_control_y)},
        {"pitch", std::int64_t(input::settings_control_pitch)}, {"control_height", std::int64_t(input::control_height)}};
    settings_validity(env); colors(env); return env;
}
inline Actions settings_actions() {
    Actions actions;
    for (const auto& [field, type] : std::map<std::string, Type>{{"volume", Type::integer}, {"notifications", Type::boolean},
            {"language", Type::string}, {"username", Type::string}, {"dark", Type::boolean}}) {
        actions.emplace("set_" + field, Action{type, [field](Environment& env, const pc::Value& value) {
            if (field == "volume" && (std::get<std::int64_t>(value) < 0 || std::get<std::int64_t>(value) > 100))
                throw std::invalid_argument("DSL volume outside 0..100");
            if (field == "language") {
                const auto& language = std::get<std::string>(value);
                if (language != "English" && language != "한국어" && language != "日本語") throw std::invalid_argument("Unknown DSL language value");
            }
            if (field == "username") (void)research::utf8_length(std::get<std::string>(value));
            env.values[field] = value; settings_validity(env);
        }});
    }
    actions.emplace("save", Action{Type::null_value, [](Environment& env, const pc::Value&) {
        if (std::get<bool>(env.values.at("valid"))) {
            auto& count = std::get<std::int64_t>(env.values.at("save_count"));
            if (count == std::numeric_limits<std::int64_t>::max()) throw std::overflow_error("DSL Save count overflow");
            ++count;
        }
    }});
    return actions;
}
inline Environment dashboard_environment() {
    Environment env;
    env.values = {{"status", std::string("loading")}, {"dark", true}, {"width", std::int64_t(input::dashboard_width)},
        {"height", std::int64_t(input::dashboard_height)}, {"breakpoint", std::int64_t(input::breakpoint)},
        {"margin", std::int64_t(input::dashboard_margin)}, {"card_top", std::int64_t(input::dashboard_card_top)},
        {"gap", std::int64_t(input::dashboard_gap)}, {"card_height", std::int64_t(input::dashboard_card_height)},
        {"connection_error", std::string(input::connection_error)}};
    env.values["wide_columns"] = std::int64_t(input::component_change ? input::change_wide_columns : 3);
    env.values["narrow_columns"] = std::int64_t(input::component_change ? input::change_narrow_columns : 1);
    if (input::component_change) env.values["gap"] = std::int64_t(input::change_gap);
    for (const auto& card : input::cards()) env.collections["cards"].push_back({{"id", card.id}, {"title", card.title}, {"value", std::int64_t(card.value)}});
    if (input::component_change) env.collections["cards"].push_back({{"id", std::string(input::change_card_id)},
        {"title", std::string(input::change_card_title)}, {"value", std::int64_t(input::change_card_initial_value)}});
    colors(env); return env;
}
inline Actions dashboard_actions() {
    Actions actions;
    actions.emplace("increment_card", Action{Type::string, [](Environment& env, const pc::Value& argument) {
        auto& cards = env.collections.at("cards");
        const auto& id = std::get<std::string>(argument);
        auto card = std::find_if(cards.begin(), cards.end(), [&](const auto& row) { return std::get<std::string>(row.at("id")) == id; });
        if (card == cards.end()) throw std::invalid_argument("Missing DSL card ID");
        auto& value = std::get<std::int64_t>(card->at("value"));
        if (value < 0 || value >= std::numeric_limits<int>::max()) throw std::overflow_error("DSL card increment range");
        ++value;
    }});
    for (const std::string name : {"loading_to_ready", "update_latency", "update_projects", "reverse_cards", "resize_800", "switch_light", "connection_error", "retry"})
        actions.emplace(name, Action{Type::null_value, [name](Environment& env, const pc::Value&) {
            if (name == "loading_to_ready" || name == "retry") env.values["status"] = std::string("ready");
            else if (name == "update_projects") {
                auto& cards = env.collections.at("cards");
                auto project = std::find_if(cards.begin(), cards.end(), [](const auto& card) { return std::get<std::string>(card.at("id")) == "projects"; });
                if (project == cards.end()) throw std::invalid_argument("Missing DSL Projects record");
                auto& value = std::get<std::int64_t>(project->at("value"));
                if (value == std::numeric_limits<std::int64_t>::max()) throw std::overflow_error("DSL Projects overflow");
                ++value;
            } else if (name == "update_latency") {
                auto& cards = env.collections.at("cards");
                auto card = std::find_if(cards.begin(), cards.end(), [](const auto& record) { return std::get<std::string>(record.at("id")) == input::change_card_id; });
                if (card == cards.end()) throw std::invalid_argument("Missing DSL Latency card");
                card->at("value") = std::int64_t(input::change_card_updated_value);
            } else if (name == "reverse_cards") std::reverse(env.collections.at("cards").begin(), env.collections.at("cards").end());
            else if (name == "resize_800") env.values["width"] = std::int64_t(input::dashboard_narrow_width);
            else if (name == "switch_light") env.values["dark"] = false;
            else if (name == "connection_error") env.values["status"] = std::string("error");
        }});
    return actions;
}
} // namespace graphics_ui::declarative_dsl

#pragma once
#include "app.hpp"
#include <iostream>

namespace dsl = graphics_ui::declarative_dsl;
namespace pc = graphics_ui::prototype_contract;
namespace input = authoring_input;
inline void require(bool condition, const char* message) { if (!condition) throw std::runtime_error(message); }
inline pc::Trace run_sessions(dsl::Session settings, dsl::Session dashboard) {
    pc::Trace trace;
    trace.candidate = "declarative-dsl"; trace.fixture_sha256 = input::fixture_sha256;
    int sequence = 0;
    auto capture_settings = [&](std::string event) {
        auto frame = settings.frame(sequence++, std::move(event));
        const auto& values = settings.environment().values;
        for (const std::string field : {"volume", "notifications", "language", "username", "dark", "save"}) {
            auto node = std::find_if(frame.nodes.begin(), frame.nodes.end(), [&](const auto& node) { return node.id == "settings." + field; });
            require(node != frame.nodes.end() && node->value == values.at(field == "save" ? "save_count" : field), "DSL model/observation differs");
        }
        trace.frames.push_back(std::move(frame));
    };
    capture_settings("initial");
    for (const auto& event : input::settings_events()) {
        auto id = event.action == "save" ? "settings.save" : "settings." + event.action.substr(4);
        require(settings.handle(id).send(event.value) == (event.action != "save" || event.accepted), "DSL input acceptance differs");
        capture_settings(event.action);
    }
    const auto& values = settings.environment().values;
    require(std::get<std::int64_t>(values.at("volume")) == input::expected_volume
        && std::get<bool>(values.at("notifications")) == input::expected_notifications
        && std::get<std::string>(values.at("language")) == input::expected_language
        && std::get<std::string>(values.at("username")) == input::expected_username
        && std::get<bool>(values.at("dark")) == input::expected_dark
        && std::get<std::int64_t>(values.at("save_count")) == input::expected_save_count, "DSL final domain differs");
    sequence = 0;
    auto capture_dashboard = [&](std::string event) {
        auto frame = dashboard.frame(sequence++, std::move(event));
        const auto& env = dashboard.environment();
        std::size_t count = 0;
        for (const auto& node : frame.nodes) if (node.role == "metric") {
            const auto& cards = env.collections.at("cards");
            auto card = std::find_if(cards.begin(), cards.end(), [&](const auto& card) { return node.id == "dashboard.card." + std::get<std::string>(card.at("id")); });
            require(card != cards.end() && node.value == card->at("value"), "DSL card model differs"); ++count;
        }
        require(count == (std::get<std::string>(env.values.at("status")) == "ready" ? env.collections.at("cards").size() : 0), "DSL conditional count differs");
        trace.frames.push_back(std::move(frame));
    };
    capture_dashboard("initial");
    for (auto event : input::dashboard_events) {
        if (event == "retry") require(dashboard.handle("dashboard.retry").send(), "DSL Retry not delivered");
        else if (event == "update_latency") require(dashboard.handle(std::string(input::change_button_id)).send(), "DSL Latency update not delivered");
        else dashboard.act(std::string(event));
        capture_dashboard(std::string(event));
    }
    return trace;
}

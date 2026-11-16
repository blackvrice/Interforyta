#pragma once
#include "app.hpp"
#include "dynamic_input.hpp"
#ifdef GUI_DSL_AOT
#include "generated_renderers.hpp"
#else
#include "authoring_source.hpp"
#endif

namespace graphics_ui::declarative_dsl {
inline Environment dynamic_environment(const std::vector<dynamic_input::Card>& cards = dynamic_input::cards()) {
    auto env = dashboard_environment(); env.collections["cards"].clear();
    for (const auto& card : cards) env.collections["cards"].push_back({{"id", card.id}, {"title", card.title}, {"value", std::int64_t(card.value)}});
    return env;
}
inline Actions dynamic_actions() {
    auto actions = dashboard_actions();
#ifdef GUI_MODEL_COPY_STUDY
    actions["probe_reject_after_write"] = {Type::null_value, [](Environment& env, const pc::Value&) {
        ++std::get<std::int64_t>(env.collections.at("cards").back().at("value"));
        throw std::runtime_error("Probe partial-write rejection");
    }};
#endif
    for (const auto& event : dynamic_input::events()) if (event.op == "insert" || event.op == "erase" || event.op == "reverse" || event.op == "clear") {
        actions[event.event] = {Type::null_value, [event](Environment& env, const pc::Value&) {
            auto& cards = env.collections.at("cards");
            auto found = std::find_if(cards.begin(), cards.end(), [&](const auto& card) { return std::get<std::string>(card.at("id")) == event.key; });
            if (event.op == "insert") {
                if (found != cards.end() || event.key.empty() || event.value < 0 || event.index < 0 || static_cast<std::size_t>(event.index) > cards.size())
                    throw std::invalid_argument("Invalid DSL insert");
                cards.insert(cards.begin() + event.index, {{"id", event.key}, {"title", event.title}, {"value", std::int64_t(event.value)}});
            } else if (event.op == "erase") {
                if (found == cards.end()) throw std::invalid_argument("Missing DSL erase ID");
                cards.erase(found);
            } else if (event.op == "reverse") std::reverse(cards.begin(), cards.end());
            else cards.clear();
        }};
    }
    return actions;
}
#ifndef GUI_DSL_AOT
inline Session interpreted_dynamic(std::vector<dynamic_input::Card> cards) {
    auto env = dynamic_environment(cards); Schema schema;
    for (const auto& [name, value] : env.values) schema.values[name] = type_of(value);
    schema.collections["cards"] = {{"id", Type::string}, {"title", Type::string}, {"value", Type::integer}};
    return Session(authoring_source::dynamic_list, "dynamic_list.gui", std::move(env), std::move(schema), dynamic_actions());
}
#endif
class DynamicList {
public:
    Session view;
#ifdef GUI_DSL_AOT
    explicit DynamicList(std::vector<dynamic_input::Card> cards = dynamic_input::cards()) : view(generated::compiled_dynamic_list(), dynamic_environment(cards), dynamic_actions()) {}
#else
    explicit DynamicList(std::vector<dynamic_input::Card> cards = dynamic_input::cards()) : view(interpreted_dynamic(std::move(cards))) {}
#endif
    void mutate(const dynamic_input::Event& event) { view.act(event.event); }
    pc::Frame frame(int sequence, std::string event) { return view.frame(sequence, std::move(event)); }
    auto handle(std::string id) { return view.handle(std::move(id)); }
    std::vector<dynamic_input::Card> cards() const {
        std::vector<dynamic_input::Card> result;
        for (const auto& record : view.environment().collections.at("cards"))
            result.push_back({std::get<std::string>(record.at("id")), std::get<std::string>(record.at("title")), static_cast<int>(std::get<std::int64_t>(record.at("value")))});
        return result;
    }
    void invalid_increment() { view.act("increment_card", std::string("absent")); }
#ifdef GUI_MODEL_COPY_STUDY
    void probe_reject_after_write() { view.act("probe_reject_after_write"); }
#endif
};
}

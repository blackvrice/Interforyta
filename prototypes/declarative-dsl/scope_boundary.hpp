#pragma once
#include "app.hpp"

namespace graphics_ui::declarative_dsl {
inline Environment boundary_environment() {
    auto env = dashboard_environment(); env.collections.clear();
    env.values["fault_mode"] = std::int64_t(0);
    env.collections["groups"] = {{{"id", std::string("alpha")}, {"title", std::string("Alpha")}, {"value", std::int64_t(10)}},
                                  {{"id", std::string("beta")}, {"title", std::string("Beta")}, {"value", std::int64_t(20)}}};
    env.collections["items"] = {{{"id", std::string("one")}, {"title", std::string("One")}, {"value", std::int64_t(1)}},
                                 {{"id", std::string("two")}, {"title", std::string("Two")}, {"value", std::int64_t(2)}}};
    return env;
}
inline Actions boundary_actions() {
    Actions actions;
    actions["increment_item"] = {Type::string, [](Environment& env, const pc::Value& value) {
        auto& items = env.collections.at("items");
        auto item = std::find_if(items.begin(), items.end(), [&](const auto& row) { return row.at("id") == value; });
        if (item == items.end()) throw std::invalid_argument("Missing boundary item");
        auto& number = std::get<std::int64_t>(item->at("value"));
        if (number < 0 || number == std::numeric_limits<std::int64_t>::max()) throw std::overflow_error("Boundary item overflow");
        ++number;
    }};
    for (const std::string name : {"reverse", "empty_items", "refill_items", "empty_groups", "refill_groups", "abort_action",
                                  "overflow", "repair_overflow", "duplicate", "repair_duplicate", "bad_viewport", "repair_viewport"})
        actions[name] = {Type::null_value, [name](Environment& env, const pc::Value&) {
            auto& items = env.collections.at("items"); auto& groups = env.collections.at("groups");
            if (name == "reverse") { std::reverse(groups.begin(), groups.end()); std::reverse(items.begin(), items.end()); }
            else if (name == "empty_items") items.clear();
            else if (name == "refill_items" || name == "repair_duplicate") {
                const auto value = std::int64_t(name == "refill_items" ? 3 : 4);
                items = {{{"id", std::string("three")}, {"title", std::string("Three")}, {"value", value}},
                         {{"id", std::string("four")}, {"title", std::string("Four")}, {"value", std::int64_t(4)}}};
            } else if (name == "empty_groups") groups.clear();
            else if (name == "refill_groups") groups = {{{"id", std::string("gamma")}, {"title", std::string("Gamma")}, {"value", std::int64_t(30)}}};
            else if (name == "abort_action") { items.front()["value"] = std::int64_t(99); throw std::runtime_error("boundary action aborted"); }
            else if (name == "overflow") env.values["fault_mode"] = std::int64_t(1);
            else if (name == "repair_overflow") env.values["fault_mode"] = std::int64_t(0);
            else if (name == "duplicate") { items[1]["id"] = items[0].at("id"); }
            else if (name == "bad_viewport") env.values["width"] = std::int64_t(0);
            else if (name == "repair_viewport") env.values["width"] = std::int64_t(1440);
        }};
    return actions;
}
}

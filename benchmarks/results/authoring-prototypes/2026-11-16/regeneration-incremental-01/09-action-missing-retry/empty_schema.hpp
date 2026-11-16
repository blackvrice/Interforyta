#pragma once
#include "app.hpp"
namespace graphics_ui::declarative_dsl {
inline Environment empty_schema_environment() {
    Environment env;
    env.values = {{"dark", true}, {"width", std::int64_t(1440)}, {"height", std::int64_t(900)}};
    colors(env); env.collections["entries"] = {}; env.collections["tags"] = {};
    return env;
}
inline Schema empty_schema_declaration() {
    Schema schema;
    for (const auto& [name, value] : empty_schema_environment().values) schema.values[name] = type_of(value);
    schema.collections = {{"entries", {{"id", Type::string}, {"title", Type::string}, {"value", Type::integer}}},
                          {"tags", {{"id", Type::string}, {"title", Type::boolean}, {"priority", Type::integer}}}};
    return schema;
}
inline Actions empty_schema_actions() {
    Actions actions;
    actions["retired_increment_entry"] = {Type::null_value, [](Environment& env, const pc::Value& value) {
        auto& rows = env.collections.at("entries");
        auto found = std::find_if(rows.begin(), rows.end(), [&](const auto& row) { return row.at("id") == pc::Value{std::string("alpha")}; });
        if (found == rows.end()) throw std::invalid_argument("Missing empty-schema entry");
        auto& number = std::get<std::int64_t>(found->at("value"));
        if (number < 0 || number == std::numeric_limits<std::int64_t>::max()) throw std::overflow_error("Empty-schema entry overflow");
        ++number;
    }};
    for (const std::string name : {"load_entries", "load_tags", "bad_record_type", "missing_field", "extra_field", "missing_collection",
            "extra_collection", "wrong_scalar", "extra_scalar", "missing_scalar", "clear_entries", "reload_entries", "clear_all"})
        actions[name] = {Type::null_value, [name](Environment& env, const pc::Value&) {
            auto& entries = env.collections.at("entries");
            if (name == "load_entries") entries = {{{"id", std::string("alpha")}, {"title", std::string("Alpha")}, {"value", std::int64_t(1)}},
                                                    {{"id", std::string("beta")}, {"title", std::string("Beta")}, {"value", std::int64_t(2)}}};
            else if (name == "load_tags") env.collections["tags"] = {{{"id", std::string("hot")}, {"title", std::string("Hot")}}};
            else if (name == "bad_record_type") entries[0]["value"] = true;
            else if (name == "missing_field") entries[0].erase("title");
            else if (name == "extra_field") entries[0]["note"] = std::string("unexpected");
            else if (name == "missing_collection") env.collections.erase("tags");
            else if (name == "extra_collection") env.collections["rogue"] = {};
            else if (name == "wrong_scalar") env.values["width"] = true;
            else if (name == "extra_scalar") env.values["rogue"] = true;
            else if (name == "missing_scalar") env.values.erase("width");
            else if (name == "clear_entries") entries.clear();
            else if (name == "reload_entries") entries = {{{"id", std::string("gamma")}, {"title", std::string("Gamma")}, {"value", std::int64_t(9)}}};
            else { entries.clear(); env.collections.at("tags").clear(); }
        }};
    return actions;
}
}

#pragma once
#include "app.hpp"
#include "local_state_input.hpp"
#include <array>

namespace graphics_ui::declarative_dsl {
// Candidate B keeps explicit private UI rows beside props in its transactional Environment.
inline std::int64_t local_allocate(Environment& env) {
    auto& next = std::get<std::int64_t>(env.values.at("local_generation"));
    if (next == std::numeric_limits<std::int64_t>::max()) throw std::overflow_error("DSL local generation overflow");
    return ++next;
}
inline void local_reconcile(Environment& env) {
    const auto& items = env.collections.at("items"); std::set<std::string> keys;
    if (items.size() > 64) throw std::invalid_argument("Too many DSL local props");
    for (const auto& prop : items) {
        const auto& key = std::get<std::string>(prop.at("id"));
        if (key.empty() || key.size() > 64 || !std::all_of(key.begin(), key.end(), [](unsigned char c) {
            return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
        }) || !keys.insert(key).second) throw std::invalid_argument("Invalid DSL local key");
    }
    for (const std::string scope : {"left", "right"}) {
        auto& old = env.collections.at(scope + "_rows"); std::vector<Record> rows;
        for (const auto& prop : items) {
            const auto& key = prop.at("id"); auto found = std::find_if(old.begin(), old.end(), [&](const auto& row) { return row.at("id") == key; });
            Record row = found == old.end() ? Record{{"id", key}, {"count", std::int64_t(0)}, {"generation", local_allocate(env)}} : *found;
            row["title"] = prop.at("title"); rows.push_back(std::move(row));
        }
        for (const auto& row : old) if (!keys.contains(std::get<std::string>(row.at("id")))) ++std::get<std::int64_t>(env.values.at("local_released"));
        old = std::move(rows);
    }
}
inline Environment local_state_environment(const std::vector<local_input::Prop>& props = local_input::items()) {
    Environment env; env.values = {{"dark", true}, {"width", std::int64_t(1440)}, {"height", std::int64_t(900)},
                                   {"local_generation", std::int64_t(0)}, {"local_released", std::int64_t(0)}};
    colors(env); env.collections = {{"items", {}}, {"left_rows", {}}, {"right_rows", {}}};
    for (const auto& prop : props) env.collections["items"].push_back({{"id", prop.id}, {"title", prop.title}});
    local_reconcile(env); return env;
}
inline Schema local_state_declaration() {
    Schema schema; for (const auto& [name, value] : local_state_environment().values) schema.values[name] = type_of(value);
    schema.collections["items"] = {{"id", Type::string}, {"title", Type::string}};
    for (const std::string scope : {"left", "right"}) schema.collections[scope + "_rows"] = {
        {"id", Type::string}, {"title", Type::string}, {"count", Type::integer}, {"generation", Type::integer}};
    return schema;
}
inline std::pair<std::string, std::string> local_identity(const pc::Value& argument) {
    const auto& text = std::get<std::string>(argument); const auto colon = text.find(':');
    if (colon == std::string::npos || (text.substr(0, colon) != "left" && text.substr(0, colon) != "right")) throw std::invalid_argument("Invalid DSL local scope");
    return {text.substr(0, colon), text.substr(colon + 1)};
}
inline void local_reset(Environment& env, const std::string& scope, const std::string& key) {
    auto& rows = env.collections.at(scope + "_rows");
    auto found = std::find_if(rows.begin(), rows.end(), [&](const auto& row) { return row.at("id") == pc::Value{key}; });
    if (found == rows.end()) throw std::invalid_argument("Missing DSL local reset key");
    (*found)["count"] = std::int64_t(0); (*found)["generation"] = local_allocate(env); ++std::get<std::int64_t>(env.values.at("local_released"));
}
inline Actions local_state_actions() {
    Actions actions;
    actions["increment_local"] = {Type::string, [](Environment& env, const pc::Value& argument) {
        auto [scope, key] = local_identity(argument); auto& rows = env.collections.at(scope + "_rows");
        auto found = std::find_if(rows.begin(), rows.end(), [&](const auto& row) { return row.at("id") == pc::Value{key}; });
        if (found == rows.end()) throw std::invalid_argument("Missing DSL local counter");
        auto& count = std::get<std::int64_t>(found->at("count"));
        if (count == std::numeric_limits<std::int64_t>::max()) throw std::overflow_error("DSL local counter overflow");
        ++count;
    }};
    actions["reset_local"] = {Type::string, [](Environment& env, const pc::Value& argument) {
        auto [scope, key] = local_identity(argument); local_reset(env, scope, key);
    }};
    for (const auto& event : local_input::events()) if (event.op != "none" && event.op != "click" && event.op != "reject_saved") {
        actions[event.event] = {Type::null_value, [event](Environment& env, const pc::Value&) {
            if (event.op == "reset" || event.op == "reject_missing") { local_reset(env, event.scope, event.key); return; }
            auto& items = env.collections.at("items");
            auto found = std::find_if(items.begin(), items.end(), [&](const auto& row) { return row.at("id") == pc::Value{event.key}; });
            if (event.op == "insert" || event.op == "reject_duplicate") {
                if (event.index < 0 || static_cast<std::size_t>(event.index) > items.size()) throw std::invalid_argument("DSL local insertion index");
                items.insert(items.begin() + event.index, {{"id", event.key}, {"title", event.title}});
            } else if (event.op == "erase" || event.op == "rename") {
                if (found == items.end()) throw std::invalid_argument("Missing DSL local prop");
                if (event.op == "erase") items.erase(found); else (*found)["title"] = event.title;
            } else if (event.op == "reverse") std::reverse(items.begin(), items.end());
            else if (event.op == "clear") items.clear();
            else throw std::invalid_argument("Unknown DSL local mutation");
            local_reconcile(env);
        }};
    }
    return actions;
}
}

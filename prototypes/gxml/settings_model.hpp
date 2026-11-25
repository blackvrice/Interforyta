#pragma once

#include "../../examples/headless/example.hpp"

#include <graphics-ui/core/document.hpp>

#include <array>

namespace graphics_ui::example {

struct SettingsModel {
    StateStore* store{};
    StateField username, valid, status, saves;

    Result<DocumentHost> attach(StateStore& source) {
        store = &source;
        username = checked(source.define(std::string("Guest"), [](const StateValue& value) {
            return std::get<std::string>(value) != "blocked";
        }), "define name");
        valid = checked(source.defineComputed(StateType::boolean, [this](const StateReader& reader) -> Result<StateValue> {
            const auto value = reader.read(username);
            if (!value) return std::unexpected(value.error());
            return !std::get<std::string>(*value).empty();
        }), "define validity");
        status = checked(source.defineComputed(StateType::text, [this](const StateReader& reader) -> Result<StateValue> {
            const auto name = reader.read(username), allowed = reader.read(valid);
            if (!name) return std::unexpected(name.error());
            if (!allowed) return std::unexpected(allowed.error());
            return std::get<bool>(*allowed) ? "Ready " + std::get<std::string>(*name) : std::string("Name required");
        }), "define status");
        saves = checked(source.define(std::int64_t{0}), "define save count");
        return DocumentHost{{{"username", username}, {"valid", valid}, {"status", status}},
            {{"set_username", DocumentCommand::Edit{[this](std::string_view name) -> Result<void> {
                const auto changed = store->transact(std::array{StateWrite{username, std::string(name)}});
                if (!changed) return std::unexpected(changed.error());
                return {};
            }}, "username"}, {"save", DocumentCommand::Invoke{[this]() -> Result<void> {
                const auto changed = store->transact(std::array{StateWrite{saves, count() + 1}});
                if (!changed) return std::unexpected(changed.error());
                return {};
            }}, {}}}};
    }

    std::int64_t count() const { return std::get<std::int64_t>(checked(store->read(saves), "read saves")); }
};

} // namespace graphics_ui::example

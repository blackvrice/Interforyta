#pragma once

#include <graphics-ui/core/state_store.hpp>

#include <algorithm>
#include <ostream>
#include <string_view>

namespace graphics_ui::example {

struct BindingFieldName {
    core::StateField field;
    std::string_view name;
};

inline void writeBindingPath(std::ostream& out, const core::StateBindingSnapshot& snapshot, core::StateField output,
                             std::span<const BindingFieldName> names, std::string_view consumer,
                             std::optional<core::ComponentHandle> expected) {
    using core::StateSubscriptionStatus;
    const auto writeField = [&](core::StateField field) {
        const auto name = std::ranges::find(names, field, &BindingFieldName::field);
        if (name != names.end()) { out << name->name; return; }
        const auto slot = std::ranges::find(snapshot.fields, field, &core::StateBindingField::field);
        out << "field #" << (slot - snapshot.fields.begin() + 1);
    };
    out << "Bindings at state revision " << snapshot.revision << '\n';
    const auto field = std::ranges::find(snapshot.fields, output, &core::StateBindingField::field);
    if (field == snapshot.fields.end()) { out << "Binding broken [source field missing]\n"; return; }
    for (const auto source : field->dependencies) {
        writeField(source);
        out << " -> ";
        writeField(output);
        out << " [computed]\n";
    }
    bool connected = false;
    for (const auto& subscription : field->subscriptions) {
        writeField(output);
        out << " -> ";
        if (subscription.target == expected) out << consumer << ' ';
        else out << "component ";
        out << '[' << subscription.target.generation() << "] ";
        switch (subscription.status) {
        case StateSubscriptionStatus::active:
            out << "active";
            connected |= subscription.target == expected;
            break;
        case StateSubscriptionStatus::target_unmounted: out << "retired target"; break;
        case StateSubscriptionStatus::disconnected: out << "disconnected"; break;
        }
        out << '\n';
    }
    if (field->expired_subscriptions) out << "Expired subscription entries " << field->expired_subscriptions << '\n';
    if (!expected) out << consumer << " is unmounted\n";
    else if (!connected) out << "Binding broken [missing active subscription for " << consumer << " [" << expected->generation() << "]]\n";
}

} // namespace graphics_ui::example

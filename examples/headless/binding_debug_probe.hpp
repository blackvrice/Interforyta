#pragma once

#include "settings_inspection.hpp"

#include <thread>

namespace graphics_ui::example {

inline void bindingDebugProbe(std::ostream& out) {
    auto tree = checked(ComponentTree::create(), "create binding probe tree");
    const std::array<ComponentSpec, 2> components{{{std::nullopt, 1, 0}, {0, 2, 1}}};
    checked(tree->commit(components), "mount binding consumer");
    const auto target = [&] { return checked(tree->snapshot(), "read binding probe tree").components.back().handle; };
    const auto original = target();
    auto store = checked(StateStore::create(*tree), "create binding probe state");
    const auto name = checked(store->define(std::string("Guest")), "define binding probe name");
    const auto alternate = checked(store->define(std::string("Guest")), "define alternate name");
    const auto use_alternate = checked(store->define(false), "define source selector");
    const auto eligibility = checked(store->defineComputed(StateType::boolean,
        [=](const StateReader& reader) -> Result<StateValue> {
            const auto selector = reader.read(use_alternate);
            if (!selector) return std::unexpected(selector.error());
            const auto source = reader.read(std::get<bool>(*selector) ? alternate : name);
            if (!source) return std::unexpected(source.error());
            const auto& text = std::get<std::string>(*source);
            if (text == "reject") return std::unexpected(ErrorCode::evaluation_failed);
            return !text.empty();
        }), "define binding probe eligibility");

    int original_deliveries{}, new_deliveries{};
    auto retired = checked(store->subscribe(eligibility, original,
        [&](const StateChange&) noexcept { ++original_deliveries; }), "bind original consumer");
    const std::array names{BindingFieldName{name, "username"}, BindingFieldName{alternate, "alternate_name"},
        BindingFieldName{use_alternate, "use_alternate"}, BindingFieldName{eligibility, "can_save"}};
    const auto inspect = [&] { return checked(store->inspectBindings(), "capture binding probe state"); };
    const auto report = [&](const StateBindingSnapshot& snapshot, ComponentHandle expected) {
        writeBindingPath(out, snapshot, eligibility, names, "Save", expected);
    };
    const auto field = [&](const StateBindingSnapshot& snapshot) -> const StateBindingField& {
        const auto found = std::ranges::find(snapshot.fields, eligibility, &StateBindingField::field);
        require(found != snapshot.fields.end() && found->computed && found->type == StateType::boolean,
            "Published computed field is missing from binding capture");
        return *found;
    };
    const auto write = [&](StateField source, StateValue value) {
        return checked(store->transact(std::array{StateWrite{source, std::move(value)}}), "write binding probe input");
    };

    const auto baseline = inspect();
    require(field(baseline).dependencies == std::vector{ name, use_alternate } && field(baseline).subscriptions.size() == 1 &&
        field(baseline).subscriptions.front().target == original &&
        field(baseline).subscriptions.front().status == StateSubscriptionStatus::active, "Initial binding graph is not live");
    report(baseline, original);

    const auto alternate_revision = write(use_alternate, true);
    require(original_deliveries == 0 && alternate_revision > baseline.revision, "Equal computed value triggered its subscriber");
    require(store->transact(std::array{StateWrite{use_alternate, false}, StateWrite{name, std::string("reject")}}) ==
        std::unexpected(ErrorCode::evaluation_failed), "The failed alternate transaction was accepted");
    const auto switched = inspect();
    require(switched.revision == alternate_revision && field(switched).dependencies == std::vector{ alternate, use_alternate } &&
        field(baseline).dependencies.front() == name, "Capture missed a changed dependency or published a rejected edge");
    report(switched, original);

    write(alternate, std::string{});
    require(original_deliveries == 1, "Changing the selected source did not notify the original consumer");
    checked(tree->commit(std::span(components).first(1)), "remove original consumer");
    checked(tree->commit(components), "mount replacement consumer");
    const auto replacement = target();
    require(replacement != original && !retired.active(), "Remount reused the original binding lifetime");
    write(alternate, std::string("New"));
    const auto broken = inspect();
    require(original_deliveries == 1 && field(broken).subscriptions.size() == 1 &&
        field(broken).subscriptions.front().target == original &&
        field(broken).subscriptions.front().status == StateSubscriptionStatus::target_unmounted,
        "A retired subscription appeared deliverable for a live generation");
    report(broken, replacement);

    auto active = checked(store->subscribe(eligibility, replacement,
        [&](const StateChange&) noexcept { ++new_deliveries; }), "repair binding to replacement consumer");
    write(alternate, std::string{});
    const auto repaired = inspect();
    require(original_deliveries == 1 && new_deliveries == 1 && field(repaired).subscriptions.size() == 2 &&
        field(repaired).subscriptions.back().target == replacement &&
        field(repaired).subscriptions.back().status == StateSubscriptionStatus::active, "The repaired path did not deliver");
    report(repaired, replacement);

    active.reset();
    const auto expired = inspect();
    require(field(expired).expired_subscriptions == 1 && field(inspect()).expired_subscriptions == 1 &&
        expired.revision == repaired.revision && new_deliveries == 1, "Inspection pruned a weak entry, advanced state, or delivered callbacks");
    report(expired, replacement);
    write(alternate, std::string("Cleaned"));
    require(field(inspect()).expired_subscriptions == 0 && new_deliveries == 1, "The normal publish did not prune the expired entry");

    Result<StateBindingSnapshot> other;
    std::thread thread([&] { other = store->inspectBindings(); });
    thread.join();
    require(other == std::unexpected(ErrorCode::wrong_thread), "Binding inspection allowed a non-owner thread");
    checked(store->close(), "close binding probe state");
    require(store->inspectBindings() == std::unexpected(ErrorCode::closed) && field(repaired).subscriptions.size() == 2,
        "Closing the store invalidated an owned binding capture or permitted a new capture");
}

} // namespace graphics_ui::example

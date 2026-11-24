#include <graphics-ui/core/state_store.hpp>

#include <array>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <thread>

#if defined(_MSC_VER) && defined(_DEBUG)
#include <crtdbg.h>
#endif

namespace {
using namespace graphics_ui::core;
using Integer = std::int64_t;

constexpr std::array<ComponentSpec, 2> nodes{{{std::nullopt, 1, 0}, {0, 2, 1}}};

void check(bool condition, const char* reason) {
    if (!condition) throw std::runtime_error(reason);
}

struct Fixture {
    explicit Fixture(std::size_t capacity = 64)
        : tree(ComponentTree::create().value()), store(StateStore::create(*tree, capacity).value()) {
        check(tree->commit(nodes) == 1, "Component fixture mount failed");
        mounted = tree->snapshot().value().components;
    }

    std::unique_ptr<ComponentTree> tree;
    std::unique_ptr<StateStore> store;
    std::vector<ComponentInfo> mounted;
};

void transactionsAndConditionalDependencies() {
    unsigned evaluations{};
    unsigned notices{};
    StateChange last{};
    bool saw_complete_snapshot{};
    Fixture fixture;
    auto& store = *fixture.store;
    const auto toggle = store.define(false).value();
    const auto first = store.define(Integer{3}).value();
    const auto second = store.define(Integer{7}, [](const StateValue& value) {
        return std::get<Integer>(value) >= 0;
    }).value();
    const auto computed = store.defineComputed(StateType::integer, [&](const StateReader& read) -> Result<StateValue> {
        ++evaluations;
        const auto branch = read.read(toggle);
        if (!branch) return std::unexpected(branch.error());
        return read.read(std::get<bool>(*branch) ? second : first);
    }).value();
    const auto doubled = store.defineComputed(StateType::integer, [computed](const StateReader& read) -> Result<StateValue> {
        auto value = read.read(computed);
        if (!value) return value;
        return Integer{2} * std::get<Integer>(*value);
    }).value();
    auto subscription = store.subscribe(doubled, fixture.mounted[0].handle, [&](const StateChange& change) noexcept {
        ++notices;
        last = change;
        saw_complete_snapshot = store.read(toggle) == StateValue{true} && store.read(second) == StateValue{Integer{10}};
    }).value();

    check(evaluations == 1 && store.read(doubled) == StateValue{Integer{6}}, "Initial computed graph incorrect");
    check(store.transact(std::array{StateWrite{second, Integer{8}}}) == 1 && evaluations == 1 && notices == 0,
          "Inactive conditional dependency was evaluated");
    check(store.transact(std::array{StateWrite{toggle, true}, StateWrite{second, Integer{10}}}) == 2,
          "Multi-field update did not publish once");
    check(saw_complete_snapshot && notices == 1 && last.field == doubled && last.revision == 2 &&
          last.value == StateValue{Integer{20}} && evaluations == 2, "Computed notification did not observe one revision");
    check(store.transact(std::array{StateWrite{first, Integer{10}}}) == 3 && evaluations == 2 && notices == 1,
          "Previous conditional dependency remained installed");
    check(store.transact(std::array{StateWrite{toggle, false}}) == 4 && evaluations == 3 && notices == 1,
          "Rewiring with the same output emitted a duplicate notification");
    check(store.transact(std::array{StateWrite{second, Integer{12}}}) == 5 && evaluations == 3 && notices == 1,
          "Same-value rewire did not replace the dependency");
    check(store.transact(std::array{StateWrite{first, Integer{11}}}) == 6 && evaluations == 4 && notices == 2,
          "Shared computed output was not updated after rewiring");

    check(store.transact(std::array{StateWrite{first, Integer{99}}, StateWrite{second, Integer{-1}}}) ==
              std::unexpected(ErrorCode::invalid_argument) && store.read(first) == StateValue{Integer{11}},
          "Validation failure left a partial update");
    check(store.transact(std::array{StateWrite{first, true}}) == std::unexpected(ErrorCode::invalid_argument), "Type mismatch accepted");
    check(store.transact(std::array{StateWrite{computed, Integer{12}}}) == std::unexpected(ErrorCode::invalid_argument), "Computed write accepted");
    check(store.transact(std::array{StateWrite{first, Integer{12}}, StateWrite{first, Integer{13}}}) ==
              std::unexpected(ErrorCode::invalid_argument), "Duplicate write accepted");
    check(store.transact(std::array{StateWrite{first, Integer{11}}}) == 6 && notices == 2 && evaluations == 4,
          "Rejected or unchanged transaction modified revision or notification count");
    check(store.define(std::numeric_limits<double>::infinity()) == std::unexpected(ErrorCode::invalid_argument),
          "Non-finite state accepted");
    check(subscription.active(), "Live subscription became inactive");
}

void graphRollback() {
    StateField left;
    Fixture fixture;
    auto& store = *fixture.store;
    const auto mode = store.define(Integer{0}).value();
    const auto source = store.define(Integer{2}).value();
    const auto right = store.defineComputed(StateType::integer, [&](const StateReader& read) -> Result<StateValue> {
        const auto current = read.read(mode);
        if (!current) return current;
        return read.read(std::get<Integer>(*current) == 0 ? source : left);
    }).value();
    left = store.defineComputed(StateType::integer, [mode, source, right](const StateReader& read) -> Result<StateValue> {
        const auto current = read.read(mode);
        if (!current) return current;
        return read.read(std::get<Integer>(*current) == 1 ? source : right);
    }).value();
    check(store.transact(std::array{StateWrite{mode, Integer{1}}, StateWrite{source, Integer{5}}}) == 1 &&
          store.read(left) == StateValue{Integer{5}} && store.read(right) == StateValue{Integer{5}},
          "Reversing a conditional edge introduced a spurious cycle");
    check(store.transact(std::array{StateWrite{mode, Integer{2}}, StateWrite{source, Integer{6}}}) ==
              std::unexpected(ErrorCode::dependency_cycle) && store.read(mode) == StateValue{Integer{1}} &&
          store.read(source) == StateValue{Integer{5}}, "Cycle modified previously published state");
    check(store.transact(std::array{StateWrite{source, Integer{7}}}) == 2 && store.read(right) == StateValue{Integer{7}},
          "Cycle failure corrupted the previous dependency graph");

    Fixture foreign;
    const auto unrelated = foreign.store->define(Integer{1}).value();
    check(store.read(unrelated) == std::unexpected(ErrorCode::stale_handle), "Foreign field was accepted");
    check(store.defineComputed(StateType::integer, [unrelated](const StateReader& read) -> Result<StateValue> {
        (void)read.read(unrelated);
        return Integer{0};
    }) == std::unexpected(ErrorCode::stale_handle), "Ignored reader failure was allowed to publish");

    bool allocation_failure{};
    bool exception_failure{};
    bool busy{};
    const auto checked = store.defineComputed(StateType::integer, [&](const StateReader& read) -> Result<StateValue> {
        busy = store.transact({}) == std::unexpected(ErrorCode::busy);
        if (allocation_failure) throw std::bad_alloc();
        if (exception_failure) throw std::runtime_error("Evaluator failure");
        return read.read(source);
    }).value();
    check(busy && store.read(checked) == StateValue{Integer{7}}, "Evaluator reentry was allowed");
    allocation_failure = true;
    check(store.transact(std::array{StateWrite{source, Integer{8}}}) == std::unexpected(ErrorCode::out_of_memory),
          "Evaluator allocation failure was not reported");
    allocation_failure = false;
    exception_failure = true;
    check(store.transact(std::array{StateWrite{source, Integer{8}}}) == std::unexpected(ErrorCode::evaluation_failed) &&
          store.read(checked) == StateValue{Integer{7}}, "Evaluator exception did not roll back");
    exception_failure = false;
    check(store.transact(std::array{StateWrite{source, Integer{8}}}) == 3 && store.read(checked) == StateValue{Integer{8}},
          "Evaluator could not recover after a failed transaction");
}

void recursionLimitRollsBack() {
    std::array<StateField, 129> chain;
    Fixture fixture;
    auto& store = *fixture.store;
    const auto follow = store.define(false).value();
    const auto input = store.define(Integer{1}).value();
    for (std::size_t i = 0; i < chain.size(); ++i) {
        chain[i] = store.defineComputed(StateType::integer, [&, i](const StateReader& read) -> Result<StateValue> {
            const auto traverse = read.read(follow);
            if (!traverse) return traverse;
            if (std::get<bool>(*traverse) && i + 1 < chain.size()) return read.read(chain[i + 1]);
            return read.read(input);
        }).value();
    }
    check(store.transact(std::array{StateWrite{follow, true}}) == std::unexpected(ErrorCode::limit_exceeded) &&
          store.read(follow) == StateValue{false}, "Over-deep computed evaluation published a partial update");
    check(store.transact(std::array{StateWrite{input, Integer{2}}}) == 1 &&
          store.read(chain.front()) == StateValue{Integer{2}}, "Depth rejection corrupted the previous graph");
}

void subscriptionsAndReentry() {
    StateSubscription cancelled;
    StateSubscription child_sub;
    std::array<std::uint64_t, 3> revisions{};
    std::size_t delivered{};
    bool nested{}, stale_before_unmount_cleanup{}, armed{};
    Fixture fixture;
    auto& store = *fixture.store;
    const auto field = store.define(Integer{0}).value();
    const auto root = fixture.mounted[0].handle;
    const auto child = fixture.mounted[1].handle;
    unsigned cancelled_calls{};
    unsigned child_calls{};

    check(fixture.tree->onUnmount(child, [&](ComponentHandle) noexcept {
        if (!armed) return;
        stale_before_unmount_cleanup = !child_sub.active() &&
            store.transact(std::array{StateWrite{field, Integer{3}}}) == 3;
    }).has_value(), "Could not register earlier unmount callback");
    auto lead = store.subscribe(field, root, [&](const StateChange& change) noexcept {
        if (change.revision != 1) return;
        cancelled.reset();
        nested = store.transact(std::array{StateWrite{field, Integer{2}}}) == 2;
    }).value();
    auto capture = std::make_shared<int>(7);
    const std::weak_ptr<int> cancellation_probe = capture;
    cancelled = store.subscribe(field, root, [&, capture](const StateChange&) noexcept { ++cancelled_calls; }).value();
    capture.reset();
    auto follower = store.subscribe(field, root, [&](const StateChange& change) noexcept {
        if (delivered < revisions.size()) revisions[delivered] = change.revision;
        ++delivered;
    }).value();
    auto child_capture = std::make_shared<int>(8);
    const std::weak_ptr<int> unmount_probe = child_capture;
    child_sub = store.subscribe(field, child, [&, child_capture](const StateChange&) noexcept { ++child_calls; }).value();
    child_capture.reset();

    check(store.transact(std::array{StateWrite{field, Integer{1}}}) == 1 && nested && delivered == 2 && child_calls == 2,
          "Notification reentry did not preserve publication order");
    check(!cancelled.active() && cancelled_calls == 0 && cancellation_probe.expired(), "Reset did not remove observer before delivery");
    armed = true;
    const auto unmounted = fixture.tree->commit(std::span(nodes).first(1));
    armed = false;
    check(unmounted == 2 && stale_before_unmount_cleanup && child_calls == 2 && !child_sub.active() &&
          unmount_probe.expired() && delivered == 3 && revisions == std::array<std::uint64_t, 3>{1, 2, 3},
          "Unmount allowed stale delivery or retained the disconnected callback");
    check(store.subscribe(field, child, [](const StateChange&) {}) == std::unexpected(ErrorCode::stale_handle),
          "An old component generation could subscribe");
    fixture.tree.reset();
    check(!lead.active() && !follower.active() && store.transact(std::array{StateWrite{field, Integer{4}}}) == 4,
          "Destroying the tree left an active listener or invalidated the standalone values");
}

void workerQueueAndShutdown() {
    Fixture fixture(3);
    Fixture foreign;
    auto& store = *fixture.store;
    const auto field = store.define(Integer{0}).value();
    const auto name = store.define(std::string("original")).value();
    const auto root = fixture.mounted[0].handle;
    const auto removed = fixture.mounted[1].handle;
    const auto sender = store.sender().value();
    bool posted{}, affinity{}, deferred{}, recursive_rejected{};
    std::thread worker([&] {
        std::array writes{StateWrite{field, Integer{1}}, StateWrite{name, std::string("copied")}};
        posted = sender.post(root, writes).has_value();
        writes[1].value = std::string("worker changed its own copy");
        posted = posted && sender.post(removed, std::array{StateWrite{field, Integer{99}}}).has_value() &&
            sender.post(foreign.mounted[0].handle, std::array{StateWrite{field, Integer{88}}}).has_value() &&
            sender.post(root, writes) == std::unexpected(ErrorCode::queue_full);
        affinity = store.read(field) == std::unexpected(ErrorCode::wrong_thread) &&
            store.transact(writes) == std::unexpected(ErrorCode::wrong_thread) &&
            store.drain() == std::unexpected(ErrorCode::wrong_thread) && store.close() == std::unexpected(ErrorCode::wrong_thread);
    });
    worker.join();
    check(posted && affinity && store.read(field) == StateValue{Integer{0}}, "Worker queue, capacity, or affinity failed");
    check(fixture.tree->commit(std::span(nodes).first(1)) == 2 && fixture.tree->commit(nodes) == 3,
          "Fixture could not remount the targeted component");
    auto subscription = store.subscribe(field, root, [&](const StateChange& change) noexcept {
        if (change.revision != 1) return;
        std::thread late_worker([&] {
            deferred = sender.post(root, std::array{StateWrite{field, Integer{2}}}).has_value();
        });
        late_worker.join();
        recursive_rejected = store.drain() == std::unexpected(ErrorCode::busy);
    }).value();
    const auto first = store.drain().value();
    check(first.size() == 3 && first[0] == 1 && first[1] == std::unexpected(ErrorCode::stale_handle) &&
          first[2] == std::unexpected(ErrorCode::stale_handle) && store.read(field) == StateValue{Integer{1}} &&
          store.read(name) == StateValue{std::string("copied")} && deferred && recursive_rejected,
          "First drain did not apply a FIFO snapshot and reject stale targets");
    check(sender.post(root, std::array{StateWrite{field, false}}).has_value(), "Queue did not accept new work after drain");
    const auto second = store.drain().value();
    check(second.size() == 2 && second[0] == 2 && second[1] == std::unexpected(ErrorCode::invalid_argument) &&
          store.read(field) == StateValue{Integer{2}}, "Deferred work or bad queued write was mishandled");

    bool shutdown{};
    auto killer = store.subscribe(field, root, [&](const StateChange&) noexcept {
        fixture.store.reset();
        shutdown = true;
    }).value();
    check(sender.post(root, std::array{StateWrite{field, Integer{3}}}).has_value() &&
          sender.post(root, std::array{StateWrite{field, Integer{4}}}).has_value(), "Could not queue shutdown fixture");
    const auto final = store.drain().value();
    check(final.size() == 2 && final[0] == 3 && final[1] == std::unexpected(ErrorCode::closed) &&
          shutdown && !subscription.active() && !killer.active() &&
          sender.post(root, std::array{StateWrite{field, Integer{5}}}) == std::unexpected(ErrorCode::closed),
          "Shutdown during a notification applied another message or left the sender open");
}
} // namespace

int main() {
#if defined(_MSC_VER) && defined(_DEBUG)
    _CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_FILE);
    _CrtSetReportFile(_CRT_ASSERT, _CRTDBG_FILE_STDERR);
    _set_abort_behavior(_WRITE_ABORT_MSG, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
#endif
    try {
        transactionsAndConditionalDependencies();
        graphRollback();
        recursionLimitRollsBack();
        subscriptionsAndReentry();
        workerQueueAndShutdown();
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}

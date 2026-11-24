#include <graphics-ui/core/component_tree.hpp>

#include <array>
#include <cstdlib>
#include <iostream>
#include <new>
#include <stdexcept>
#include <thread>

#if defined(_MSC_VER) && defined(_DEBUG)
#include <crtdbg.h>
#endif

namespace {
using namespace graphics_ui::core;

void check(bool condition, const char* reason) {
    if (!condition) throw std::runtime_error(reason);
}

void identityAndVisibility() {
    auto tree = ComponentTree::create().value();
    auto other = ComponentTree::create().value();
    check(tree->snapshot()->revision == 0 && tree->snapshot()->components.empty(), "Initial tree must be empty");

    const std::array<ComponentSpec, 5> initial{{
        {std::nullopt, 1, 0}, {0, 2, 10}, {0, 2, 20}, {1, 3, 100}, {2, 3, 200},
    }};
    check(tree->commit(initial) == 1 && other->commit(initial) == 1, "First mount must publish revision one");
    const auto mounted = tree->snapshot().value();
    const auto& first = mounted.components;
    check(!first[0].parent && first[3].parent == first[1].handle && first[4].parent == first[2].handle,
          "Wrong parent handle");
    check(other->resolve(first[0].handle) == std::unexpected(ErrorCode::stale_handle), "Foreign handle accepted");
    check(tree->resolve({}) == std::unexpected(ErrorCode::stale_handle), "Default handle accepted");

    const std::array<ComponentSpec, 5> reordered{{
        {std::nullopt, 1, 0, false}, {0, 2, 20}, {0, 2, 10}, {1, 3, 200}, {2, 3, 100},
    }};
    check(tree->commit(reordered) == 2, "Reorder did not publish");
    const auto next = tree->snapshot().value();
    const std::array<std::size_t, 5> order{0, 2, 1, 4, 3};
    for (std::size_t index = 0; index < order.size(); ++index) {
        check(next.components[index].handle == first[order[index]].handle, "Reorder remounted a live component");
        check(!next.components[index].effectively_visible, "Parent visibility did not propagate");
    }
    check(next.components[4].visible && first[4].effectively_visible && mounted.revision == 1,
          "Local visibility or detached snapshot was mutated");

    auto moved = reordered;
    moved[0].visible = true;
    moved[4].parent_index = 1;
    check(tree->commit(moved) == 3, "Parent change did not publish");
    const auto after_move = tree->snapshot().value();
    check(after_move.components[4].parent == first[2].handle && after_move.components[4].effectively_visible,
          "Moved child did not receive the new parent and visibility");
    check(tree->resolve(first[3].handle) == std::unexpected(ErrorCode::stale_handle), "Moved child's old handle survived");

    moved[1].type = 9;
    check(tree->commit(moved) == 4, "Type replacement did not publish");
    const auto replaced = tree->snapshot().value();
    check(replaced.components[2].handle == first[1].handle && replaced.components[1].type == 9,
          "Unrelated sibling changed on type replacement");
    for (const auto index : {1, 3, 4}) {
        check(tree->resolve(after_move.components[index].handle) == std::unexpected(ErrorCode::stale_handle),
              "Type replacement kept an old generation in its subtree");
    }

    check(tree->commit({}) == 5 && tree->snapshot()->components.empty(), "Empty commit did not unmount");
    check(tree->commit(initial) == 6, "Tree could not remount after empty commit");
    const auto remounted = tree->snapshot().value();
    for (const auto& item : remounted.components)
        check(item.handle.generation() > replaced.components[4].handle.generation(), "Removed generation was reused");
}

void publicationAndReentry() {
    const std::array<ComponentSpec, 5> initial{{
        {std::nullopt, 1, 1}, {0, 2, 2}, {1, 3, 3}, {0, 2, 4}, {0, 2, 5},
    }};
    std::array<int, 6> journal{};
    std::size_t count{};
    bool published{}, nested{}, no_recursion{}, nested_visible{}, child_handle_matches{}, close_visible{}, checking{};
    auto record = [&](int item) noexcept {
        if (count < journal.size()) journal[count] = item;
        ++count;
    };
    auto tree = ComponentTree::create().value();
    check(tree->commit(initial) == 1, "Callback fixture mount failed");
    const auto before = tree->snapshot().value();
    const auto root = before.components[0].handle;
    const auto parent = before.components[1].handle;
    const auto child = before.components[2].handle;
    const auto remove_first = before.components[3].handle;
    const auto keep = before.components[4].handle;
    check(tree->onUnmount(remove_first, [&, remove_first, parent, child, keep](ComponentHandle retired) noexcept {
        record(1);
        if (!checking) return;
        const auto view = tree->snapshot();
        published = retired == remove_first && view && view->revision == 2 && view->components.size() == 2 &&
            tree->resolve(parent) == std::unexpected(ErrorCode::stale_handle) &&
            tree->resolve(child) == std::unexpected(ErrorCode::stale_handle) && tree->resolve(keep).has_value();
        nested = tree->commit(std::span(initial).first(1)) == 3;
        no_recursion = count == 1;
    }).has_value(), "Failed to register removal callback");
    check(tree->onUnmount(remove_first, [&](ComponentHandle) noexcept { record(2); }).has_value(),
          "Failed to register second removal callback");
    auto lease = std::make_shared<int>(42);
    const std::weak_ptr<int> retained_by_callback = lease;
    check(tree->onUnmount(child, [&, lease, child, keep](ComponentHandle retired) noexcept {
        record(3);
        child_handle_matches = retired == child && *lease == 42;
        if (!checking) return;
        const auto view = tree->snapshot();
        nested_visible = view && view->revision == 3 && view->components.size() == 1 &&
            tree->resolve(keep) == std::unexpected(ErrorCode::stale_handle);
    }).has_value(), "Failed to register descendant callback");
    lease.reset();
    check(!retained_by_callback.expired(), "Registered callback released its capture early");
    check(tree->onUnmount(parent, [&](ComponentHandle) noexcept { record(4); }).has_value(), "Parent observer failed");
    check(tree->onUnmount(keep, [&](ComponentHandle) noexcept { record(5); }).has_value(), "Nested observer failed");
    check(tree->onUnmount(root, [&](ComponentHandle) noexcept {
        record(6);
        if (!checking) return;
        const auto view = tree->snapshot();
        close_visible = view && view->revision == 4 && view->components.empty() &&
            tree->commit(initial) == std::unexpected(ErrorCode::closed);
    }).has_value(), "Close observer failed");

    const std::array<ComponentSpec, 2> reduced{{initial[0], initial[4]}};
    checking = true;
    const auto revision = tree->commit(reduced);
    checking = false;
    check(revision == 2, "Outer commit returned a nested revision");
    check(published && nested && no_recursion && nested_visible && child_handle_matches,
          "Callback saw uncommitted state or recursively drained the queue");
    check(retained_by_callback.expired() && count == 5, "Notification retained its capture or fired twice");
    check(tree->onUnmount(child, [](auto) {}) == std::unexpected(ErrorCode::stale_handle), "A removed node accepted a callback");
    checking = true;
    const auto closed = tree->close();
    checking = false;
    check(closed.has_value() && tree->close().has_value() && close_visible && count == 6 &&
          journal == std::array{1, 2, 3, 4, 5, 6} && tree->snapshot()->revision == 4,
          "Notification order or idempotent close failed");
    check(tree->onUnmount(root, [](auto) {}) == std::unexpected(ErrorCode::closed), "Closed tree accepted an observer");
}

void teardownDuringCallback() {
    bool released{}, root_notified{}, armed{};
    auto tree = ComponentTree::create().value();
    const std::array<ComponentSpec, 2> input{{{std::nullopt, 1, 0}, {0, 2, 1}}};
    check(tree->commit(input) == 1, "Teardown fixture mount failed");
    const auto mounted = tree->snapshot().value();
    check(tree->onUnmount(mounted.components[0].handle, [&](ComponentHandle) noexcept {
        root_notified = released && !tree;
    }).has_value(), "Teardown root observer failed");
    check(tree->onUnmount(mounted.components[1].handle, [&](ComponentHandle) noexcept {
        if (!armed) return;
        tree.reset();
        released = true;
    }).has_value(), "Teardown child observer failed");
    auto* active = tree.get();
    armed = true;
    const auto revised = active->commit(std::span(input).first(1));
    armed = false;
    check(revised == 2 && released && root_notified && !tree,
          "Destroying the owner interrupted callback delivery or invalidated the running commit");
}

class FailingResource final : public std::pmr::memory_resource {
public:
    std::optional<std::size_t> budget;
    std::size_t live{};

private:
    void* do_allocate(std::size_t bytes, std::size_t alignment) override {
        if (budget) {
            if (*budget == 0) throw std::bad_alloc();
            --*budget;
        }
        auto* memory = std::pmr::new_delete_resource()->allocate(bytes, alignment);
        ++live;
        return memory;
    }

    void do_deallocate(void* memory, std::size_t bytes, std::size_t alignment) override {
        --live;
        std::pmr::new_delete_resource()->deallocate(memory, bytes, alignment);
    }

    bool do_is_equal(const std::pmr::memory_resource& other) const noexcept override { return this == &other; }
};

void rejectionAndRollback() {
    FailingResource resource;
    int stops{};
    resource.budget = 0;
    check(ComponentTree::create(resource) == std::unexpected(ErrorCode::out_of_memory), "Creation OOM was not reported");
    resource.budget.reset();
    auto tree = ComponentTree::create(resource).value();
    const std::array<ComponentSpec, 3> input{{{std::nullopt, 1, 0}, {0, 2, 1}, {0, 2, 2}}};
    check(tree->commit(input) == 1, "Rollback fixture mount failed");
    const auto mounted = tree->snapshot().value();
    const auto removed = mounted.components[1].handle;
    const auto retained = mounted.components[2].handle;
    check(tree->onUnmount(removed, {}) == std::unexpected(ErrorCode::invalid_argument), "Empty callback accepted");
    const auto without_listener = resource.live;
    resource.budget = 0;
    check(tree->onUnmount(removed, [&](auto) { ++stops; }) == std::unexpected(ErrorCode::out_of_memory) &&
          resource.live == without_listener, "Listener allocation failed without cleanup");
    resource.budget.reset();
    check(tree->onUnmount(removed, [&](auto) noexcept { ++stops; }).has_value(), "Removal observer could not recover");

    const auto baseline = resource.live;
    auto invalid = input;
    invalid[2].type = 3;
    invalid[2].key = invalid[1].key;
    check(tree->commit(invalid) == std::unexpected(ErrorCode::invalid_argument), "Cross-type duplicate sibling key accepted");
    invalid[2].key = 7;
    invalid[2].parent_index = 2;
    check(tree->commit(invalid) == std::unexpected(ErrorCode::invalid_argument), "Self parent accepted");
    invalid[2].parent_index.reset();
    check(tree->commit(invalid) == std::unexpected(ErrorCode::invalid_argument), "Multiple roots accepted");
    invalid[2].parent_index = 9;
    check(tree->commit(invalid) == std::unexpected(ErrorCode::invalid_argument), "Out-of-range parent accepted");
    invalid = input;
    invalid[0].type = 0;
    check(tree->commit(invalid) == std::unexpected(ErrorCode::invalid_argument), "Invalid type accepted");
    check(tree->snapshot()->revision == 1 && stops == 0 && resource.live == baseline, "Invalid commit damaged live state");

    bool rejected_from_worker{};
    std::thread worker([&] {
        rejected_from_worker = tree->commit(input) == std::unexpected(ErrorCode::wrong_thread) &&
            tree->snapshot() == std::unexpected(ErrorCode::wrong_thread) &&
            tree->resolve(removed) == std::unexpected(ErrorCode::wrong_thread) &&
            tree->onUnmount(removed, [](auto) {}) == std::unexpected(ErrorCode::wrong_thread) &&
            tree->close() == std::unexpected(ErrorCode::wrong_thread);
    });
    worker.join();
    check(rejected_from_worker && tree->snapshot()->revision == 1, "Worker call changed an owned tree");

    const std::array<ComponentSpec, 3> replacement{{input[0], input[2], {1, 3, 3}}};
    std::size_t failure_count{};
    for (std::size_t budget = 0; budget < 40; ++budget) {
        resource.budget = budget;
        const auto updated = tree->commit(replacement);
        resource.budget.reset();
        if (updated) break;
        ++failure_count;
        check(updated == std::unexpected(ErrorCode::out_of_memory) && tree->snapshot()->revision == 1 &&
              tree->resolve(removed).has_value() && stops == 0 && resource.live == baseline,
              "Staging OOM changed handles, revision, callback registration or allocation ownership");
    }
    const auto recovered = tree->snapshot().value();
    check(failure_count > 3 && recovered.revision == 2 && stops == 1 && recovered.components[1].handle == retained &&
          recovered.components[2].handle.generation() == retained.generation() + 1,
          "Successful retry leaked generations or did not retire the staged removal");
    resource.budget = 0;
    check(tree->close().has_value(), "Close allocated memory");
    tree.reset();
    check(resource.live == 0, "Resource still has allocations after tree destruction");
}
} // namespace

int main() {
#if defined(_MSC_VER) && defined(_DEBUG)
    _CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_FILE);
    _CrtSetReportFile(_CRT_ASSERT, _CRTDBG_FILE_STDERR);
    _set_abort_behavior(_WRITE_ABORT_MSG, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
#endif
    try {
        identityAndVisibility();
        publicationAndReentry();
        teardownDuringCallback();
        rejectionAndRollback();
    } catch (const std::exception& failure) {
        std::cerr << failure.what() << '\n';
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}

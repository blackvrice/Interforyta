#include <graphics-ui/core/component_tree.hpp>

#include <atomic>
#include <exception>
#include <limits>
#include <list>
#include <map>
#include <new>
#include <thread>
#include <utility>

namespace graphics_ui::core {
namespace {
constexpr auto serial_limit = std::numeric_limits<std::uint64_t>::max();
std::atomic<std::uint64_t> last_owner{};

std::uint64_t allocateOwner() noexcept {
    auto current = last_owner.load(std::memory_order_relaxed);
    while (current != serial_limit) {
        if (last_owner.compare_exchange_weak(current, current + 1, std::memory_order_relaxed))
            return current + 1;
    }
    return 0;
}
} // namespace

struct ComponentTree::State {
    using Slot = std::pair<std::uint64_t, ComponentKey>;

    struct Tree {
        explicit Tree(std::pmr::memory_resource& resource)
            // An empty sized vector uses the throwing constructor even in MSVC Debug,
            // where allocating the iterator proxy can fail through this resource.
            : components(std::size_t{0}, &resource), by_slot(&resource), by_generation(&resource) {}

        void swap(Tree& other) noexcept {
            components.swap(other.components);
            by_slot.swap(other.by_slot);
            by_generation.swap(other.by_generation);
        }

        std::pmr::vector<ComponentInfo> components;
        std::pmr::map<Slot, std::size_t> by_slot;
        std::pmr::map<std::uint64_t, std::size_t> by_generation;
    };

    struct Notification {
        ComponentHandle handle;
        UnmountCallback callback;
    };
    using Notifications = std::pmr::list<Notification>;

    State(std::uint64_t owner_id, std::pmr::memory_resource& allocator)
        : owner(owner_id), resource(allocator), tree(std::in_place, allocator), listeners(&allocator), pending(&allocator) {}

    [[nodiscard]] bool onOwnerThread() const noexcept { return thread == std::this_thread::get_id(); }

    [[nodiscard]] const ComponentInfo* find(ComponentHandle handle) const noexcept {
        if (!tree || handle.owner_ != owner) return nullptr;
        const auto found = tree->by_generation.find(handle.generation());
        return found == tree->by_generation.end() ? nullptr : &tree->components[found->second];
    }

    [[nodiscard]] Result<std::uint64_t> publish(std::span<const ComponentSpec> input) {
        auto& current = *tree;
        // Reserve a distinct final revision for close(), which cannot fail or allocate.
        if (revision == serial_limit - 1 || input.size() > current.components.max_size())
            return std::unexpected(ErrorCode::limit_exceeded);

        auto next_generation = generation;
        Tree next(resource);
        next.components.reserve(input.size());
        for (std::size_t index = 0; index < input.size(); ++index) {
            const auto& spec = input[index];
            if (spec.type == 0 || spec.parent_index.has_value() != (index != 0) ||
                (spec.parent_index && *spec.parent_index >= index))
                return std::unexpected(ErrorCode::invalid_argument);

            std::optional<ComponentHandle> parent;
            bool effectively_visible = spec.visible;
            if (spec.parent_index) {
                const auto& parent_info = next.components[*spec.parent_index];
                parent = parent_info.handle;
                effectively_visible = effectively_visible && parent_info.effectively_visible;
            }

            const Slot slot{parent ? parent->generation() : 0, spec.key};
            if (!next.by_slot.emplace(slot, index).second)
                return std::unexpected(ErrorCode::invalid_argument);

            ComponentHandle handle;
            const auto previous = current.by_slot.find(slot);
            if (previous != current.by_slot.end() && current.components[previous->second].type == spec.type) {
                handle = current.components[previous->second].handle;
            } else {
                if (next_generation == serial_limit) return std::unexpected(ErrorCode::limit_exceeded);
                handle = ComponentHandle(owner, ++next_generation);
            }
            next.components.push_back({handle, parent, spec.type, spec.key, spec.visible, effectively_visible});
            next.by_generation.emplace(handle.generation(), index);
        }

        // Queue all removed generations before invoking any user callback. Reverse input
        // order guarantees descendants are notified before their removed ancestors.
        for (auto previous = current.components.rbegin(); previous != current.components.rend(); ++previous) {
            const auto removed = previous->handle.generation();
            if (!next.by_generation.contains(removed)) retire(removed);
        }
        current.swap(next);
        generation = next_generation;
        return ++revision;
    }

    void retire(std::uint64_t removed) noexcept {
        const auto found = listeners.find(removed);
        if (found == listeners.end()) return;
        pending.splice(pending.end(), found->second);
        listeners.erase(found);
    }

    void drain() noexcept {
        // A nested commit publishes its own revision and appends notifications here.
        // Keep the running callback alive even if it deletes its owner.
        if (draining) return;
        draining = true;
        while (!pending.empty()) {
            auto notification = std::move(pending.front());
            pending.pop_front();
            notification.callback(notification.handle);
        }
        draining = false;
    }

    void close() noexcept {
        if (!tree) return;
        ++revision;
        for (auto previous = tree->components.rbegin(); previous != tree->components.rend(); ++previous)
            retire(previous->handle.generation());
        tree.reset();
        drain();
    }

    const std::uint64_t owner;
    const std::thread::id thread = std::this_thread::get_id();
    std::pmr::memory_resource& resource;
    std::optional<Tree> tree;
    std::pmr::map<std::uint64_t, Notifications> listeners;
    Notifications pending;
    std::uint64_t generation{};
    std::uint64_t revision{};
    bool draining{};
};

ComponentTree::ComponentTree(std::shared_ptr<State> state) noexcept : state_(std::move(state)) {}

Result<std::unique_ptr<ComponentTree>> ComponentTree::create(std::pmr::memory_resource& resource) {
    const auto owner = allocateOwner();
    if (owner == 0) return std::unexpected(ErrorCode::limit_exceeded);
    try {
        auto state = std::allocate_shared<State>(std::pmr::polymorphic_allocator<State>(&resource), owner, resource);
        return std::unique_ptr<ComponentTree>(new ComponentTree(std::move(state)));
    } catch (const std::bad_alloc&) {
        return std::unexpected(ErrorCode::out_of_memory);
    }
}

ComponentTree::~ComponentTree() noexcept {
    if (!state_->onOwnerThread()) std::terminate();
    state_->close();
}

Result<std::uint64_t> ComponentTree::commit(std::span<const ComponentSpec> components) {
    const auto state = state_;
    if (!state->onOwnerThread()) return std::unexpected(ErrorCode::wrong_thread);
    if (!state->tree) return std::unexpected(ErrorCode::closed);
    try {
        const auto revision = state->publish(components);
        if (revision) state->drain();
        return revision;
    } catch (const std::bad_alloc&) {
        return std::unexpected(ErrorCode::out_of_memory);
    }
}

Result<ComponentSnapshot> ComponentTree::snapshot() const {
    if (!state_->onOwnerThread()) return std::unexpected(ErrorCode::wrong_thread);
    try {
        if (!state_->tree) return ComponentSnapshot{state_->revision, {}};
        const auto& components = state_->tree->components;
        return ComponentSnapshot{state_->revision, {components.begin(), components.end()}};
    } catch (const std::bad_alloc&) {
        return std::unexpected(ErrorCode::out_of_memory);
    }
}

Result<ComponentInfo> ComponentTree::resolve(ComponentHandle handle) const noexcept {
    if (!state_->onOwnerThread()) return std::unexpected(ErrorCode::wrong_thread);
    const auto* component = state_->find(handle);
    if (!component) return std::unexpected(ErrorCode::stale_handle);
    return *component;
}

Result<void> ComponentTree::onUnmount(ComponentHandle handle, UnmountCallback callback) {
    const auto state = state_;
    if (!state->onOwnerThread()) return std::unexpected(ErrorCode::wrong_thread);
    if (!state->tree) return std::unexpected(ErrorCode::closed);
    if (!callback) return std::unexpected(ErrorCode::invalid_argument);
    if (!state->find(handle)) return std::unexpected(ErrorCode::stale_handle);
    try {
        State::Notifications staged(&state->resource);
        staged.push_back({handle, std::move(callback)});
        auto& listeners = state->listeners.try_emplace(handle.generation()).first->second;
        listeners.splice(listeners.end(), staged);
        return {};
    } catch (const std::bad_alloc&) {
        return std::unexpected(ErrorCode::out_of_memory);
    }
}

Result<void> ComponentTree::close() noexcept {
    const auto state = state_;
    if (!state->onOwnerThread()) return std::unexpected(ErrorCode::wrong_thread);
    state->close();
    return {};
}

} // namespace graphics_ui::core

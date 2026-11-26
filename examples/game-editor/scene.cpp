#include "scene.hpp"

#include <graphics-ui/core/text.hpp>

#include <algorithm>
#include <limits>
#include <utility>

namespace graphics_ui::example::game_editor {
namespace {
constexpr std::size_t depth_limit = 32;
constexpr std::size_t entity_limit = 16'384;
}

std::string_view title(Kind kind) noexcept {
    switch (kind) {
    case Kind::group: return "Group";
    case Kind::mesh: return "Mesh";
    case Kind::light: return "Light";
    case Kind::camera: return "Camera";
    }
    return {};
}

std::string_view title(Action action) noexcept {
    switch (action) {
    case Action::select: return "Selected";
    case Action::create: return "Created";
    case Action::position: return "Changed position of";
    case Action::visibility: return "Changed visibility of";
    case Action::asset: return "Assigned an asset to";
    case Action::reparent: return "Reparented";
    case Action::erase: return "Deleted subtree";
    }
    return {};
}

std::string_view message(EditError error) noexcept {
    switch (error) {
    case EditError::missing_entity: return "The entity no longer exists";
    case EditError::missing_asset: return "The asset does not exist";
    case EditError::root_locked: return "The scene root is read-only";
    case EditError::incompatible_asset: return "Choose an asset of the same kind";
    case EditError::cycle: return "An entity cannot contain itself or an ancestor";
    case EditError::limit: return "The edit would exceed a scene limit";
    case EditError::invalid_entity: return "The entity needs a name and a valid kind";
    }
    return {};
}

Scene::Scene(std::vector<Asset> assets) : catalog(std::move(assets)) {
    nodes.emplace(scene_root, Entity{scene_root, 0, Kind::group, "Workshop", {}});
}

const Entity* Scene::find(EntityId id) const {
    const auto found = nodes.find(id);
    return found == nodes.end() ? nullptr : &found->second;
}

const Asset* Scene::asset(AssetId id) const {
    return id && id <= catalog.size() ? &catalog[id - 1] : nullptr;
}

std::optional<std::size_t> Scene::distance(EntityId child, EntityId ancestor) const {
    std::size_t depth{};
    for (auto node = find(child); node; node = find(node->parent), ++depth) {
        if (node->id == ancestor) return depth;
    }
    return {};
}

std::optional<WorldState> Scene::world(EntityId id) const {
    auto node = find(id);
    if (!node) return {};
    WorldState state;
    for (; node; node = find(node->parent)) {
        for (std::size_t axis = 0; axis < state.position.size(); ++axis) state.position[axis] += node->position[axis];
        state.visible = state.visible && node->enabled;
    }
    return state;
}

EditResult<Entity*> Scene::editable(EntityId id) {
    const auto found = nodes.find(id);
    if (found == nodes.end()) return std::unexpected(EditError::missing_entity);
    if (id == scene_root) return std::unexpected(EditError::root_locked);
    return &found->second;
}

EditResult<void> Scene::validateAsset(Kind kind, AssetId id) const {
    const auto* source = asset(id);
    if (!source) return std::unexpected(EditError::missing_asset);
    if (kind == Kind::group || source->kind != kind) return std::unexpected(EditError::incompatible_asset);
    return {};
}

void Scene::publish(Action action, const Entity& entity) {
    history.push_back({version + 1, action, entity.id, entity.name});
    if (history.size() > console_limit) history.pop_front();
    ++version;
}

EditResult<EntityId> Scene::create(EntityId parent, Kind kind, std::string name, std::optional<AssetId> source) {
    const auto parent_depth = distance(parent, scene_root);
    if (!parent_depth) return std::unexpected(EditError::missing_entity);
    if (*parent_depth >= depth_limit || nodes.size() >= entity_limit || last_id == std::numeric_limits<EntityId>::max())
        return std::unexpected(EditError::limit);
    if (name.empty() || name.size() > 128 || title(kind).empty() || !core::textBoundaries(name))
        return std::unexpected(EditError::invalid_entity);
    if (source) {
        if (const auto valid = validateAsset(kind, *source); !valid) return std::unexpected(valid.error());
    }
    const auto id = last_id + 1;
    const auto inserted = nodes.emplace(id, Entity{id, parent, kind, std::move(name), source}).first;
    try {
        publish(Action::create, inserted->second);
    } catch (...) {
        nodes.erase(inserted);
        throw;
    }
    last_id = selected = id;
    structure_version = version;
    return id;
}

EditResult<void> Scene::select(EntityId id) {
    const auto* node = find(id);
    if (!node) return std::unexpected(EditError::missing_entity);
    if (selected == id) return {};
    publish(Action::select, *node);
    selected = id;
    return {};
}

EditResult<void> Scene::setPosition(EntityId id, Position position) {
    const auto node = editable(id);
    if (!node) return std::unexpected(node.error());
    if (std::ranges::any_of(position, [](int component) { return component < -position_limit || component > position_limit; }))
        return std::unexpected(EditError::limit);
    if ((*node)->position == position) return {};
    publish(Action::position, **node);
    (*node)->position = position;
    return {};
}

EditResult<void> Scene::setEnabled(EntityId id, bool enabled) {
    const auto node = editable(id);
    if (!node) return std::unexpected(node.error());
    if ((*node)->enabled == enabled) return {};
    publish(Action::visibility, **node);
    (*node)->enabled = enabled;
    return {};
}

EditResult<void> Scene::assign(EntityId id, AssetId source) {
    const auto node = editable(id);
    if (!node) return std::unexpected(node.error());
    if (const auto valid = validateAsset((*node)->kind, source); !valid) return valid;
    if ((*node)->asset == source) return {};
    publish(Action::asset, **node);
    (*node)->asset = source;
    return {};
}

EditResult<void> Scene::reparent(EntityId id, EntityId parent) {
    const auto node = editable(id);
    if (!node) return std::unexpected(node.error());
    const auto parent_depth = distance(parent, scene_root);
    if (!parent_depth) return std::unexpected(EditError::missing_entity);
    if ((*node)->parent == parent) return {};
    if (distance(parent, id)) return std::unexpected(EditError::cycle);
    for (const auto& [key, item] : nodes) {
        if (const auto child_depth = distance(key, id); child_depth && *parent_depth + 1 + *child_depth > depth_limit)
            return std::unexpected(EditError::limit);
    }
    publish(Action::reparent, **node);
    (*node)->parent = parent;
    structure_version = version;
    return {};
}

EditResult<void> Scene::erase(EntityId id) {
    const auto node = editable(id);
    if (!node) return std::unexpected(node.error());
    std::vector<EntityId> removed;
    for (const auto& [key, item] : nodes) {
        if (distance(key, id)) removed.push_back(key);
    }
    const auto fallback = (*node)->parent;
    publish(Action::erase, **node);
    if (std::binary_search(removed.begin(), removed.end(), selected)) selected = fallback;
    for (const auto key : removed) nodes.erase(key);
    structure_version = version;
    return {};
}

} // namespace graphics_ui::example::game_editor

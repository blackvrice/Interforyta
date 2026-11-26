#pragma once

#include <array>
#include <cstdint>
#include <deque>
#include <expected>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace graphics_ui::example::game_editor {

using EntityId = std::uint64_t;
using AssetId = std::uint32_t;
inline constexpr EntityId scene_root = 1;
inline constexpr int position_limit = 4096;
inline constexpr std::size_t console_limit = 128;

enum class Kind { group, mesh, light, camera };
enum class Action { select, create, position, visibility, asset, reparent, erase };
enum class EditError { missing_entity, missing_asset, root_locked, incompatible_asset, cycle, limit, invalid_entity };

template<class T>
using EditResult = std::expected<T, EditError>;

struct Asset {
    std::string name;
    Kind kind;
    std::array<std::uint8_t, 3> tint;
};

using Position = std::array<int, 3>;

struct Entity {
    EntityId id;
    EntityId parent;
    Kind kind;
    std::string name;
    std::optional<AssetId> asset;
    Position position{};
    bool enabled = true;
};

struct Activity {
    std::uint64_t revision;
    Action action;
    EntityId entity;
    std::string name;
};

struct WorldState {
    Position position{};
    bool visible = true;
};

[[nodiscard]] std::string_view title(Kind kind) noexcept;
[[nodiscard]] std::string_view title(Action action) noexcept;
[[nodiscard]] std::string_view message(EditError error) noexcept;

class Scene {
public:
    explicit Scene(std::vector<Asset> assets);

    [[nodiscard]] const std::map<EntityId, Entity>& entities() const { return nodes; }
    [[nodiscard]] const std::deque<Activity>& console() const { return history; }
    [[nodiscard]] std::span<const Asset> assets() const { return catalog; }
    [[nodiscard]] const Entity* find(EntityId id) const;
    [[nodiscard]] const Asset* asset(AssetId id) const;
    [[nodiscard]] EntityId selection() const { return selected; }
    [[nodiscard]] std::uint64_t revision() const { return version; }
    [[nodiscard]] std::uint64_t structureRevision() const { return structure_version; }
    [[nodiscard]] std::optional<WorldState> world(EntityId id) const;

    [[nodiscard]] EditResult<EntityId> create(EntityId parent, Kind kind, std::string name, std::optional<AssetId> asset = {});
    [[nodiscard]] EditResult<void> select(EntityId id);
    [[nodiscard]] EditResult<void> setPosition(EntityId id, Position position);
    [[nodiscard]] EditResult<void> setEnabled(EntityId id, bool enabled);
    [[nodiscard]] EditResult<void> assign(EntityId id, AssetId asset);
    [[nodiscard]] EditResult<void> reparent(EntityId id, EntityId parent);
    [[nodiscard]] EditResult<void> erase(EntityId id);

private:
    [[nodiscard]] std::optional<std::size_t> distance(EntityId child, EntityId ancestor) const;
    [[nodiscard]] EditResult<Entity*> editable(EntityId id);
    [[nodiscard]] EditResult<void> validateAsset(Kind kind, AssetId id) const;
    void publish(Action action, const Entity& entity);

    std::vector<Asset> catalog;
    std::map<EntityId, Entity> nodes;
    std::deque<Activity> history;
    EntityId selected = scene_root, last_id = scene_root;
    std::uint64_t version{}, structure_version{};
};

} // namespace graphics_ui::example::game_editor

#pragma once

#include "../docking/workspace.hpp"
#include "scene.hpp"

#include <graphics-ui/core/data_views.hpp>

namespace graphics_ui::example::game_editor {

inline constexpr DockPaneId hierarchy_pane = 1, scene_pane = 2, properties_pane = 3, assets_pane = 4, log_pane = 5, graph_pane = 6;
inline constexpr std::array game_panes{hierarchy_pane, scene_pane, properties_pane, assets_pane, log_pane};
inline constexpr std::array game_labels{L"Hierarchy", L"Scene", L"Inspector", L"Assets", L"Console"};
inline constexpr std::array graph_panes{hierarchy_pane, scene_pane, properties_pane, assets_pane, log_pane, graph_pane};
inline constexpr std::array graph_labels{L"Hierarchy", L"Scene", L"Inspector", L"Assets", L"Console", L"Node Graph"};

inline constexpr EntityId stage = 2, props = 3, beacon = 4, crate = 5, camera = 6, lamp = 7;

[[nodiscard]] docking::Workspace makeWorkspace(bool with_graph = false);
[[nodiscard]] Scene makeScene();

class Session {
public:
    explicit Session(Scene initial = makeScene());

    [[nodiscard]] const Scene& scene() const { return document; }
    [[nodiscard]] std::string_view status() const { return feedback; }

    template<class Edit>
    auto edit(Edit&& operation) {
        auto result = operation(document);
        if (result) {
            synchronize();
            feedback = {};
        } else {
            feedback = message(result.error());
        }
        return result;
    }

    void revealSelection();
    void refresh() { synchronize(); }
    [[nodiscard]] EditResult<EntityId> createAsset();
    [[nodiscard]] EditResult<void> assignAsset();

    TreeView hierarchy;
    ListView asset_rows, log_rows;

private:
    void synchronize();

    Scene document;
    std::uint64_t scene_revision{}, structure_revision{};
    bool initialized{};
    std::string_view feedback;
};

struct Marker {
    EntityId entity;
    LayoutRect bounds;
    std::array<std::uint8_t, 3> tint;
};

[[nodiscard]] std::vector<Marker> sceneMarkers(const Scene& scene, LayoutRect viewport);
[[nodiscard]] std::optional<EntityId> pickMarker(std::span<const Marker> markers, LayoutPoint point);

} // namespace graphics_ui::example::game_editor

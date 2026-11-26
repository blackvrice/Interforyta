#include "project.hpp"

#include <numeric>

namespace graphics_ui::example::game_editor {

docking::Workspace makeWorkspace(bool with_graph) {
    const auto catalog = with_graph ? std::span<const DockPaneId>(graph_panes) : std::span<const DockPaneId>(game_panes);
    docking::Workspace work(catalog, {1100, 720});
    work.dock(log_pane, scene_pane, DockSide::bottom);
    work.dock(hierarchy_pane, scene_pane, DockSide::left);
    work.dock(properties_pane, scene_pane, DockSide::right);
    work.dock(assets_pane, log_pane, DockSide::left);
    if (with_graph) work.dock(graph_pane, log_pane, DockSide::tab_after);
    work.resizeDivider(0, .67);
    work.resizeDivider(1, .24);
    work.resizeDivider(2, .66);
    work.resizeDivider(3, .42);
    work.select(scene_pane);
    return work;
}

Scene makeScene() {
    Scene model({{"Beacon mesh", Kind::mesh, {79, 191, 222}}, {"Cargo crate", Kind::mesh, {223, 161, 97}},
                 {"Signal marker", Kind::mesh, {176, 145, 228}}, {"Area light", Kind::light, {234, 210, 98}},
                 {"Game camera", Kind::camera, {119, 189, 128}}});
    const auto add = [&](EntityId id, EntityId parent, Kind kind, std::string name, std::optional<AssetId> asset, Position position) {
        const auto created = model.create(parent, kind, std::move(name), asset);
        require(created == id && model.setPosition(id, position).has_value(), "Seed the scene document");
    };
    add(stage, scene_root, Kind::group, "Stage", {}, {});
    add(props, scene_root, Kind::group, "Props", {}, {1, 0, 0});
    add(beacon, stage, Kind::mesh, "Beacon", AssetId{1}, {-5, 3, 0});
    add(crate, props, Kind::mesh, "Crate", AssetId{2}, {4, -2, 0});
    add(camera, scene_root, Kind::camera, "Main Camera", AssetId{5}, {-5, -4, 1});
    add(lamp, stage, Kind::light, "Fill Light", AssetId{4}, {5, 4, 0});
    require(model.select(beacon).has_value(), "Select the initial scene entity");
    return model;
}

Session::Session(Scene initial) : document(std::move(initial)) {
    std::vector<ListItemKey> keys(document.assets().size());
    std::iota(keys.begin(), keys.end(), ListItemKey{1});
    checked(asset_rows.setItems(keys), "Publish asset catalog");
    if (!keys.empty()) checked(asset_rows.select(keys.front()), "Select the first asset");
    synchronize();
}

void Session::revealSelection() {
    const auto id = document.selection();
    std::vector<EntityId> parents;
    for (auto next = document.find(id); next && next->parent; next = document.find(next->parent))
        parents.push_back(next->parent);
    for (auto parent = parents.rbegin(); parent != parents.rend(); ++parent)
        checked(hierarchy.setExpanded(*parent, true), "Reveal the selected entity's ancestors");
    checked(hierarchy.select(id), "Synchronize hierarchy selection");
    checked(hierarchy.reveal(id), "Scroll to the selected entity");
}

void Session::synchronize() {
    const auto changed_structure = !initialized || structure_revision != document.structureRevision();
    if (changed_structure) {
        std::vector<TreeItem> items;
        items.reserve(document.entities().size());
        for (const auto& [id, entity] : document.entities())
            items.push_back({id, entity.parent ? std::optional<ListItemKey>{entity.parent} : std::nullopt, entity.name});
        checked(hierarchy.setModel(items), "Publish the scene hierarchy");
    }
    if (changed_structure || hierarchy.selection() != document.selection()) revealSelection();
    if (!initialized || scene_revision != document.revision()) {
        std::vector<ListItemKey> keys;
        keys.reserve(document.console().size());
        for (const auto& item : document.console()) keys.push_back(item.revision);
        checked(log_rows.setItems(keys), "Publish current console entries");
        if (!keys.empty()) checked(log_rows.reveal(keys.back()), "Follow the latest scene edit");
    }
    structure_revision = document.structureRevision();
    scene_revision = document.revision();
    initialized = true;
}

EditResult<EntityId> Session::createAsset() {
    return edit([&](Scene& model) -> EditResult<EntityId> {
        const auto child_asset = asset_rows.selection();
        if (!child_asset || *child_asset > model.assets().size()) return std::unexpected(EditError::missing_asset);
        const auto asset_id = static_cast<AssetId>(*child_asset);
        const auto* chosen = model.asset(asset_id);
        return model.create(model.selection(), chosen->kind, chosen->name, asset_id);
    });
}

EditResult<void> Session::assignAsset() {
    return edit([&](Scene& model) -> EditResult<void> {
        const auto source = asset_rows.selection();
        if (!source || *source > model.assets().size()) return std::unexpected(EditError::missing_asset);
        return model.assign(model.selection(), static_cast<AssetId>(*source));
    });
}

std::vector<Marker> sceneMarkers(const Scene& scene, LayoutRect viewport) {
    std::vector<Marker> markers;
    if (viewport.width <= 0 || viewport.height <= 0) return markers;
    const auto center = docking::center(viewport);
    for (const auto& [id, node] : scene.entities()) {
        if (node.kind == Kind::group) continue;
        const auto world = scene.world(id);
        if (!world || !world->visible) continue;
        const double x = center.x + world->position[0] * 16. + world->position[2] * 7.;
        const double y = center.y - world->position[1] * 16. + world->position[2] * 5.;
        if (!docking::contains(viewport, {x, y})) continue;
        const auto* asset = node.asset ? scene.asset(*node.asset) : nullptr;
        markers.push_back({id, {x - 12, y - 12, 24, 24}, asset ? asset->tint : std::array<std::uint8_t, 3>{145, 162, 183}});
    }
    return markers;
}

std::optional<EntityId> pickMarker(std::span<const Marker> markers, LayoutPoint point) {
    for (auto marker = markers.rbegin(); marker != markers.rend(); ++marker) {
        if (docking::contains(marker->bounds, point)) return marker->entity;
    }
    return {};
}

} // namespace graphics_ui::example::game_editor

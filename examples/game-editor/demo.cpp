#include "project.hpp"

#include <chrono>
#include <iostream>

using namespace graphics_ui::example;
using namespace graphics_ui::example::game_editor;

namespace {
void checkRevision(const Session& session, Action action, EntityId entity) {
    const auto& scene = session.scene();
    const auto& latest = scene.console().back();
    require(latest.revision == scene.revision() && latest.action == action && latest.entity == entity,
            "Console does not describe the current scene revision");
    const auto& entries = session.log_rows;
    require(entries.itemCount() == scene.console().size() && entries.itemKey(entries.itemCount() - 1) == latest.revision &&
            session.hierarchy.selection() == scene.selection(), "Projection disagrees with the authoritative scene");
}

void verifyScene() {
    auto work = makeWorkspace();
    require(work.frame.groups.size() == 5 && work.frame.tabs.size() == 5, "Game Editor needs five visible panel groups");
    work.dock(log_pane, assets_pane, DockSide::tab_after);
    const auto archive = work.save();
    auto restored = makeWorkspace();
    checked(restored.restore(archive), "Restore a Game Editor workspace");
    require(restored.save() == archive && restored.frame.focused == log_pane, "Dock state did not round trip");

    Session session;
    const auto& scene = session.scene();
    checked(session.hierarchy.resize({280, 240}, 24), "Size scene hierarchy for projection");
    checked(session.log_rows.resize({320, 120}, 24), "Size console for projection");
    checkRevision(session, Action::select, beacon);
    constexpr LayoutRect viewport{0, 0, 600, 480};
    const auto initial = sceneMarkers(scene, viewport);
    const auto mark = [&](EntityId id) {
        const auto markers = sceneMarkers(scene, viewport);
        const auto found = std::ranges::find(markers, id, &Marker::entity);
        require(found != markers.end(), "Expected scene marker is missing");
        return *found;
    };
    require(initial.size() == 4 && session.hierarchy.rows().indexOf(beacon), "Fixture projections are incomplete");
    checked(session.hierarchy.setExpanded(stage, false), "Collapse Stage");
    require(!session.hierarchy.rows().indexOf(beacon) && scene.selection() == beacon, "Collapse discarded scene selection");
    const auto picked = pickMarker(initial, docking::center(mark(beacon).bounds));
    require(picked == beacon, "Scene pick did not find the original entity");
    session.revealSelection();
    require(session.hierarchy.rows().indexOf(beacon).has_value(), "Scene selection did not reopen its hierarchy path");

    const auto structure = scene.structureRevision();
    checked(session.asset_rows.select(3), "Choose a compatible asset");
    require(session.assignAsset().has_value() && scene.find(beacon)->asset == AssetId{3} && mark(beacon).tint == scene.asset(3)->tint,
            "Asset assignment did not reach the scene viewport");
    checkRevision(session, Action::asset, beacon);
    const auto old_revision = scene.revision();
    checked(session.asset_rows.select(4), "Choose an incompatible asset");
    const auto wrong_asset = session.assignAsset();
    require(!wrong_asset && wrong_asset.error() == EditError::incompatible_asset && scene.revision() == old_revision &&
            scene.find(beacon)->asset == AssetId{3} && !session.status().empty(), "Rejected asset assignment published a change");
    require(session.edit([](Scene& model) { return model.setPosition(stage, {2, 1, 3}); }).has_value() &&
            scene.world(beacon)->position == Position{-3, 4, 3} && scene.structureRevision() == structure,
            "Parent transform changed the hierarchy structure or lost inherited coordinates");
    checkRevision(session, Action::position, stage);
    require(session.edit([](Scene& model) { return model.setEnabled(stage, false); }).has_value() && !scene.world(beacon)->visible &&
            !scene.world(lamp)->visible && sceneMarkers(scene, viewport).size() == 2 && scene.selection() == beacon,
            "Parent visibility lost selection or failed to update its descendants");
    checkRevision(session, Action::visibility, stage);
    require(session.edit([](Scene& model) { return model.setEnabled(stage, true); }).has_value(), "Restore Stage visibility");

    require(session.edit([](Scene& model) { return model.select(props); }).has_value(), "Select a different parent");
    require(session.createAsset() == EntityId{8} && scene.selection() == 8 && scene.find(8)->kind == Kind::light &&
            scene.find(8)->parent == props && scene.find(8)->asset == AssetId{4}, "Asset browser did not create the selected child");
    checkRevision(session, Action::create, 8);
    require(session.edit([](Scene& model) { return model.reparent(8, stage); }).has_value() && scene.find(8)->parent == stage &&
            session.hierarchy.selection() == 8 && scene.world(8)->position == Position{2, 1, 3}, "Reparent did not update the hierarchy and world state");
    checkRevision(session, Action::reparent, 8);
    const auto reparented = scene.revision();
    const auto rejected = session.edit([](Scene& model) { return model.reparent(stage, 8); });
    require(!rejected && rejected.error() == EditError::cycle && scene.revision() == reparented && scene.find(stage)->parent == scene_root &&
            scene.find(8)->parent == stage && scene.selection() == 8, "Cycle rejection corrupted the scene document");
    require(!session.edit([](Scene& model) { return model.reparent(stage, 99); }) &&
            !session.edit([](Scene& model) { return model.setPosition(scene_root, {1, 0, 0}); }) &&
            !session.edit([](Scene& model) { return model.setPosition(8, {position_limit + 1, 0, 0}); }) &&
            !session.edit([](Scene& model) { return model.create(scene_root, Kind::group, std::string(1, '\xFF')); }) &&
            scene.revision() == reparented, "Invalid scene edit changed the active revision");

    require(session.edit([](Scene& model) { return model.erase(stage); }).has_value() && !scene.find(stage) && !scene.find(beacon) &&
            !scene.find(lamp) && !scene.find(8) && scene.find(crate) && scene.selection() == scene_root &&
            !session.hierarchy.rows().indexOf(8), "Deleting a selected descendant did not remove the entire subtree and repair selection");
    checkRevision(session, Action::erase, stage);
    require(session.edit([](Scene& model) { return model.create(scene_root, Kind::group, "다음 그룹"); }) == EntityId{9},
            "Unicode entity creation or stable ID monotonicity failed");
    require(!session.edit([](Scene& model) { return model.select(8); }) && scene.selection() == 9, "A deleted entity could still be selected");

    for (unsigned count = 0; count < 256; ++count) {
        require(session.edit([&](Scene& model) { return model.setPosition(9, {static_cast<int>(count + 1), 0, 0}); }).has_value(), "Apply a sequence of inspector edits");
    }
    require(scene.console().size() == console_limit && session.log_rows.itemCount() == console_limit &&
            session.log_rows.itemKey(0) == scene.revision() - console_limit + 1 && scene.console().back().revision == scene.revision(),
            "Bounded console retained stale entries or lost the current revision");
    checkRevision(session, Action::position, 9);
}

void verifyDepth() {
    Scene chain(std::vector<Asset>{});
    auto parent = scene_root;
    for (std::size_t depth = 0; depth < 32; ++depth) {
        const auto node = chain.create(parent, Kind::group, "Nested");
        require(node.has_value(), "Valid hierarchy depth was rejected");
        parent = *node;
    }
    const auto branch = chain.create(scene_root, Kind::group, "Branch").value();
    const auto child = chain.create(branch, Kind::group, "Child").value();
    const auto before = chain.revision();
    require(!chain.create(parent, Kind::group, "Too deep") && !chain.reparent(branch, parent) &&
            chain.revision() == before && chain.find(child)->parent == branch, "Hierarchy depth rejection corrupted a branch");
}

void verifyLargeHierarchy() {
    using Clock = std::chrono::steady_clock;
    const auto milliseconds = [](Clock::time_point start) { return std::chrono::duration<double, std::milli>(Clock::now() - start).count(); };
    constexpr std::size_t leaves = 8'192, windows = 2'048;
    Scene scene({{"Model", Kind::mesh, {140, 160, 180}}});
    const auto begin = Clock::now();
    const auto group = scene.create(scene_root, Kind::group, "Large group").value();
    for (std::size_t index = 0; index < leaves; ++index)
        require(scene.create(group, Kind::mesh, "Object", AssetId{1}) == EntityId{index + 3}, "Seed large scene with stable IDs");
    const auto seed_ms = milliseconds(begin);
    const auto project_begin = Clock::now();
    Session session(std::move(scene));
    checked(session.hierarchy.resize({260, 240}, 24), "Size large hierarchy");
    const auto projection_ms = milliseconds(project_begin);
    require(session.hierarchy.rows().itemCount() == leaves + 2 && session.hierarchy.selection() == leaves + 2,
            "Large hierarchy did not expand the selected path");
    std::size_t max_visible{};
    const auto scroll_begin = Clock::now();
    for (std::size_t index = 0; index < windows; ++index) {
        const auto first = (index * 83) % (leaves - 10);
        checked(session.hierarchy.scrollTo(static_cast<double>(first * 24)), "Scroll large hierarchy");
        const auto range = session.hierarchy.rows().visibleRange();
        require(range.first == first && range.past == first + 10, "Virtual hierarchy returned extra or missing rows");
        for (auto row = range.first; row < range.past; ++row) {
            const auto item = session.hierarchy.visibleRow(row);
            require(item && item->row.key == row + 1 && item->depth == std::min(row, std::size_t{2}), "Virtualized hierarchy row differs from the independent reference");
        }
        max_visible = std::max(max_visible, range.past - range.first);
    }
    const auto scroll_ms = milliseconds(scroll_begin);
    const auto target = session.scene().selection();
    require(session.edit([&](Scene& model) { return model.reparent(target, scene_root); }).has_value() &&
            session.hierarchy.rows().itemCount() == leaves + 2 && session.scene().find(target)->parent == scene_root,
            "Large scene did not publish a structural reparent");
    require(session.edit([&](Scene& model) { return model.erase(group); }).has_value() && session.scene().entities().size() == 2 &&
            session.hierarchy.rows().itemCount() == 2 && session.hierarchy.selection() == target &&
            session.scene().world(target).has_value(), "Large subtree deletion removed the wrong entities or stale rows");
    checkRevision(session, Action::erase, group);
    std::cout << "{\"game_editor_demo\":\"passed\",\"entities\":" << leaves + 2 << ",\"windows\":" << windows
              << ",\"max_visible_rows\":" << max_visible << ",\"console_limit\":" << console_limit
              << ",\"shared_revision\":true,\"cycles_rejected\":true,\"selection_repaired\":true,\"utf8_names\":true,\"seed_ms\":"
              << seed_ms << ",\"projection_ms\":" << projection_ms << ",\"scroll_ms\":" << scroll_ms << "}\n";
}
} // namespace

int main() try {
    verifyScene();
    verifyDepth();
    verifyLargeHierarchy();
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}

#include <graphics-ui/core/multi_selection.hpp>
#include <graphics-ui/core/node_graph.hpp>
#include <graphics-ui/core/overlay.hpp>
#include <graphics-ui/core/property_grid.hpp>
#include <graphics-ui/core/splitter_tabs.hpp>
#include <graphics-ui/core/virtual_canvas.hpp>

#include <array>
#include <iostream>
#include <string>

using namespace graphics_ui::core;

int main() {
    // 1. OverlayManager
    auto overlay = OverlayManager::create();
    const std::array<MenuItem, 1> menu_items{{MenuItem{7, "Run", MenuItemKind::action, true, false, std::nullopt, {}}}};
    if (!overlay || !(*overlay)->openContextMenu({10, 10}, {200, 200}, menu_items) || (*overlay)->depth() != 1) return 1;

    // 2. MultiSelectionModel
    auto sel = MultiSelectionModel::create();
    const std::array<ListItemKey, 5> keys{1, 2, 3, 4, 5};
    if (!sel || !(*sel)->syncProjection(keys, keys) || !(*sel)->selectSingle(2) ||
        !(*sel)->selectRangeTo(4) || (*sel)->selectedCount() != 3) {
        return 2;
    }

    // 3. PropertyGridModel
    const std::array<PropertySchema, 1> schema{{{"title", "Title", "General", PropertyValueKind::text, false, std::nullopt, std::nullopt, 64, {}}}};
    auto pg = PropertyGridModel::create(schema);
    if (!pg || !(*pg)->upsertTarget({1, {{"title", std::string("A")}}}) ||
        !(*pg)->setSelectedTargets(std::array<PropertyTargetId, 1>{1}) ||
        (*pg)->applyWrite(0, {"title", std::string("B")}) != 1) {
        return 3;
    }

    // 4. SplitterModel & TabControlModel
    const std::array<SplitterPaneSpec, 2> panes{{
        {1, 1.0, 40.0, std::nullopt, true, false},
        {2, 1.0, 40.0, std::nullopt, false, false},
    }};
    auto sp = SplitterModel::create(SplitterOrientation::horizontal, panes, 6.0);
    auto tabs = TabControlModel::create();
    if (!sp || !(*sp)->arrange({0, 0, 206, 100}) || !tabs ||
        !(*tabs)->addTab({1, "Main", true, false, false}, true)) {
        return 4;
    }

    // 5. NodeGraphModel
    auto ng = NodeGraphModel::create(256.0);
    if (!ng ||
        !(*ng)->addNode({1, "A", {0, 0, 100, 50}, {{1, GraphPortDirection::output, "f", {100, 25}, 0}}}) ||
        !(*ng)->addNode({2, "B", {160, 0, 100, 50}, {{1, GraphPortDirection::input, "f", {0, 25}, 0}}}) ||
        !(*ng)->addEdge({1, 1, 1, 2, 1}) || (*ng)->edgeCount() != 1) {
        return 5;
    }

    // 6. VirtualCanvasModel (100k rows visible-only)
    auto vc = VirtualCanvasModel::create(256.0);
    if (!vc || !(*vc)->setRowCount(100000, 24.0)) return 6;
    const auto realized = (*vc)->realizeRows({0, 0, 400, 480}, 2);
    if (!realized || realized->rows.empty() || realized->rows.size() > 40) return 6;

    std::cout << "entrypoint_controls PASS (controls=6, virtual_visible=" << realized->rows.size() << ")\n";
    return 0;
}

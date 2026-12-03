// Windows Win32 + D3D12 확장 컨트롤 갤러리 통합 앱 (P12-22: P12 Core 컨트롤 10종 통합)
// MenuBar/Overlay, CommandRegistry/Toolbar/Ribbon/StatusBar, Modal Dialog/Tooltip,
// Drag & Drop, MultiSelection, PropertyGrid, Splitter/TabControl, NodeGraph,
// VirtualCanvas(100k 행), SemanticTree를 단일 D3D12 앱에서 통합 렌더링·검증한다.
#include <graphics-ui/core/command_bars.hpp>
#include <graphics-ui/core/dialog_tooltip.hpp>
#include <graphics-ui/core/drag_drop.hpp>
#include <graphics-ui/core/multi_selection.hpp>
#include <graphics-ui/core/node_graph.hpp>
#include <graphics-ui/core/overlay.hpp>
#include <graphics-ui/core/property_grid.hpp>
#include <graphics-ui/core/render.hpp>
#include <graphics-ui/core/semantic_tree.hpp>
#include <graphics-ui/core/splitter_tabs.hpp>
#include <graphics-ui/core/virtual_canvas.hpp>
#include <graphics-ui/sdk/renderer.hpp>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#undef DrawText

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {

namespace core = graphics_ui::core;
namespace sdk = graphics_ui::sdk;
using Color = core::RenderColor;

constexpr std::uint32_t kDefaultWidth = 1200;
constexpr std::uint32_t kDefaultHeight = 760;
constexpr core::FontId kUiFont = 1;

void require(bool condition, std::string_view message) {
    if (!condition) throw std::runtime_error(std::string(message));
}

template<class T>
T mustCore(core::Result<T> result, std::string_view context) {
    if (!result) throw std::runtime_error(std::string(context) + " (core error)");
    if constexpr (!std::is_void_v<T>) return std::move(*result);
}

template<class T>
T mustSdk(sdk::Result<T> result, std::string_view context) {
    if (!result) throw std::runtime_error(std::string(context) + ": " + result.error().message);
    if constexpr (!std::is_void_v<T>) return std::move(*result);
}

std::size_t countChangedPixels(const sdk::OffscreenImage& a, const sdk::OffscreenImage& b) {
    require(a.width == b.width && a.height == b.height && a.pixels.size() == b.pixels.size(),
            "비교 이미지 크기가 다름");
    std::size_t diff = 0;
    for (std::size_t i = 0; i < a.pixels.size(); ++i) {
        const auto& p = a.pixels[i];
        const auto& q = b.pixels[i];
        if (p.red != q.red || p.green != q.green || p.blue != q.blue || p.alpha != q.alpha) ++diff;
    }
    return diff;
}

void pushBorder(std::vector<core::DrawCommand>& draws, core::LayoutRect r, Color c, double t = 1.0) {
    draws.push_back(core::FillRect{{r.x, r.y, r.width, t}, c});
    draws.push_back(core::FillRect{{r.x, r.y + r.height - t, r.width, t}, c});
    draws.push_back(core::FillRect{{r.x, r.y, t, r.height}, c});
    draws.push_back(core::FillRect{{r.x + r.width - t, r.y, t, r.height}, c});
}

// 10종 P12 Core 컨트롤 통합 상태
struct GalleryApp {
    std::uint32_t width = kDefaultWidth;
    std::uint32_t height = kDefaultHeight;

    std::unique_ptr<core::ComponentTree> tree;
    core::ComponentHandle root_handle{};
    core::ComponentHandle list_handle{};
    core::ComponentHandle drop_target_handle{};
    core::ComponentHandle inspector_handle{};

    std::unique_ptr<core::CommandRegistry> commands;
    std::unique_ptr<core::ToolbarModel> toolbar;
    std::unique_ptr<core::StatusBarModel> status_bar;
    std::unique_ptr<core::RibbonModel> ribbon;
    std::unique_ptr<core::OverlayManager> overlay;
    std::unique_ptr<core::DialogManager> dialogs;
    std::unique_ptr<core::TooltipController> tooltip;
    std::unique_ptr<core::DragDropManager> dnd;
    std::unique_ptr<core::MultiSelectionModel> selection;
    std::unique_ptr<core::PropertyGridModel> property_grid;
    std::unique_ptr<core::SplitterModel> splitter;
    std::unique_ptr<core::TabControlModel> tabs;
    std::unique_ptr<core::NodeGraphModel> node_graph;
    std::unique_ptr<core::VirtualCanvasModel> virtual_canvas;
    std::unique_ptr<core::SemanticTree> semantic_tree;

    std::vector<core::ListItemKey> row_keys;
    std::uint32_t invoked_commands{};
    std::uint32_t dropped_items{};
    std::string last_status = "Ready (P12 10 Controls)";

    void init() {
        // 0. ComponentTree (DragDrop / Focus / Semantic 기반)
        tree = mustCore(core::ComponentTree::create(), "ComponentTree::create");
        const std::array<core::ComponentSpec, 4> specs{{
            {std::nullopt, 1, 0},
            {0, 2, 1}, // list / drag source
            {0, 3, 2}, // canvas / drop target
            {0, 4, 3}, // inspector
        }};
        require(tree->commit(specs) == 1, "ComponentTree commit 실패");
        const auto snap = tree->snapshot().value();
        root_handle = snap.components[0].handle;
        list_handle = snap.components[1].handle;
        drop_target_handle = snap.components[2].handle;
        inspector_handle = snap.components[3].handle;

        // 1. CommandRegistry + Toolbar + Ribbon + StatusBar (P12-19)
        commands = mustCore(core::CommandRegistry::create(), "CommandRegistry::create");
        auto on_cmd = [this](core::CommandId id, bool) {
            ++invoked_commands;
            last_status = "Command #" + std::to_string(id) + " invoked (" + std::to_string(invoked_commands) + ")";
            (void)status_bar->setSegmentText(1, last_status);
        };
        mustCore(commands->registerCommand({101, "New", core::KeyChord{core::keyCode(core::LogicalKey::n), core::KeyModifiers::control}, true, false, false}, on_cmd), "cmd 101");
        mustCore(commands->registerCommand({102, "Grid", std::nullopt, true, true, true}, on_cmd), "cmd 102");
        mustCore(commands->registerCommand({103, "Zoom+", std::nullopt, true, false, false}, on_cmd), "cmd 103");
        mustCore(commands->registerCommand({104, "Modal", std::nullopt, true, false, false}, on_cmd), "cmd 104");
        mustCore(commands->registerCommand({105, "Export", std::nullopt, false, false, false}, on_cmd), "cmd 105");

        const std::array<core::ToolbarItemSpec, 5> tb_items{{
            {101, 68.0, false}, {102, 68.0, false}, {0, 8.0, true}, {103, 74.0, false}, {104, 74.0, false},
        }};
        toolbar = mustCore(core::ToolbarModel::create(tb_items), "ToolbarModel::create");

        const std::array<core::RibbonTabSpec, 2> r_tabs{{
            {1, "Home", {{10, "Document", {101, 102}, 68.0, 76.0}, {11, "View", {103, 104}, 68.0, 76.0}}},
            {2, "Inspect", {{20, "Actions", {104, 105}, 68.0, 76.0}}},
        }};
        ribbon = mustCore(core::RibbonModel::create(r_tabs), "RibbonModel::create");

        const std::array<core::StatusSegmentSpec, 3> sb_segs{{
            {1, last_status, core::StatusAlignment::left, 120.0, 320.0, 10},
            {2, "Rows: 100,000", core::StatusAlignment::right, 90.0, 130.0, 8},
            {3, "D3D12 Gallery", core::StatusAlignment::right, 90.0, 130.0, 6},
        }};
        status_bar = mustCore(core::StatusBarModel::create(sb_segs), "StatusBarModel::create");

        // 2. OverlayManager / MenuBar (P12-12)
        overlay = mustCore(core::OverlayManager::create(), "OverlayManager::create");
        const std::array<core::MenuBarItem, 2> menus{{
            {1, "File", {
                {101, "New Scene", core::MenuItemKind::action, true, false, std::nullopt, {}},
                {0, "", core::MenuItemKind::separator, true, false, std::nullopt, {}},
                {105, "Export (Disabled)", core::MenuItemKind::action, false, false, std::nullopt, {}},
            }, true},
            {2, "View", {
                {102, "Toggle Grid", core::MenuItemKind::checkbox, true, true, std::nullopt, {}},
                {104, "Open Dialog", core::MenuItemKind::action, true, false, std::nullopt, {}},
            }, true},
        }};
        mustCore(overlay->setMenuBar(menus), "setMenuBar");

        // 3. DialogManager & TooltipController (P12-20)
        dialogs = mustCore(core::DialogManager::create(), "DialogManager::create");
        tooltip = mustCore(core::TooltipController::create(), "TooltipController::create");

        // 4. Splitter & TabControl (P12-16)
        const std::array<core::SplitterPaneSpec, 3> panes{{
            {1, 0.24, 180.0, 360.0, false, false}, // 좌측 MultiSelection + Virtual List
            {2, 0.52, 320.0, std::nullopt, false, false}, // 중앙 TabControl(NodeGraph / VirtualCanvas)
            {3, 0.24, 200.0, 380.0, false, false}, // 우측 PropertyGrid
        }};
        splitter = mustCore(core::SplitterModel::create(core::SplitterOrientation::horizontal, panes), "SplitterModel::create");

        tabs = mustCore(core::TabControlModel::create(), "TabControlModel::create");
        mustCore(tabs->addTab({1, "NodeGraph", false, false, true}, true), "tab 1");
        mustCore(tabs->addTab({2, "VirtualCanvas (100k)", true, false, false}, false), "tab 2");

        // 5. MultiSelection & VirtualCanvas 100,000행 (P12-13, P12-18)
        constexpr std::size_t kRowCount = 100'000;
        row_keys.resize(kRowCount);
        for (std::size_t i = 0; i < kRowCount; ++i) row_keys[i] = static_cast<core::ListItemKey>(i + 1);
        selection = mustCore(core::MultiSelectionModel::create(), "MultiSelectionModel::create");
        mustCore(selection->syncProjection(row_keys, row_keys), "syncProjection");
        mustCore(selection->selectSingle(1), "selectSingle");

        virtual_canvas = mustCore(core::VirtualCanvasModel::create(), "VirtualCanvasModel::create");
        mustCore(virtual_canvas->setRowCount(kRowCount, 24.0), "setRowCount");
        for (std::uint64_t i = 1; i <= 12; ++i) {
            mustCore(virtual_canvas->upsertItem({
                i, {24.0 + static_cast<double>((i - 1) % 4) * 110.0, 24.0 + static_cast<double>((i - 1) / 4) * 76.0, 92.0, 56.0},
                static_cast<std::int32_t>(i),
                Color{static_cast<std::uint8_t>(50 + i * 14), static_cast<std::uint8_t>(110 + i * 8), 210, 255},
                true,
            }), "upsertItem");
        }

        // 6. DragDropManager (P12-14)
        dnd = mustCore(core::DragDropManager::create(*tree), "DragDropManager::create");
        mustCore(dnd->registerTarget({
            drop_target_handle, {300, 120, 560, 580}, {"application/x-graphicsui-item"},
            core::DragOperation::copy | core::DragOperation::move, 10, {},
        }), "registerTarget");

        // 7. PropertyGridModel (P12-15)
        const std::array<core::PropertySchema, 4> schema{{
            {"title", "Title", "General", core::PropertyValueKind::text, false, std::nullopt, std::nullopt, 64, {}},
            {"opacity", "Opacity %", "Visual", core::PropertyValueKind::integer, false, 0.0, 100.0, std::nullopt, {}},
            {"enabled", "Enabled", "Behavior", core::PropertyValueKind::boolean, false, std::nullopt, std::nullopt, std::nullopt, {}},
            {"accent", "Accent", "Visual", core::PropertyValueKind::color, false, std::nullopt, std::nullopt, std::nullopt, {}},
        }};
        property_grid = mustCore(core::PropertyGridModel::create(schema), "PropertyGridModel::create");
        mustCore(property_grid->upsertTarget({1, {
            {"title", std::string("GalleryNode")},
            {"opacity", std::int64_t{85}},
            {"enabled", true},
            {"accent", Color{59, 130, 246, 255}},
        }}), "upsertTarget");
        const std::array<core::PropertyTargetId, 1> sel_targets{1};
        mustCore(property_grid->setSelectedTargets(sel_targets), "setSelectedTargets");

        // 8. NodeGraphModel (P12-17)
        node_graph = mustCore(core::NodeGraphModel::create(), "NodeGraphModel::create");
        mustCore(node_graph->addNode({1, "Source", {36, 48, 150, 74}, {
            {11, core::GraphPortDirection::output, "vec4", {150, 38}, 4},
        }}), "node 1");
        mustCore(node_graph->addNode({2, "Blend", {250, 110, 150, 74}, {
            {21, core::GraphPortDirection::input, "vec4", {0, 38}, 2},
            {22, core::GraphPortDirection::output, "vec4", {150, 38}, 4},
        }}), "node 2");
        mustCore(node_graph->addNode({3, "Output", {460, 64, 150, 74}, {
            {31, core::GraphPortDirection::input, "vec4", {0, 38}, 1},
        }}), "node 3");
        mustCore(node_graph->addEdge({1, 1, 11, 2, 21}), "edge 1");
        mustCore(node_graph->addEdge({2, 2, 22, 3, 31}), "edge 2");
        mustCore(node_graph->selectNode(2), "selectNode");

        // 9. SemanticTree (P12-21)
        semantic_tree = mustCore(core::SemanticTree::create(), "SemanticTree::create");
        syncSemantics();
    }

    void syncSemantics() {
        const core::LayoutRect vp{0, 0, static_cast<double>(width), static_cast<double>(height)};
        mustCore(semantic_tree->upsertNode({1, std::nullopt, root_handle, core::SemanticRole::window, "Controls Gallery", "", "", vp, core::SemanticState::enabled, core::SemanticAction::none}), "sem window");
        mustCore(semantic_tree->upsertNode({2, 1, std::nullopt, core::SemanticRole::menu_bar, "Main Menu", "", "", {0, 0, vp.width, 28}, core::SemanticState::enabled, core::SemanticAction::focus}), "sem menubar");
        mustCore(semantic_tree->upsertNode({3, 1, std::nullopt, core::SemanticRole::toolbar, "Primary Toolbar", "", "", {0, 28, vp.width, 34}, core::SemanticState::enabled, core::SemanticAction::focus}), "sem toolbar");
        mustCore(semantic_tree->upsertNode({4, 1, std::nullopt, core::SemanticRole::ribbon, "Gallery Ribbon", "", "", {0, 62, vp.width, 46}, core::SemanticState::enabled, core::SemanticAction::focus}), "sem ribbon");
        mustCore(semantic_tree->upsertNode({5, 1, list_handle, core::SemanticRole::list, "Virtual Rows", std::to_string(selection->selectedCount()), "", {0, 108, 280, vp.height - 134}, core::SemanticState::enabled, core::SemanticAction::focus | core::SemanticAction::select}), "sem list");
        mustCore(semantic_tree->upsertNode({6, 1, std::nullopt, core::SemanticRole::tab_list, "Workspace Tabs", "", "", {286, 108, 600, 30}, core::SemanticState::enabled, core::SemanticAction::focus}), "sem tabs");
        mustCore(semantic_tree->upsertNode({7, 1, drop_target_handle, core::SemanticRole::node_graph, "NodeGraph Canvas", std::to_string(node_graph->nodeCount()), "", {286, 138, 600, vp.height - 164}, core::SemanticState::enabled, core::SemanticAction::focus}), "sem graph");
        mustCore(semantic_tree->upsertNode({8, 1, inspector_handle, core::SemanticRole::property_grid, "Inspector", "", "", {892, 108, 308, vp.height - 134}, core::SemanticState::enabled, core::SemanticAction::focus | core::SemanticAction::invoke},
            [this](core::SemanticNodeId, core::SemanticAction act) -> core::Result<void> {
                if (act == core::SemanticAction::invoke) {
                    (void)commands->invoke(102);
                }
                return {};
            }), "sem propgrid");
        mustCore(semantic_tree->upsertNode({9, 1, std::nullopt, core::SemanticRole::status_bar, "Status Bar", last_status, "", {0, vp.height - 26, vp.width, 26}, core::SemanticState::enabled, core::SemanticAction::none}), "sem status");

        if (dialogs->hasActiveModal()) {
            const auto dlist = dialogs->arrange(vp).value();
            const auto& top = dlist.back();
            mustCore(semantic_tree->upsertNode({100, 1, std::nullopt, core::SemanticRole::dialog, top.title, "", "", top.bounds, core::SemanticState::enabled | core::SemanticState::modal, core::SemanticAction::focus | core::SemanticAction::close}), "sem modal");
            mustCore(semantic_tree->upsertNode({101, 100, std::nullopt, core::SemanticRole::button, "OK", "", "", {top.bounds.x + 20, top.bounds.y + 150, 80, 28}, core::SemanticState::enabled, core::SemanticAction::focus | core::SemanticAction::invoke}), "sem modal ok");
        } else if (semantic_tree->find(100)) {
            (void)semantic_tree->removeNode(100);
        }
    }

    core::DisplayList buildFrame() {
        const double w = static_cast<double>(width);
        const double h = static_cast<double>(height);
        const core::LayoutRect vp{0, 0, w, h};
        const core::LayoutSize vp_size{w, h};

        std::vector<core::DrawCommand> draws;
        // 배경
        draws.push_back(core::FillRect{vp, Color{18, 22, 29, 255}});

        // 1. MenuBar (0..28)
        draws.push_back(core::FillRect{{0, 0, w, 28}, Color{28, 33, 43, 255}});
        draws.push_back(core::DrawText{{12, 6, 70, 20}, kUiFont, 13.0, "File", Color{235, 240, 248, 255}});
        draws.push_back(core::DrawText{{92, 6, 70, 20}, kUiFont, 13.0, "View", Color{235, 240, 248, 255}});

        // 2. Toolbar (28..62)
        const core::LayoutRect tb_rect{8, 31, w - 16, 28};
        draws.push_back(core::FillRect{{0, 28, w, 34}, Color{24, 29, 38, 255}});
        const auto tb_frame = mustCore(toolbar->arrange(tb_rect, *commands), "toolbar arrange");
        for (const auto& item : tb_frame.visible_items) {
            if (item.is_separator) {
                draws.push_back(core::FillRect{{item.bounds.x + 3, item.bounds.y + 4, 1, item.bounds.height - 8}, Color{70, 82, 102, 255}});
                continue;
            }
            const Color bg = item.checked ? Color{37, 99, 235, 255} : Color{40, 48, 62, 255};
            draws.push_back(core::FillRect{item.bounds, bg});
            pushBorder(draws, item.bounds, Color{72, 86, 108, 255});
            draws.push_back(core::DrawText{{item.bounds.x + 8, item.bounds.y + 5, item.bounds.width - 12, 20}, kUiFont, 12.0, item.label, Color{242, 246, 252, 255}});
        }

        // 3. Ribbon (62..108)
        draws.push_back(core::FillRect{{0, 62, w, 46}, Color{22, 27, 36, 255}});
        const auto r_frame = mustCore(ribbon->arrange({8, 66, w - 16, 38}, *commands), "ribbon arrange");
        for (const auto& grp : r_frame.groups) {
            draws.push_back(core::FillRect{grp.bounds, Color{31, 38, 50, 255}});
            pushBorder(draws, grp.bounds, Color{62, 74, 96, 255});
            draws.push_back(core::DrawText{{grp.bounds.x + 8, grp.bounds.y + 4, grp.bounds.width - 12, 16}, kUiFont, 11.0,
                                           grp.title + " (" + std::to_string(grp.visible_commands.size()) + ")", Color{178, 192, 214, 255}});
        }

        // 4. Splitter 3-pane 영역 (108 .. h-26)
        const core::LayoutRect work_rect{0, 108, w, std::max(120.0, h - 134.0)};
        const auto sp_frame = mustCore(splitter->arrange(work_rect), "splitter arrange");
        const auto left_pane = sp_frame.panes[0];
        const auto mid_pane = sp_frame.panes[1];
        const auto right_pane = sp_frame.panes[2];

        for (const auto& h_rect : sp_frame.handles) {
            draws.push_back(core::FillRect{h_rect, Color{52, 62, 80, 255}});
        }

        // 4-A. 좌측 패널: MultiSelection + 100k Virtual Rows
        draws.push_back(core::FillRect{left_pane, Color{21, 25, 34, 255}});
        draws.push_back(core::DrawText{{left_pane.x + 10, left_pane.y + 6, left_pane.width - 20, 20}, kUiFont, 12.0,
                                       "MultiSelection (100k, sel=" + std::to_string(selection->selectedCount()) + ")", Color{196, 210, 232, 255}});
        const core::LayoutRect list_rect{left_pane.x + 6, left_pane.y + 28, left_pane.width - 12, left_pane.height - 34};
        const auto row_frame = mustCore(virtual_canvas->realizeRows(list_rect, 1), "realizeRows");
        for (const auto& row : row_frame.rows) {
            if (!row.clipped_visible) continue;
            const auto key = static_cast<core::ListItemKey>(row.row_index + 1);
            const bool sel = selection->isSelected(key);
            const Color rbg = sel ? Color{37, 99, 235, 255} : ((row.row_index % 2 == 0) ? Color{27, 32, 42, 255} : Color{23, 28, 37, 255});
            draws.push_back(core::FillRect{row.screen_bounds, rbg});
            draws.push_back(core::DrawText{{row.screen_bounds.x + 8, row.screen_bounds.y + 4, row.screen_bounds.width - 14, 18},
                                           kUiFont, 12.0, "Item #" + std::to_string(key), Color{236, 241, 248, 255}});
        }

        // 4-B. 중앙 패널: TabControl + (NodeGraph 또는 VirtualCanvas 2D)
        draws.push_back(core::FillRect{mid_pane, Color{16, 20, 27, 255}});
        double tx = mid_pane.x + 6;
        const auto active_tab = tabs->activeTab().value_or(1);
        for (const auto& tab : tabs->tabs()) {
            const bool is_active = (tab.id == active_tab);
            const core::LayoutRect tr{tx, mid_pane.y + 4, 172.0, 26.0};
            draws.push_back(core::FillRect{tr, is_active ? Color{42, 56, 78, 255} : Color{27, 33, 44, 255}});
            pushBorder(draws, tr, is_active ? Color{96, 165, 250, 255} : Color{54, 66, 84, 255});
            draws.push_back(core::DrawText{{tr.x + 10, tr.y + 5, tr.width - 16, 18}, kUiFont, 12.0, tab.title, Color{240, 244, 252, 255}});
            tx += 178.0;
        }
        const core::LayoutRect content_rect{mid_pane.x + 6, mid_pane.y + 34, mid_pane.width - 12, mid_pane.height - 40};
        draws.push_back(core::FillRect{content_rect, Color{14, 18, 24, 255}});
        pushBorder(draws, content_rect, Color{50, 60, 78, 255});

        if (active_tab == 1) {
            const auto gf = mustCore(node_graph->visibleFrame(content_rect), "node_graph visibleFrame");
            for (const auto& edge : gf.edges) {
                const double ex = std::min(edge.screen_start.x, edge.screen_end.x);
                const double ey = (edge.screen_start.y + edge.screen_end.y) * 0.5;
                const double ew = std::max(4.0, std::abs(edge.screen_end.x - edge.screen_start.x));
                draws.push_back(core::FillRect{{ex, ey - 1.5, ew, 3.0}, Color{96, 165, 250, 255}});
            }
            for (const auto& node : gf.nodes) {
                draws.push_back(core::FillRect{node.screen_bounds, node.selected ? Color{38, 62, 104, 255} : Color{30, 38, 52, 255}});
                pushBorder(draws, node.screen_bounds, node.selected ? Color{96, 165, 250, 255} : Color{74, 88, 112, 255}, 2.0);
                const auto spec = node_graph->node(node.id);
                draws.push_back(core::DrawText{{node.screen_bounds.x + 10, node.screen_bounds.y + 8, node.screen_bounds.width - 16, 20},
                                               kUiFont, 13.0, spec ? spec->title : "Node", Color{242, 246, 252, 255}});
            }
        } else {
            const auto vc_frame = mustCore(virtual_canvas->realizeItems(content_rect), "realizeItems");
            for (const auto& item : vc_frame.items) {
                draws.push_back(core::FillRect{item.screen_bounds, item.fill});
                pushBorder(draws, item.screen_bounds, Color{226, 232, 240, 255});
                draws.push_back(core::DrawText{{item.screen_bounds.x + 8, item.screen_bounds.y + 8, item.screen_bounds.width - 12, 18},
                                               kUiFont, 12.0, "Tile #" + std::to_string(item.id), Color{248, 250, 252, 255}});
            }
        }

        // 4-C. 우측 패널: PropertyGrid
        draws.push_back(core::FillRect{right_pane, Color{21, 25, 34, 255}});
        draws.push_back(core::DrawText{{right_pane.x + 10, right_pane.y + 6, right_pane.width - 20, 20}, kUiFont, 12.0,
                                       "PropertyGrid (rev=" + std::to_string(property_grid->revision()) + ")", Color{196, 210, 232, 255}});
        const auto prop_rows = mustCore(property_grid->rows(), "property_grid rows");
        double py = right_pane.y + 32;
        for (const auto& prow : prop_rows) {
            const core::LayoutRect pr{right_pane.x + 8, py, right_pane.width - 16, 30.0};
            draws.push_back(core::FillRect{pr, Color{29, 35, 46, 255}});
            pushBorder(draws, pr, Color{54, 65, 84, 255});
            std::string val_text = prow.mixed ? "<mixed>" : "";
            if (prow.common_value) {
                if (const auto* s = std::get_if<std::string>(&*prow.common_value)) val_text = *s;
                else if (const auto* iv = std::get_if<std::int64_t>(&*prow.common_value)) val_text = std::to_string(*iv);
                else if (const auto* bv = std::get_if<bool>(&*prow.common_value)) val_text = *bv ? "true" : "false";
                else if (const auto* cv = std::get_if<Color>(&*prow.common_value)) {
                    val_text = "RGBA";
                    draws.push_back(core::FillRect{{pr.x + pr.width - 26, pr.y + 6, 18, 18}, *cv});
                }
            }
            draws.push_back(core::DrawText{{pr.x + 8, pr.y + 6, pr.width - 40, 18}, kUiFont, 12.0, prow.label + ": " + val_text, Color{236, 241, 248, 255}});
            py += 36.0;
        }

        // 5. StatusBar (h-26..h)
        const core::LayoutRect sb_rect{0, h - 26, w, 26};
        draws.push_back(core::FillRect{sb_rect, Color{26, 32, 44, 255}});
        const auto sb_frame = mustCore(status_bar->arrange({8, h - 24, w - 16, 22}), "status_bar arrange");
        for (const auto& seg : sb_frame.visible_segments) {
            draws.push_back(core::DrawText{{seg.bounds.x, seg.bounds.y + 2, seg.bounds.width, 18}, kUiFont, 12.0, seg.text, Color{190, 206, 228, 255}});
        }

        // 6. Drag & Drop 프리뷰 레이어
        if (dnd->isDragging()) {
            const auto vs = dnd->visualState();
            if (vs.target_bounds) {
                pushBorder(draws, *vs.target_bounds, Color{34, 197, 94, 255}, 3.0);
            }
            const core::LayoutRect badge{vs.pointer.x + 10, vs.pointer.y + 10, 176, 28};
            draws.push_back(core::FillRect{badge, Color{22, 163, 74, 235}});
            draws.push_back(core::DrawText{{badge.x + 8, badge.y + 5, badge.width - 12, 18}, kUiFont, 12.0, vs.preview_label, Color{255, 255, 255, 255}});
        }

        // 7. Tooltip 레이어 (non-interactive)
        if (const auto tf = mustCore(tooltip->layout(vp), "tooltip layout"); tf && tf->state == core::TooltipState::visible) {
            draws.push_back(core::FillRect{tf->bounds, Color{48, 56, 72, 248}});
            pushBorder(draws, tf->bounds, Color{148, 163, 184, 255});
            draws.push_back(core::DrawText{{tf->bounds.x + 8, tf->bounds.y + 5, tf->bounds.width - 12, 18}, kUiFont, 12.0, tf->text, Color{248, 250, 252, 255}});
        }

        // 8. Overlay / MenuBar 드롭다운 레이어
        if (overlay->hasOpenOverlays()) {
            const auto ov_layers = overlay->layers();
            for (const auto& layer : ov_layers) {
                draws.push_back(core::FillRect{layer.bounds, Color{34, 41, 54, 250}});
                pushBorder(draws, layer.bounds, Color{96, 165, 250, 255}, 2.0);
                draws.push_back(core::DrawText{{layer.bounds.x + 12, layer.bounds.y + 10, layer.bounds.width - 20, 20},
                                               kUiFont, 13.0, "Menu Overlay (" + std::to_string(layer.item_count) + " items)", Color{248, 250, 252, 255}});
            }
        }

        // 9. Modal Dialog 최상위 레이어
        if (dialogs->depth() > 0) {
            draws.push_back(core::FillRect{vp, Color{0, 0, 0, 130}});
            const auto dlist = mustCore(dialogs->arrange(vp), "dialogs arrange");
            for (const auto& dlg : dlist) {
                draws.push_back(core::FillRect{dlg.bounds, Color{30, 37, 49, 255}});
                pushBorder(draws, dlg.bounds, Color{96, 165, 250, 255}, 2.0);
                draws.push_back(core::DrawText{{dlg.bounds.x + 18, dlg.bounds.y + 16, dlg.bounds.width - 36, 24},
                                               kUiFont, 15.0, dlg.title, Color{248, 250, 252, 255}});
                draws.push_back(core::FillRect{{dlg.bounds.x + 18, dlg.bounds.y + dlg.bounds.height - 46, 92, 28}, Color{37, 99, 235, 255}});
                draws.push_back(core::DrawText{{dlg.bounds.x + 48, dlg.bounds.y + dlg.bounds.height - 40, 40, 18}, kUiFont, 12.0, "OK", Color{255, 255, 255, 255}});
            }
        }

        // DisplayList 조립
        const auto snap = mustCore(tree->snapshot(), "buildFrame snapshot");
        core::LayoutStyle root_style{};
        root_style.kind = core::LayoutKind::column;
        root_style.preferred_width = w;
        root_style.preferred_height = h;
        const std::array<core::LayoutNode, 4> lnodes{{
            {root_handle, root_style, {}},
            {list_handle, {}, {}},
            {drop_target_handle, {}, {}},
            {inspector_handle, {}, {}},
        }};
        const auto measured = mustCore(core::measureLayout(snap, lnodes), "buildFrame measureLayout");
        const auto frame = mustCore(core::arrangeLayout(measured), "buildFrame arrangeLayout");
        return mustCore(core::buildDisplayList(frame, std::array{core::RenderNode{root_handle, false, draws}}), "buildFrame buildDisplayList");
    }
};

class HiddenWindow {
public:
    HiddenWindow(std::uint32_t w, std::uint32_t h) {
        RECT r{0, 0, static_cast<LONG>(w), static_cast<LONG>(h)};
        AdjustWindowRectEx(&r, WS_OVERLAPPEDWINDOW, FALSE, 0);
        hwnd_ = CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, L"STATIC", L"GraphicsUI Controls Gallery Verify",
                                WS_OVERLAPPEDWINDOW, 0, 0, r.right - r.left, r.bottom - r.top,
                                nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
        require(hwnd_ != nullptr && !IsWindowVisible(hwnd_), "숨김 Win32 창 생성 실패");
    }
    ~HiddenWindow() {
        if (hwnd_) DestroyWindow(hwnd_);
    }
    HWND hwnd() const noexcept { return hwnd_; }

private:
    HWND hwnd_{};
};

void runVerify(sdk::AdapterClass adapter_class, bool validation) {
    GalleryApp app;
    app.init();

    HiddenWindow win(app.width, app.height);
    sdk::Options opt{};
    opt.backend = sdk::Backend::d3d12;
    opt.adapter_class = adapter_class;
    opt.validation = validation;

    auto renderer = mustSdk(sdk::Renderer::create(opt), "Renderer::create");
    const auto baseline = mustSdk(renderer->resourceStatistics(), "baseline resourceStatistics");
    mustSdk(renderer->registerFont(kUiFont, "Segoe UI"), "registerFont");
    mustSdk(renderer->attachSurface({win.hwnd(), app.width, app.height}), "attachSurface");

    auto capture = [&]() {
        app.syncSemantics();
        const auto dl = app.buildFrame();
        const auto ticket = mustSdk(renderer->submitSurfaceFrame(dl, Color{18, 22, 29, 255}), "submitSurfaceFrame");
        auto img = mustSdk(renderer->finishFrame(ticket), "finishFrame");
        if (validation) require(img.validation_errors.value_or(1) == 0, "D3D12 validation 오류 발생");
        return img;
    };

    const core::LayoutSize vp_size{static_cast<double>(app.width), static_cast<double>(app.height)};
    const core::LayoutRect vp_rect{0, 0, vp_size.width, vp_size.height};

    // 0. 초기 프레임
    const auto img_base = capture();
    std::size_t total_changed = 0;

    // 1. Overlay / MenuBar 열기 -> 픽셀 변화 -> Esc 닫기
    (void)mustCore(app.overlay->openMenuBarMenu(0, vp_size, app.list_handle), "openMenuBarMenu");
    const auto img_menu = capture();
    const auto d_menu = countChangedPixels(img_base, img_menu);
    require(d_menu > 1000, "MenuBar 오버레이 픽셀 변화 미검출");
    total_changed += d_menu;
    const auto esc_menu = mustCore(app.overlay->handleKey(core::KeyAction::down, {core::keyCode(core::LogicalKey::escape), core::KeyModifiers::none}, vp_size), "menu Esc");
    require(esc_menu.stack_closed && esc_menu.restore_focus == app.list_handle, "MenuBar Esc 닫기/포커스 복원 실패");

    // 2. CommandRegistry / Ribbon / StatusBar 실행
    require(mustCore(app.commands->invoke(101), "invoke 101"), "cmd 101 실행 실패");
    require(!mustCore(app.commands->invoke(105), "invoke disabled 105"), "비활성 cmd 105가 실행됨");
    mustCore(app.ribbon->selectTab(2), "ribbon selectTab");
    const auto img_cmd = capture();
    const auto d_cmd = countChangedPixels(img_base, img_cmd);
    require(d_cmd > 50, "CommandBars/Ribbon 상태 변화 미검출");
    total_changed += d_cmd;

    // 3. Splitter 드래그 + TabControl 전환 (NodeGraph -> VirtualCanvas 100k)
    mustCore(app.splitter->dragHandle(0, 64.0, {0, 108, vp_size.width, vp_size.height - 134}), "splitter drag");
    const auto tab_res = mustCore(app.tabs->handleKey(core::KeyAction::down, {core::keyCode(core::LogicalKey::tab), core::KeyModifiers::control}), "Ctrl+Tab");
    require(tab_res.active_tab == 2, "Ctrl+Tab 전환 실패");

    // 4. VirtualCanvas 100k 행 스크롤(유계 실체화) + MultiSelection 범위 선택
    const core::LayoutRect list_rect{6, 136, 300, vp_size.height - 168};
    mustCore(app.virtual_canvas->scrollTo(list_rect, {0, 120000.0}, {300, app.virtual_canvas->totalRowHeight()}), "scrollTo 100k");
    const auto rf = mustCore(app.virtual_canvas->realizeRows(list_rect, 1), "realizeRows 100k");
    require(rf.rows.size() <= 40 && rf.first_visible >= 4900, "100k 행 유계 가상화 위반");
    mustCore(app.selection->selectRangeTo(12, false), "selectRangeTo");
    require(app.selection->selectedCount() == 12, "MultiSelection 선택 수 불일치");
    const auto img_tab_vc = capture();
    const auto d_tab_vc = countChangedPixels(img_cmd, img_tab_vc);
    require(d_tab_vc > 5000, "Splitter/Tab/VirtualCanvas/MultiSelection 픽셀 변화 미검출");
    total_changed += d_tab_vc;

    // 5. Drag & Drop 세션 + 프리뷰 렌더 -> 드롭 커밋
    const core::DragPayload payload{"application/x-graphicsui-item", {std::byte{0x41}, std::byte{0x42}}};
    const auto sid = mustCore(app.dnd->beginDrag(app.list_handle, payload, core::DragOperation::copy | core::DragOperation::move, {120, 200}, "Drag Item #1"), "beginDrag");
    (void)mustCore(app.dnd->updatePointer(sid, {480, 320}, core::KeyModifiers::control), "dnd updatePointer");
    const auto img_dnd = capture();
    const auto d_dnd = countChangedPixels(img_tab_vc, img_dnd);
    require(d_dnd > 1000, "Drag & Drop 프리뷰 픽셀 변화 미검출");
    total_changed += d_dnd;
    const auto dnd_drop = mustCore(app.dnd->drop(sid), "dnd drop");
    require(dnd_drop.outcome == core::DragSessionOutcome::committed && dnd_drop.operation == core::DragOperation::copy, "Drag & Drop 커밋 실패");

    // 6. PropertyGrid 원자 롤백(범위 초과 거부) + 정상 편집 + Undo
    const auto rev0 = app.property_grid->revision();
    require(!app.property_grid->applyWrite(rev0, {"opacity", std::int64_t{999}}), "범위 초과 속성 거부 실패");
    require(app.property_grid->revision() == rev0, "실패 쓰기 후 revision 불변 위반");
    const auto rev1 = mustCore(app.property_grid->applyWrite(rev0, {"title", std::string("UpdatedNode")}), "applyWrite");
    const auto img_prop = capture();
    const auto d_prop = countChangedPixels(img_tab_vc, img_prop);
    require(d_prop > 20, "PropertyGrid 편집 픽셀 변화 미검출");
    total_changed += d_prop;
    (void)mustCore(app.property_grid->undo(rev1), "property_grid undo");

    // 7. NodeGraph 탭 복귀 + 줌/이동 픽셀 변화
    mustCore(app.tabs->selectTab(1), "selectTab 1");
    mustCore(app.node_graph->zoomAt({350, 142, 540, 560}, {600, 360}, 1.35), "node_graph zoomAt");
    mustCore(app.node_graph->moveSelectedNodes({30.0, 20.0}), "moveSelectedNodes");
    const auto img_graph = capture();
    const auto d_graph = countChangedPixels(img_prop, img_graph);
    require(d_graph > 2000, "NodeGraph 줌/이동 픽셀 변화 미검출");
    total_changed += d_graph;

    // 8. Tooltip 지연 표시(non-interactive) + Modal Dialog(입력 차단 + topmost) -> Esc 복원
    require(!app.tooltip->isInteractive(), "Tooltip non-interactive 불변 위반");
    mustCore(app.tooltip->hoverEnter({101, "Create new scene", {12, 31, 68, 28}, {170, 28}, 500, 100, 6.0}, 1000), "hoverEnter");
    app.tooltip->advanceTime(1500);
    require(app.tooltip->state() == core::TooltipState::visible, "Tooltip 표시 전환 실패");

    const auto dlg_id = mustCore(app.dialogs->openDialog({"Confirm Changes", core::DialogModality::modal, {380, 190}, true, false, app.inspector_handle}), "openDialog");
    require(app.dialogs->hasActiveModal() && app.dialogs->isInputBlockedFor(std::nullopt), "Modal 배경 입력 차단 실패");
    const auto img_modal = capture();
    const auto d_modal = countChangedPixels(img_graph, img_modal);
    require(d_modal > 50000, "Modal Dialog + Tooltip 오버레이 픽셀 변화 미검출");
    total_changed += d_modal;

    // 9. SemanticTree 모달 포커스 트랩 & 스냅샷 검증
    mustCore(app.semantic_tree->setFocus(100), "focus modal");
    const auto trap_next = mustCore(app.semantic_tree->navigateFocus(true), "navigateFocus modal trap");
    require(trap_next == 101, "모달 포커스 트랩 실패");
    const auto snap_modal = app.semantic_tree->snapshot();
    require(snap_modal.active_modal_id == 100 && snap_modal.nodes.size() >= 11, "모달 시맨틱 스냅샷 불일치");

    const auto dlg_esc = mustCore(app.dialogs->handleKey(core::KeyAction::down, {core::keyCode(core::LogicalKey::escape), core::KeyModifiers::none}), "dialog Esc");
    require(dlg_esc.closed && dlg_esc.closed->id == dlg_id && dlg_esc.closed->restored_focus == app.inspector_handle, "Modal Esc 닫기/포커스 복원 실패");
    app.tooltip->cancel();
    app.syncSemantics();
    mustCore(app.semantic_tree->performAction(8, core::SemanticAction::invoke), "semantic performAction");

    // 10. 종료 정리 및 자원 누수 0 확인
    mustSdk(renderer->detachSurface(), "detachSurface");
    mustSdk(renderer->resetGlyphAtlas(), "resetGlyphAtlas");
    // v0.4.0 통합: Push Constants + Dynamic Buffer Offsets 현대 RHI 배치 경로 검증
    std::vector<sdk::ModernRhiBatchItem> rhi_batches;
    for (int i = 0; i < 8; ++i) {
        rhi_batches.push_back({{8.0 + i * 28.0, 12.0, 22.0, 20.0}, Color{static_cast<std::uint8_t>(60 + i * 24), 140, 230, 255}});
    }
    const auto rhi_img = mustSdk(
        renderer->renderModernRhiBatches(rhi_batches, sdk::OffscreenTarget{256, 48, sdk::Format::rgba8_unorm, Color{18, 22, 29, 255}}),
        "renderModernRhiBatches");
    require(rhi_img.pixels.size() == 256u * 48u, "현대 RHI 배치 오프스크린 픽셀 크기 불일치");

    const auto final_stats = mustSdk(renderer->resourceStatistics(), "final resourceStatistics");
    require(final_stats.active_surfaces == 0 && final_stats.pending_frames == 0 && final_stats.native_pending_submissions == 0,
            "종료 후 잔여 표면/제출 존재");
    require(final_stats.native_resources == baseline.native_resources, "종료 후 native_resources 누수 감지");

    const auto& sel = renderer->selection();
    std::cout << "gui_sdk_controls_gallery PASS"
              << " adapter=\"" << (sel.adapter ? sel.adapter->name : std::string("unknown")) << "\""
              << " validation=" << (validation ? "true" : "false")
              << " controls=10"
              << " modern_rhi_batches=" << rhi_batches.size()
              << " virtual_rows_realized=" << rf.rows.size()
              << " total_changed_pixels=" << total_changed
              << " semantic_nodes=" << app.semantic_tree->nodeCount()
              << " native_resources=" << final_stats.native_resources << "\n";
}

} // namespace

int main(int argc, char** argv) {
    try {
        bool verify_mode = false;
        sdk::AdapterClass adapter_class = sdk::AdapterClass::hardware;
        bool validation = false;
        for (int i = 1; i < argc; ++i) {
            const std::string_view arg = argv[i];
            if (arg == "--verify") verify_mode = true;
            else if (arg == "--warp") adapter_class = sdk::AdapterClass::software;
            else if (arg == "--hardware") adapter_class = sdk::AdapterClass::hardware;
            else if (arg == "--validation") validation = true;
            else if (arg == "--no-validation") validation = false;
            else throw std::runtime_error("알 수 없는 인자: " + std::string(arg));
        }

        if (verify_mode) {
            runVerify(adapter_class, validation);
            return 0;
        }

        // 대화형 창 모드 (GetMessageW 이벤트 구동)
        GalleryApp app;
        app.init();

        WNDCLASSW wc{};
        wc.lpfnWndProc = DefWindowProcW;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = L"GraphicsUiControlsGalleryWindow";
        RegisterClassW(&wc);

        RECT r{0, 0, static_cast<LONG>(app.width), static_cast<LONG>(app.height)};
        AdjustWindowRectEx(&r, WS_OVERLAPPEDWINDOW, FALSE, 0);
        HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"GraphicsUI P12 Controls Gallery (D3D12)",
                                    WS_OVERLAPPEDWINDOW | WS_VISIBLE, CW_USEDEFAULT, CW_USEDEFAULT,
                                    r.right - r.left, r.bottom - r.top,
                                    nullptr, nullptr, wc.hInstance, nullptr);
        require(hwnd != nullptr, "Win32 창 생성 실패");

        sdk::Options opt{};
        opt.backend = sdk::Backend::d3d12;
        opt.adapter_class = adapter_class;
        opt.validation = validation;
        auto renderer = mustSdk(sdk::Renderer::create(opt), "Renderer::create");
        mustSdk(renderer->registerFont(kUiFont, "Segoe UI"), "registerFont");
        mustSdk(renderer->attachSurface({hwnd, app.width, app.height}), "attachSurface");

        auto present_now = [&]() {
            app.syncSemantics();
            (void)mustSdk(renderer->presentSurface(app.buildFrame(), Color{18, 22, 29, 255}), "presentSurface");
        };
        present_now();

        MSG msg{};
        while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
            if (msg.message == WM_KEYDOWN && msg.wParam == VK_TAB) {
                (void)app.tabs->handleKey(core::KeyAction::down, {core::keyCode(core::LogicalKey::tab), core::KeyModifiers::control});
                present_now();
            } else if (msg.message == WM_PAINT) {
                present_now();
            }
        }
        (void)renderer->detachSurface();
        return 0;
    } catch (const std::exception& ex) {
        std::cerr << "gui_sdk_controls_gallery FAIL: " << ex.what() << "\n";
        return 1;
    }
}

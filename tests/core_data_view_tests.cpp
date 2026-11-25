#include <graphics-ui/core/data_views.hpp>

#include <array>
#include <cstdlib>
#include <iostream>
#include <stdexcept>

namespace {
using namespace graphics_ui::core;

void check(bool passed, const char* message) {
    if (!passed) throw std::runtime_error(message);
}

void tableSortFilterAndGeometry() {
    TableView table;
    const std::array columns{TableColumn{TableCellKind::integer, 50}, TableColumn{TableCellKind::text, 70}};
    std::array items{TableRow{5, {std::int64_t{20}, std::string("west")}},
                     TableRow{0, {std::int64_t{2}, std::string("north")}},
                     TableRow{8, {std::int64_t{20}, std::string("south")}},
                     TableRow{9, {std::int64_t{-3}, std::string("north again")}}};
    check(table.resize({74, 24}, 16).has_value() && table.setModel(columns, items).has_value() &&
          table.select(0).has_value() && table.rows().selection() == 0, "Table fixture could not publish");
    check(table.setQuery({TableSort{0, true}, {}}).has_value() &&
          table.rows().itemKey(0) == 5 && table.rows().itemKey(1) == 8 && table.rows().itemKey(2) == 0 &&
          table.selection() == 0, "Numeric sort changed equal-key order or selection");
    check(table.scrollTo({30, 0}).has_value() && table.horizontalOffset() == 30 &&
          table.visibleCell(0, 0)->bounds == LayoutRect{-30, 0, 50, 16} &&
          table.visibleCell(0, 0)->hit_bounds == LayoutRect{0, 0, 20, 16} &&
          table.visibleCell(1, 1)->hit_bounds == LayoutRect{20, 16, 54, 8} &&
          std::get<std::string>(*table.visibleCell(1, 1)->value) == "south" && !table.visibleCell(2, 0),
          "Table cells were not clipped on both axes");
    check(table.setQuery({TableSort{1, false}, TableFilter{1, "south"}}).has_value() &&
          table.rows().itemCount() == 1 && table.rows().itemKey(0) == 8 &&
          table.selection() == 0 && !table.rows().selection(), "Filter discarded the hidden selected key");
    check(table.setQuery({{}, TableFilter{0, "20"}}) == std::unexpected(ErrorCode::invalid_argument) &&
          table.rows().itemKey(0) == 8 && table.selection() == 0, "Invalid query changed the projection");
    check(table.setQuery({TableSort{1, false}, {}}).has_value() &&
          table.rows().itemKey(0) == 0 && table.rows().itemKey(1) == 9 && table.rows().selection() == 0,
          "Clearing the filter did not restore selection or text order");
    items[1].cells[0] = std::string("invalid type");
    check(table.setModel(columns, items) == std::unexpected(ErrorCode::invalid_argument) &&
          table.rows().itemCount() == 4 && table.selection() == 0, "Invalid table model was partially published");
    check(table.setModel(columns, std::span(items).subspan(2)).has_value() && !table.selection() &&
          table.select(0) == std::unexpected(ErrorCode::stale_handle), "Removing the selected table row retained its key");
}

void treeExpansionFilterAndRollback() {
    TreeView tree;
    const std::array items{TreeItem{12, 11, "branch"}, TreeItem{11, {}, "first root"}, TreeItem{13, 12, "needle"},
                           TreeItem{21, {}, "second root"}, TreeItem{14, 11, "sibling"}};
    check(tree.resize({80, 120}, 20).has_value() && tree.setModel(items).has_value() &&
          tree.rows().itemCount() == 2 && tree.rows().itemKey(0) == 11 && tree.rows().itemKey(1) == 21,
          "An out-of-order tree failed to build its root projection");
    check(tree.setExpanded(11, true).has_value() && tree.setExpanded(12, true).has_value() &&
          tree.rows().itemCount() == 5 && tree.visibleRow(2)->row.key == 13 && tree.visibleRow(2)->depth == 2 &&
          tree.visibleRow(0)->expanded && tree.visibleRow(1)->expanded && !tree.visibleRow(2)->has_children,
          "Expanding did not emit the expected depth-first rows");
    check(tree.select(13).has_value() && tree.setExpanded(11, false).has_value() &&
          tree.selection() == 13 && !tree.rows().selection() && tree.rows().itemCount() == 2,
          "Collapsing a branch discarded a descendant selection");
    check(tree.setFilter("needle").has_value() && tree.rows().itemCount() == 3 &&
          tree.visibleRow(0)->expanded && tree.visibleRow(2)->label == "needle" && tree.rows().selection() == 13 &&
          tree.setFilter({}).has_value() && tree.rows().itemCount() == 2 && !tree.visibleRow(0)->expanded,
          "Tree filter did not reveal the path or restore the collapse preference");
    check(tree.setExpanded(11, true).has_value() && tree.rows().selection() == 13 &&
          tree.visibleRow(1)->expanded, "Re-expanding a parent lost its child's expansion preference");

    const std::array cycle{TreeItem{21, {}, "valid root"}, TreeItem{11, 12, "cycle"}, TreeItem{12, 11, "cycle"}};
    check(tree.setModel(cycle) == std::unexpected(ErrorCode::dependency_cycle) &&
          tree.setModel(std::array{TreeItem{11, 100, "orphan"}}) == std::unexpected(ErrorCode::invalid_argument) &&
          tree.setFilter("\xed\xa0\x80") == std::unexpected(ErrorCode::invalid_argument) &&
          tree.rows().itemCount() == 5 && tree.selection() == 13, "Invalid hierarchy changed the active tree");
    const std::array reordered{TreeItem{21, {}, "second root"}, TreeItem{13, 21, "needle moved"}, TreeItem{11, {}, "first root"},
                               TreeItem{14, 11, "second child"}, TreeItem{12, 11, "first child"}};
    check(tree.setModel(reordered).has_value() && tree.selection() == 13 && tree.rows().itemKey(0) == 21 &&
          tree.setExpanded(21, true).has_value() && tree.visibleRow(1)->row.selected &&
          tree.visibleRow(1)->depth == 1 && tree.visibleRow(3)->row.key == 14,
          "Reparenting or sibling reorder lost the selected key and expansion");
    check(tree.setModel(std::array{TreeItem{21, {}, "second root"}}).has_value() && !tree.selection() &&
          tree.select(13) == std::unexpected(ErrorCode::stale_handle), "Deleting a tree item retained its selection");
}
} // namespace

int main() {
    try {
        tableSortFilterAndGeometry();
        treeExpansionFilterAndRollback();
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}

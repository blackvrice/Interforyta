#include "example.hpp"

#include <graphics-ui/core/controls.hpp>
#include <graphics-ui/core/data_views.hpp>

#include <algorithm>
#include <array>
#include <cstdlib>
#include <iostream>

namespace {
using namespace graphics_ui::example;
constexpr LayoutSize viewport{180, 96};
constexpr double row_height = 18;
constexpr std::size_t frames = 33;

struct CheckFrame {
    std::unique_ptr<ComponentTree> tree = checked(ComponentTree::create(), "create data view viewport");
    ComponentHandle root;
    LayoutFrame frame;
    MockRenderer renderer;

    CheckFrame() {
        checked(tree->commit(std::array{ComponentSpec{std::nullopt, 1, 1}}), "mount viewport");
        const auto mounted = checked(tree->snapshot(), "read viewport");
        root = mounted.components.front().handle;
        const std::array nodes{box(root, LayoutKind::leaf, viewport.width, viewport.height)};
        frame = checked(arrangeLayout(checked(measureLayout(mounted, nodes), "measure viewport")), "arrange viewport");
    }

    std::size_t paint(std::span<const DrawCommand> draws) {
        const std::array nodes{RenderNode{root, true, draws}};
        checked(renderer.replay(checked(buildDisplayList(frame, nodes), "record view")), "render view");
        const auto visible = renderer.recording()->draws();
        require(std::ranges::all_of(visible, [&](const RecordedDraw& draw) {
            const auto& bounds = draw.visible_bounds;
            return draw.clip == frame.boxes().front().bounds && bounds.x >= 0 && bounds.y >= 0 &&
                bounds.x + bounds.width <= viewport.width && bounds.y + bounds.height <= viewport.height;
        }), "Data view paint escaped the viewport");
        return visible.size();
    }
};

struct Peaks { std::size_t rows{}, draws{}; };

template<class View, class Scroll, class Paint>
Peaks sample(View& view, Scroll move, Paint draw) {
    CheckFrame frame;
    Peaks peak;
    const auto bottom = view.rows().scroll().content().height - viewport.height;
    for (std::size_t sample_index = 0; sample_index < frames; ++sample_index) {
        checked(move(bottom * (static_cast<double>(sample_index) / (frames - 1))), "scroll data view");
        const auto range = view.rows().visibleRange();
        require(range.size() && range.size() <= 7, "View realized more than seven rows");
        std::vector<DrawCommand> draws;
        for (auto row = range.first; row < range.past; ++row) draw(row, draws);
        const auto recorded = frame.paint(draws);
        require(recorded && recorded <= draws.size(), "View did not produce bounded paint");
        peak.rows = std::max(peak.rows, range.size());
        peak.draws = std::max(peak.draws, recorded);
    }
    require(view.rows().visibleRange().past == view.rows().itemCount(), "Missing last visible row");
    return peak;
}

Peaks verifyTable(std::size_t count) {
    TableView table;
    checked(table.resize(viewport, row_height), "resize table");
    const std::array columns{TableColumn{TableCellKind::integer, 70}, TableColumn{TableCellKind::text, 135}};
    std::vector<TableRow> rows;
    rows.reserve(count);
    for (std::size_t index = 0; index < count; ++index)
        rows.push_back({index, {static_cast<std::int64_t>(index), std::string(index % 2 ? "Odd" : "Even")}});
    checked(table.setModel(columns, rows), "publish table rows");
    constexpr ListItemKey selected = 2;
    checked(table.select(selected), "select model key");
    checked(table.setQuery({TableSort{0, true}, TableFilter{1, "Odd"}}), "sort and filter table");
    require(table.rows().itemCount() == count / 2 && table.rows().itemKey(0) == count - 1 &&
            table.selection() == selected && !table.rows().selection(), "Filter dropped the table selection or order");
    checked(table.setQuery({TableSort{0, true}, {}}), "sort all table rows");
    require(table.rows().selection() == selected && table.rows().indexOf(selected) == count - 3,
            "Table sort did not restore the selected key");
    const auto peaks = sample(table, [&](double y) { return table.scrollTo({20, y}); },
        [&](std::size_t row, std::vector<DrawCommand>& draws) {
            for (std::size_t column = 0; column < table.columnCount(); ++column) {
                const auto cell = table.visibleCell(row, column);
                if (!cell) continue;
                const auto& bounds = cell->bounds;
                draws.emplace_back(FillRect{bounds, {30, 42, 58}});
                const auto text = column == 0 ? std::to_string(std::get<std::int64_t>(*cell->value)) :
                    std::get<std::string>(*cell->value);
                draws.emplace_back(checked(makeText({bounds.x + 3, bounds.y + 1, bounds.width - 6, bounds.height - 2},
                    text, {}), "paint table cell"));
            }
        });
    rows.erase(rows.begin() + selected);
    checked(table.setModel(columns, rows), "remove selected table item");
    require(!table.selection(), "Table retained a deleted key");
    return peaks;
}

Peaks verifyTree(std::size_t count) {
    TreeView tree;
    checked(tree.resize(viewport, row_height), "resize tree");
    std::vector<TreeItem> items;
    items.reserve(count);
    items.push_back({0, {}, "Root"});
    for (std::size_t index = 1; index < count; ++index)
        items.push_back({index, index - 1, index + 1 == count ? "Needle" : "Branch"});
    std::ranges::reverse(items);
    checked(tree.setModel(items), "build deep tree");
    require(tree.rows().itemCount() == 1 && tree.rows().itemKey(0) == 0, "Closed tree projected hidden nodes");
    checked(tree.select(count - 1), "select deep key");
    checked(tree.setFilter("Needle"), "filter deep tree");
    require(tree.rows().itemCount() == count && tree.rows().selection() == count - 1,
            "Tree filter did not expose the full ancestor path");
    const auto peaks = sample(tree, [&](double y) { return tree.scrollTo(y); },
        [&](std::size_t row, std::vector<DrawCommand>& draws) {
            const auto node = tree.visibleRow(row).value();
            const auto& bounds = node.row.bounds;
            draws.emplace_back(FillRect{bounds, node.row.selected ? RenderColor{27, 83, 122} : RenderColor{25, 34, 49}});
            const auto indent = static_cast<double>(std::min<std::size_t>(node.depth, 8)) * 8 + 4;
            draws.emplace_back(checked(makeText({indent, bounds.y + 1, bounds.width - indent, bounds.height - 2},
                node.label, {}), "paint tree row"));
        });
    require(tree.visibleRow(count - 1)->depth == count - 1, "Tree flattened a deep path incorrectly");
    checked(tree.setFilter({}), "restore tree expansion");
    require(tree.rows().itemCount() == 1 && tree.selection() == count - 1 && !tree.rows().selection(),
            "Tree collapsed view lost model selection");
    checked(tree.setModel(std::span(items).subspan(1)), "remove selected tree leaf");
    require(!tree.selection(), "Tree retained a deleted key");
    return peaks;
}
} // namespace

int main() {
    try {
        for (const std::size_t count : {10000, 100000}) {
            const auto table = verifyTable(count);
            const auto tree = verifyTree(count);
            std::cout << "{\"items\":" << count << ",\"scroll_frames_per_view\":" << frames
                      << ",\"table_peak_rows\":" << table.rows << ",\"table_peak_draws\":" << table.draws
                      << ",\"tree_peak_rows\":" << tree.rows << ",\"tree_peak_draws\":" << tree.draws
                      << ",\"identity_checks_passed\":true}\n";
        }
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}

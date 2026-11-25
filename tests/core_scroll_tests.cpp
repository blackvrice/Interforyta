#include <graphics-ui/core/scroll.hpp>

#include <array>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace {
using namespace graphics_ui::core;

void check(bool passed, const char* message) {
    if (!passed) throw std::runtime_error(message);
}

void scrollClampsAndReveals() {
    ScrollView view;
    check(view.resize({100, 50}, {240, 150}).has_value() &&
          view.scrollTo({-8, 1000}).has_value() && view.offset() == LayoutPoint{0, 100},
          "Scroll did not clamp each axis");
    check(view.scrollBy({40, -70}).has_value() && view.offset() == LayoutPoint{40, 30} &&
          view.contentPoint({3, 4}) == LayoutPoint{43, 34} && !view.contentPoint({100, 0}),
          "Viewport-to-content translation or right edge was incorrect");
    check(view.reveal({135, 76, 20, 14}).has_value() && view.offset() == LayoutPoint{55, 40} &&
          view.reveal({56, 44, 10, 8}).has_value() && view.offset() == LayoutPoint{55, 40} &&
          view.reveal({80, 25, 120, 60}).has_value() && view.offset() == LayoutPoint{80, 25},
          "Reveal did not minimally expose regular content or align oversized content");
    const auto infinity = std::numeric_limits<double>::infinity();
    check(view.resize({infinity, 0}, {}) == std::unexpected(ErrorCode::invalid_argument) &&
          view.scrollBy({0, infinity}) == std::unexpected(ErrorCode::invalid_argument) &&
          view.reveal({0, 0, -1, 0}) == std::unexpected(ErrorCode::invalid_argument) &&
          view.offset() == LayoutPoint{80, 25}, "Rejected scroll changed geometry");
    check(view.resize({500, 60}, {240, 25}).has_value() && view.offset() == LayoutPoint{} &&
          !view.contentPoint({245, 5}) && !view.contentPoint({5, 25}),
          "Scroll exposed blank content after shrinking");
    const auto largest = std::numeric_limits<double>::max();
    check(view.resize({1, 1}, {largest, largest}).has_value() &&
          view.scrollTo({largest, largest}).has_value() &&
          view.scrollBy({largest, -largest}).has_value() && view.offset() == LayoutPoint{largest, 0},
          "Finite scroll deltas overflowed the published offset");
}

void listRangeSelectionAndRollback() {
    ListView list;
    check(list.resize({80, 31}, 10).has_value() &&
          list.setItems(std::array<ListItemKey, 6>{9, 0, 12, 11, 18, 21}).has_value() &&
          list.scrollTo(3).has_value() && list.visibleRange() == ListRange{0, 4},
          "Partially visible rows were not realized");
    const auto top = list.visibleRow(0);
    const auto last = list.visibleRow(3);
    check(top && top->bounds == LayoutRect{0, -3, 80, 10} && top->hit_bounds == LayoutRect{0, 0, 80, 7} &&
          last && last->hit_bounds == LayoutRect{0, 27, 80, 4} && !list.visibleRow(4) &&
          list.hitTest({4, std::nextafter(7.0, 0.0)})->key == 9 && list.hitTest({4, 7})->key == 0 &&
          !list.hitTest({80, 3}) && !list.hitTest({4, 31}),
          "List used unbounded or non-half-open hit geometry");
    check(list.select(0).has_value() && list.visibleRow(1)->selected && list.scrollTo(200).has_value() &&
          list.scroll().offset().y == 29 && list.selection() == 0 && list.visibleRange() == ListRange{2, 6},
          "Scrolling cleared a selection or missed the final row");

    check(list.scrollTo(13).has_value() &&
          list.setItems(std::array<ListItemKey, 7>{16, 9, 0, 12, 11, 18, 21}).has_value() &&
          list.selection() == 0 && list.indexOf(0) == 2 && list.scroll().offset().y == 23,
          "Insertion did not retain the top key, clipping and selection");
    check(list.setItems(std::array<ListItemKey, 3>{8, 8, 0}) == std::unexpected(ErrorCode::invalid_argument) &&
          list.resize({80, 31}, std::numeric_limits<double>::max()) == std::unexpected(ErrorCode::limit_exceeded) &&
          list.select(99) == std::unexpected(ErrorCode::stale_handle) && list.itemCount() == 7 &&
          list.scroll().offset().y == 23 && list.selection() == 0, "A rejected list update changed the active frame");
    check(list.resize({60, 25}, 20).has_value() && list.scroll().offset().y == 46 &&
          list.visibleRow(2)->bounds == LayoutRect{0, -6, 60, 20}, "Resize lost the logical row anchor");
    check(list.setItems(std::array<ListItemKey, 3>{18, 21, 16}).has_value() && !list.selection() &&
          list.scroll().offset().y == 35 && list.reveal(18).has_value() && list.scroll().offset().y == 0,
          "Removal did not clear the selected key or clamp the offset");
    check(list.resize({0, 25}, 20).has_value() && list.visibleRange().size() == 0 && !list.hitTest({0, 0}) &&
          list.setItems({}).has_value() && list.itemCount() == 0 && list.scroll().offset().y == 0,
          "Empty viewport or model retained realized rows");
}

void fractionalEdges() {
    ListView list;
    check(list.resize({4, 0.1}, 0.1).has_value() &&
          list.setItems(std::array<ListItemKey, 5>{1, 2, 3, 4, 5}).has_value() &&
          list.scrollTo(0.2).has_value() && list.visibleRange() == ListRange{2, 3} &&
          list.hitTest({1, 0})->key == 3 && !list.hitTest({1, 0.1}),
          "Fractional scroll edges realized an adjacent row");
}
} // namespace

int main() {
    try {
        scrollClampsAndReveals();
        listRangeSelectionAndRollback();
        fractionalEdges();
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}

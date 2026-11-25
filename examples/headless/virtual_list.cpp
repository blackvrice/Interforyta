#include "example.hpp"

#include <graphics-ui/core/controls.hpp>
#include <graphics-ui/core/scroll.hpp>

#include <algorithm>
#include <array>
#include <cstdlib>
#include <iostream>
#include <locale>
#include <numeric>

namespace {
using namespace graphics_ui::example;

constexpr LayoutSize viewport{240, 96};
constexpr double row_height = 18;
constexpr PointerId pointer = 1;

struct FrameCounts {
    std::size_t rows, draws;
};

class VirtualListExample {
public:
    VirtualListExample() {
        checked(tree_->commit(std::array{ComponentSpec{std::nullopt, 1, 1}}), "mount viewport");
        const auto snapshot = checked(tree_->snapshot(), "read viewport");
        target_ = snapshot.components.front().handle;
        const std::array nodes{box(target_, LayoutKind::leaf, viewport.width, viewport.height)};
        frame_ = checked(arrangeLayout(checked(measureLayout(snapshot, nodes), "measure viewport"), {12, 8}),
                         "arrange viewport");
        checked(list.resize(viewport, row_height), "resize list");
        input_ = checked(InputDispatcher::create(*tree_), "create list input");
        button_.emplace(*input_, target_);
        checked(button_->setEnabled(true), "enable list input");
        checked(input_->setHandler(target_, [this](const RoutedEvent& event) noexcept -> EventReply {
            if (const auto* mouse = std::get_if<PointerEvent>(&event.input)) return handlePointer(event, *mouse);
            if (event.phase != EventPhase::target) return {};
            const auto& key = std::get<KeyEvent>(event.input);
            if (key.action != KeyAction::down || key.chord.modifiers != KeyModifiers::none || !list.itemCount())
                return {};
            std::size_t index = list.selection() ? list.indexOf(*list.selection()).value_or(0) : 0;
            switch (key.chord.key) {
            case home_key: index = 0; break;
            case end_key: index = list.itemCount() - 1; break;
            case down_key: if (index < list.itemCount() - 1) ++index; break;
            case up_key: if (index) --index; break;
            default: return {};
            }
            if (const auto item = list.itemKey(index)) {
                if (auto result = list.select(*item); !result) error_ = result.error();
                else if (auto revealed = list.reveal(*item); !revealed) error_ = revealed.error();
            }
            return {true, true};
        }), "bind list input");
    }

    [[nodiscard]] FrameCounts record() {
        const auto range = list.visibleRange();
        std::vector<DrawCommand> paint;
        paint.reserve(2 * range.size());
        StyleProperties text;
        for (auto index = range.first; index < range.past; ++index) {
            const auto row = list.visibleRow(index).value();
            const auto color = row.selected ? RenderColor{23, 96, 150} :
                index % 2 ? RenderColor{31, 39, 54} : RenderColor{23, 31, 45};
            paint.emplace_back(FillRect{row.bounds, color});
            paint.emplace_back(checked(makeText({6, row.bounds.y + 1, row.bounds.width - 12, row.bounds.height - 2},
                "Item " + std::to_string(row.key), text), "record row label"));
        }
        const std::array nodes{RenderNode{target_, true, paint}};
        const auto list_display = checked(buildDisplayList(frame_, nodes), "build list display");
        checked(renderer_.replay(list_display), "replay clipped list");
        const auto recorded = renderer_.recording()->draws();
        const auto bounds = frame_.boxes().front().bounds;
        require(recorded.size() >= range.size() && recorded.size() <= paint.size() &&
            std::ranges::all_of(recorded, [&](const RecordedDraw& draw) {
                const auto& visible = draw.visible_bounds;
                return draw.clip == bounds && visible.x >= bounds.x && visible.y >= bounds.y &&
                    visible.x + visible.width <= bounds.x + bounds.width &&
                    visible.y + visible.height <= bounds.y + bounds.height;
            }), "List paint escaped the viewport");
        return {range.size(), recorded.size()};
    }

    void pointerAction(PointerAction action, LayoutPoint local) {
        const auto bounds = frame_.boxes().front().bounds;
        const LayoutPoint point{bounds.x + local.x, bounds.y + local.y};
        const auto dispatched = checked(input_->dispatchPointer({action, pointer, point.x, point.y, PointerButton::primary},
            frame_.hitTest(point)), "dispatch list pointer");
        require(dispatched.handled && !error_, "List pointer was not handled");
    }

    void click(LayoutPoint local) {
        pointerAction(PointerAction::down, local);
        pointerAction(PointerAction::up, local);
    }

    void key(KeyCode code) {
        const auto dispatched = checked(input_->dispatchKey({KeyAction::down, {code}}), "dispatch list navigation");
        require(dispatched.handled && !error_, "List navigation was not handled");
    }

    ListView list;

private:
    EventReply handlePointer(const RoutedEvent& event, const PointerEvent& pointer_event) noexcept {
        const auto action = button_->handle(event);
        if (!action) {
            error_ = action.error();
            return {};
        }
        if (action->reply.handled) {
            const auto bounds = frame_.boxes().front().bounds;
            const auto row = list.hitTest({pointer_event.x - bounds.x, pointer_event.y - bounds.y});
            if (pointer_event.action == PointerAction::down && !event.pointer_capture)
                pressed_ = row ? std::optional{row->key} : std::nullopt;
            if (action->activated && row && row->key == pressed_)
                if (auto selected = list.select(row->key); !selected) error_ = selected.error();
            if (pointer_event.action == PointerAction::up || pointer_event.action == PointerAction::cancel)
                pressed_.reset();
        }
        return action->reply;
    }

    std::unique_ptr<ComponentTree> tree_ = checked(ComponentTree::create(), "create list tree");
    std::unique_ptr<InputDispatcher> input_;
    std::optional<Button> button_;
    ComponentHandle target_;
    LayoutFrame frame_;
    MockRenderer renderer_;
    std::optional<ListItemKey> pressed_;
    std::optional<ErrorCode> error_;
};

void verify(std::size_t count) {
    VirtualListExample app;
    std::vector<ListItemKey> items(count);
    std::iota(items.begin(), items.end(), ListItemKey{1});
    checked(app.list.setItems(items), "publish list keys");

    constexpr std::size_t frames = 257;
    constexpr std::size_t bound = 7;
    std::size_t max_rows{}, max_draws{}, total_rows{};
    const auto last_offset = static_cast<double>(count) * row_height - viewport.height;
    for (std::size_t frame = 0; frame < frames; ++frame) {
        const auto position = last_offset * (static_cast<double>(frame) / (frames - 1));
        checked(app.list.scrollTo(position), "scroll list");
        const auto counts = app.record();
        require(counts.rows > 0 && counts.rows <= bound, "List exceeded its realized row bound");
        max_rows = std::max(max_rows, counts.rows);
        max_draws = std::max(max_draws, counts.draws);
        total_rows += counts.rows;
    }
    require(app.list.visibleRange().past == count, "Last scroll did not include the final item");

    const auto midway = count / 2;
    checked(app.list.scrollTo(midway * row_height + 4), "scroll to selection probe");
    app.click({12, 2});
    const auto selected = items[midway];
    require(app.list.selection() == selected, "List pointer selected the wrong clipped row");
    app.pointerAction(PointerAction::down, {12, 2});
    checked(app.list.scrollBy(row_height), "replace the row beneath the pointer");
    app.pointerAction(PointerAction::up, {12, 2});
    require(app.list.selection() == selected, "Release selected a row that was recycled during the press");
    checked(app.list.scrollBy(-row_height), "restore the anchor before model update");
    items.insert(items.begin(), count + 1);
    checked(app.list.setItems(items), "insert before viewport");
    require(app.list.selection() == selected && app.list.visibleRange().first == midway + 1 &&
            app.list.visibleRow(midway + 1)->bounds.y == -4, "Insert changed the selected key or viewport anchor");
    checked(app.list.scrollTo(0), "scroll selection offscreen");
    std::ranges::reverse(items);
    checked(app.list.setItems(items), "reverse list");
    require(app.list.selection() == selected && app.list.indexOf(selected) == count - midway - 1,
            "Reorder changed the selected key");
    std::erase(items, selected);
    checked(app.list.setItems(items), "remove selected item");
    require(!app.list.selection() && app.list.select(selected) == std::unexpected(ErrorCode::stale_handle),
            "Removed list selection was retained");
    app.key(end_key);
    require(app.list.selection() == items.back() && app.list.visibleRange().past == items.size(),
            "Keyboard navigation failed to reveal the last item");
    app.key(home_key);
    require(app.list.selection() == items.front() && app.list.visibleRange().first == 0,
            "Keyboard navigation failed to reveal the first item");

    std::cout << "{\"items\":" << count << ",\"frames\":" << frames << ",\"row_bound\":" << bound
              << ",\"max_realized_rows\":" << max_rows << ",\"max_recorded_draws\":" << max_draws
              << ",\"total_realized_rows\":" << total_rows << ",\"selection_checks_passed\":true}\n";
}
} // namespace

int main() {
    try {
        std::cout.imbue(std::locale::classic());
        verify(10000);
        verify(100000);
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}

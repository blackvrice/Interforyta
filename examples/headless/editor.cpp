#include "screen.hpp"

#include "editor_fixture.hpp"

#include <graphics-ui/core/data_views.hpp>

#include <cmath>
#include <iostream>
#include <locale>
#include <sstream>

namespace graphics_ui::example {
namespace {
namespace ef = experiment::editor_fixture;
using Integer = std::int64_t;

enum Id { root, toolbar, save, theme, receipt, panes, hierarchy, center, viewport, console, inspector,
          selection, position_x, position_y, position_z, count };
constexpr std::array axes{position_x, position_y, position_z};
constexpr std::array<std::string_view, axes.size()> axis_labels{"X", "Y", "Z"};
constexpr KeyChord save_chord{83, KeyModifiers::control};
constexpr std::array<std::string_view, 4> node_names{"Scene", ef::nodes[0], ef::nodes[1], ef::nodes[2]};
constexpr ListItemKey scene_key = 0, camera_key = 1, cube_key = 3;
constexpr double row_height = 46;

std::string number(double value) {
    std::ostringstream output;
    output.imbue(std::locale::classic());
    output << std::setprecision(12) << value;
    return output.str();
}

class Editor {
public:
    Editor() {
        const std::array<ComponentSpec, count> specs{{
            {{}, 1, root}, {root, 1, toolbar}, {toolbar, 2, save}, {toolbar, 2, theme}, {toolbar, 2, receipt},
            {root, 1, panes}, {panes, 2, hierarchy}, {panes, 1, center}, {center, 2, viewport}, {center, 2, console},
            {panes, 1, inspector}, {inspector, 2, selection}, {inspector, 2, position_x},
            {inspector, 2, position_y}, {inspector, 2, position_z},
        }};
        screen.mount(specs);
        dark_ = checked(screen.state->define(true), "define Editor theme");
        saves_ = checked(screen.state->define(Integer{0}), "define Editor save receipt");
        const std::array<std::array<double, 3>, 4> coordinates{{
            {{0, 0, 0}}, {{0, 0, 0}}, {{0, 5, 0}}, {{ef::xyz[0], ef::xyz[1], ef::xyz[2]}}
        }};
        for (std::size_t i = 0; i < node_names.size(); ++i) {
            for (std::size_t axis = 0; axis < axes.size(); ++axis)
                coords_[i][axis] = checked(screen.state->define(coordinates[i][axis]), "define Inspector coordinate");
            items_[i] = {i, i == scene_key ? std::nullopt : std::optional{scene_key}, std::string(node_names[i])};
        }
        checked(outline.setModel(items_), "publish Editor hierarchy");
        checked(outline.setExpanded(scene_key, true), "expand Editor hierarchy");
        screen.button(save, [&] { saveProject(); });
        screen.shortcut(root, save_chord, [&] { saveProject(); });
        screen.button(theme, [&] { screen.write(dark_, !dark()); });
        checked(screen.input->setFocusable(screen.handle(hierarchy), true), "enable Editor tree focus");
        screen.on(hierarchy, [&](const RoutedEvent& event) { return routeTree(event); });
        for (std::size_t i = 0; i < axes.size(); ++i) {
            edits_[i].emplace(*screen.input, screen.handle(axes[i]), 32);
            checked(edits_[i]->setEnabled(true), "enable Inspector input");
            screen.on(axes[i], [this, i](const RoutedEvent& event) {
                return checked(edits_[i]->handle(event), "route Inspector input");
            });
        }
        render();
    }

    void render() {
        constexpr std::array<std::string_view, count> roles{
            "background", "plain", "surface", "surface", "plain", "plain", "surface", "plain", "background",
            "surface", "surface", "heading", "background", "background", "background"};
        screen.style(ef::width, dark(), roles);
        std::array<LayoutNode, count> layout;
        const auto slot = [&](Id id, LayoutKind kind, double width, std::optional<double> height = {}) -> LayoutStyle& {
            layout[id] = box(screen.handle(id), kind, width, height);
            return layout[id].style;
        };
        slot(root, LayoutKind::column, ef::width, ef::height);
        auto& tools = slot(toolbar, LayoutKind::row, ef::width, 80);
        tools.padding = {16, 16, 16, 0};
        tools.gap = screen_tokens::small;
        slot(save, LayoutKind::leaf, 120, 34);
        slot(theme, LayoutKind::leaf, 144, 34);
        slot(receipt, LayoutKind::leaf, 300, 34);
        constexpr auto height = ef::height - 96;
        slot(panes, LayoutKind::row, ef::width, height);
        slot(hierarchy, LayoutKind::leaf, ef::left, height);
        auto& main = slot(center, LayoutKind::column, ef::center, height);
        main.padding = {16, 16, 16, 16};
        main.gap = screen_tokens::medium;
        slot(viewport, LayoutKind::leaf, ef::center - 32, height - 160);
        slot(console, LayoutKind::leaf, ef::center - 32, 112);
        auto& properties = slot(inspector, LayoutKind::column, ef::right, height);
        properties.padding = {16, 16, 16, 16};
        properties.gap = screen_tokens::small;
        slot(selection, LayoutKind::leaf, ef::right - 32, 42);
        for (const auto axis : axes) slot(axis, LayoutKind::leaf, ef::right - 32, 38);
        screen.arrange(layout);

        for (const auto id : {root, save, theme, hierarchy, viewport, console, inspector}) screen.shade(id);
        screen.label(save, "Save");
        screen.label(theme, "Theme");
        screen.label(receipt, "Saved: " + std::to_string(saveCount()));
        screen.label(viewport, ef::viewport, {16, 16});
        screen.label(console, "Console", {16, 8});
        for (std::size_t i = 0; i < ef::console.size(); ++i) screen.label(console, ef::console[i], {16, 36 + 24.0 * i});

        const auto selected = outline.selection();
        screen.label(selection, selected ? "Selected: " + std::string(node_names[*selected]) : "Inspector");
        for (std::size_t i = 0; i < axes.size(); ++i) {
            screen.shade(axes[i]);
            screen.label(axes[i], std::string(axis_labels[i]) + ": " + (selected ? number(coordinate(*selected, i)) : "--"));
        }

        const auto bounds = screen.geometry(hierarchy);
        checked(outline.resize({bounds.width, bounds.height}, row_height), "size Editor tree");
        const auto range = outline.rows().visibleRange();
        for (auto i = range.first; i < range.past; ++i) {
            const auto node = outline.visibleRow(i).value();
            if (node.row.selected)
                screen.draws(hierarchy).emplace_back(FillRect{{0, node.row.bounds.y, 4, row_height},
                    rgb((dark() ? screen_tokens::dark : screen_tokens::light).accent)});
            screen.label(hierarchy, node.label, {16 + 16.0 * node.depth, node.row.bounds.y + 10});
        }
        screen.publish();
    }

    LayoutPoint point(ListItemKey key) const {
        const auto bounds = screen.geometry(hierarchy);
        const auto row = outline.rows().visibleRow(*outline.rows().indexOf(key)).value();
        return {bounds.x + 30, bounds.y + row.bounds.y + row.bounds.height / 2};
    }

    void clickNode(ListItemKey key) {
        require(screen.click(point(key)), "Editor tree click was not routed");
        render();
    }

    void drag(ListItemKey from, LayoutPoint to, PointerAction terminal = PointerAction::up) {
        require(screen.pointer(PointerAction::down, point(from)) && screen.pointer(PointerAction::move, to) &&
                screen.pointer(terminal, to), "Editor drag gesture was not routed through capture");
        require(!checked(screen.input->capturedPointer(screen_pointer), "verify released drag capture"), "Editor drag left capture active");
        render();
    }

    Result<void> edit(std::size_t axis, TextInput::EditSession session, std::string_view text) {
        auto current = edits_[axis]->commit(session, text);
        if (!current) return std::unexpected(current.error());
        const auto selected = outline.selection();
        if (!selected) return std::unexpected(ErrorCode::invalid_argument);
        double value{};
        std::istringstream input(*current);
        input.imbue(std::locale::classic());
        if (!(input >> std::noskipws >> value) || !input.eof() || !std::isfinite(value))
            return std::unexpected(ErrorCode::invalid_argument);
        screen.write(coords_[*selected][axis], value);
        return {};
    }

    TextInput::EditSession session(std::size_t axis) {
        screen.click(axes[axis]);
        return checked(edits_[axis]->beginInput(), "begin Inspector focus session").value();
    }

    double coordinate(ListItemKey item, std::size_t axis) const { return screen.read<double>(coords_[item][axis]); }
    Integer saveCount() const { return screen.read<Integer>(saves_); }
    bool dark() const { return screen.read<bool>(dark_); }

    struct DropReceipt { ListItemKey source, target, parent; };
    Screen<Id, count> screen;
    TreeView outline;
    std::vector<DropReceipt> drops;

private:
    struct Gesture { ListItemKey source; LayoutPoint start; bool moved{}; };

    void saveProject() { screen.write(saves_, saveCount() + 1); }

    EventReply routeTree(const RoutedEvent& event) {
        const auto* pointer = std::get_if<PointerEvent>(&event.input);
        if (!pointer || pointer->pointer != screen_pointer) return {};
        const auto bounds = screen.geometry(hierarchy);
        const auto hit = event.pointer_hit == screen.handle(hierarchy)
            ? outline.rows().hitTest({pointer->x - bounds.x, pointer->y - bounds.y}) : std::nullopt;
        if (pointer->action == PointerAction::down && pointer->button == PointerButton::primary && hit) {
            checked(screen.input->setFocus(screen.handle(hierarchy)), "focus Editor hierarchy");
            checked(screen.input->capturePointer(pointer->pointer, screen.handle(hierarchy)), "capture Editor tree gesture");
            gesture_ = Gesture{hit->key, {pointer->x, pointer->y}};
            return {true, true};
        }
        if (!gesture_ || !event.pointer_capture) return {};
        if (pointer->action == PointerAction::move) {
            const auto dx = pointer->x - gesture_->start.x, dy = pointer->y - gesture_->start.y;
            gesture_->moved |= dx * dx + dy * dy >= 16;
        } else if (pointer->action == PointerAction::up || pointer->action == PointerAction::cancel) {
            const auto gesture = *std::exchange(gesture_, std::nullopt);
            if (pointer->action == PointerAction::cancel || !hit) return {true, true};
            if (gesture.moved && gesture.source == cube_key && hit->key == scene_key)
                drops.push_back({gesture.source, hit->key, items_[gesture.source].parent.value()});
            else if (!gesture.moved && hit->key == gesture.source)
                checked(outline.select(hit->key), "select Editor tree row");
        }
        return {true, true};
    }

    StateField dark_, saves_;
    std::array<std::array<StateField, 3>, 4> coords_;
    std::array<TreeItem, 4> items_;
    std::array<std::optional<TextInput>, axes.size()> edits_;
    std::optional<Gesture> gesture_;
};
} // namespace

void editorFixture(const ScreenCapture& capture) {
    Editor editor;
    auto& screen = editor.screen;
    const auto show = [&](std::string_view name) { capture(name, screen.frame, screen.display); };
    require(screen.geometry(root) == LayoutRect{0, 0, ef::width, ef::height} &&
            screen.geometry(hierarchy).width == ef::left && screen.geometry(center).x == ef::left &&
            screen.geometry(center).width == ef::center && screen.geometry(inspector).x == ef::left + ef::center &&
            screen.geometry(inspector).width == ef::right, "Editor fixed panes differ from fixture");
    for (const auto text : node_names) require(screen.shows(text), "Editor hierarchy label missing");
    for (const auto text : ef::console) require(screen.shows(text), "Editor console fixture label missing");
    require(screen.shows(ef::viewport) && screen.shows("Saved: 0") && editor.drops.empty(), "Editor initial receipts or viewport differed");
    show("initial-dark");
    editor.clickNode(cube_key);
    require(editor.outline.selection() == cube_key && screen.shows("Selected: Cube"), "Editor selection did not reach Inspector");
    for (std::size_t i = 0; i < axes.size(); ++i) {
        require(editor.coordinate(cube_key, i) == ef::xyz[i] &&
                screen.shows(std::string(axis_labels[i]) + ": " + number(ef::xyz[i])), "Editor Inspector fixture coordinates differed");
    }
    show("selected-dark");
    const auto session = editor.session(0);
    require(editor.edit(0, session, "nan") == std::unexpected(ErrorCode::invalid_argument) &&
            editor.coordinate(cube_key, 0) == ef::xyz[0], "Editor accepted invalid Inspector input");
    checked(editor.edit(0, session, "2.5"), "apply Inspector edit");
    editor.render();
    require(screen.shows("X: 2.5"), "Editor edit did not reach paint");
    editor.clickNode(camera_key);
    require(screen.shows("Selected: Camera") && screen.shows("X: 0") &&
            editor.edit(0, session, "9") == std::unexpected(ErrorCode::stale_handle), "Editor retained a stale Inspector edit session");
    editor.clickNode(cube_key);
    require(editor.coordinate(cube_key, 0) == 2.5 && screen.shows("X: 2.5"), "Editor lost per-node edit");
    require(checked(screen.input->dispatchKey({KeyAction::down, save_chord}), "dispatch Editor Ctrl+S").handled,
            "Editor shortcut was unhandled");
    screen.rethrow();
    editor.render();
    require(editor.saveCount() == 1 && screen.shows("Saved: 1"), "Editor shortcut produced wrong receipt");
    screen.click(save);
    editor.render();
    require(editor.saveCount() == 2 && screen.shows("Saved: 2"), "Editor toolbar Save produced wrong receipt");

    editor.drag(cube_key, {500, 64});
    editor.drag(camera_key, editor.point(scene_key));
    editor.drag(cube_key, editor.point(scene_key), PointerAction::cancel);
    require(editor.drops.empty(), "Editor accepted an outside, foreign payload or cancelled drop");
    editor.drag(cube_key, editor.point(scene_key));
    require(editor.drops.size() == 1 && editor.drops[0].source == cube_key && editor.drops[0].target == scene_key &&
            editor.drops[0].parent == scene_key, "Editor drop did not deliver the required payload");
    editor.drag(cube_key, editor.point(scene_key));
    require(editor.drops.size() == 2, "Editor repeat drop did not deliver exactly once");
    show("drop-dark");
    screen.click(theme);
    screen.click(save);
    editor.render();
    require(!editor.dark() && editor.saveCount() == 3 && screen.shows("Saved: 3") && screen.shows("Selected: Cube") &&
            editor.outline.selection() == cube_key && editor.coordinate(cube_key, 0) == 2.5 &&
            std::get<FillRect>(screen.mock.recording()->draws().front().command).color == rgb(screen_tokens::light.background),
            "Editor theme or final model/paint differed");
    show("final-light");
    std::cout << "{\"screen\":\"editor\",\"saves\":" << editor.saveCount() << ",\"drops\":" << editor.drops.size()
              << ",\"selected\":\"Cube\",\"x\":2.5,\"status\":\"passed\"}\n";
}

} // namespace graphics_ui::example

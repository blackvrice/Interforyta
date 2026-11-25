#include "screen.hpp"

#include "dashboard_fixture.hpp"
#include "m1_fixture.hpp"

#include <graphics-ui/core/scroll.hpp>

#include <cmath>
#include <iostream>
#include <numeric>

namespace graphics_ui::example {
namespace {
namespace df = experiment::dashboard_fixture;
namespace mf = experiment::m1_fixture;
using Integer = std::int64_t;

enum Id : ComponentKey { root, sidebar, main_panel, title, toolbar, ready, top, end, update, theme, fail, latency, retry,
          status, cards, first_card, second_card, third_card, fourth_card, chart, listing, count };
enum class Phase : Integer { loading, ready, error };

constexpr std::array<Id, 4> card_ids{first_card, second_card, third_card, fourth_card};
constexpr std::array<Id, 8> action_ids{ready, top, end, update, theme, fail, latency, retry};
constexpr std::array<std::string_view, action_ids.size()> action_labels{
    "Load", "Top", "End", "Update row", "Theme", "Disconnect", "Latency", "Retry"};

class Dashboard {
public:
    explicit Dashboard(bool modified) : screen(modified ? Screen<Id, count>::Design{mf::medium, mf::font_px, rgb(mf::accent)}
                                                        : Screen<Id, count>::Design{}), modified_(modified) {
        phase_ = checked(screen.state->define(Integer(Phase::loading)), "define Dashboard phase");
        dark_ = checked(screen.state->define(true), "define Dashboard theme");
        latency_ = checked(screen.state->define(Integer{mf::initial_latency}), "define Watch latency");
        std::vector<ListItemKey> keys(df::count);
        std::iota(keys.begin(), keys.end(), ListItemKey{0});
        checked(rows.setItems(keys), "publish Dashboard row keys");
        render();
        screen.button(ready, [&] { setPhase(Phase::ready); });
        screen.button(top, [&] { checked(rows.scrollTo(0), "return to start"); });
        screen.button(end, [&] { checked(rows.reveal(df::selection), "scroll to last fixture row"); });
        screen.button(update, [&] { updated_ = rows.selection(); });
        screen.button(theme, [&] { screen.write(dark_, !dark()); });
        screen.button(fail, [&] { setPhase(Phase::error); });
        screen.button(retry, [&] { setPhase(Phase::ready); });
        screen.button(latency, [&] { screen.write(latency_, Integer{mf::updated_latency}); });
        row_button_.emplace(*screen.input, screen.handle(listing));
        checked(row_button_->setEnabled(true), "enable Dashboard row input");
        screen.on(listing, [&](const RoutedEvent& event) {
            const auto action = checked(row_button_->handle(event), "handle Dashboard row pointer");
            if (const auto* pointer = std::get_if<PointerEvent>(&event.input); pointer && action.reply.handled) {
                const auto bounds = screen.geometry(listing);
                const auto hit = rows.hitTest({pointer->x - bounds.x, pointer->y - bounds.y});
                if (pointer->action == PointerAction::down && !event.pointer_capture)
                    pressed_ = hit ? std::optional{hit->key} : std::nullopt;
                if (action.activated && hit && hit->key == pressed_)
                    checked(rows.select(hit->key), "select Dashboard row");
                if (pointer->action == PointerAction::up || pointer->action == PointerAction::cancel) pressed_.reset();
            }
            return action.reply;
        });
    }

    void render(double width = df::width) {
        const auto ready_now = phase() == Phase::ready;
        const auto wide = width >= df::breakpoint;
        columns = modified_ ? (wide ? 4u : 2u) : (wide ? 3u : 1u);
        const auto card_count = modified_ ? 4u : 3u;
        const auto sidebar_width = wide ? df::sidebar_width : 0;
        const double main_width = width - sidebar_width;
        constexpr double padding = 24, card_height = 48;
        const double body_width = main_width - 2 * padding;
        std::array<ComponentSpec, count> specs;
        const auto set = [&](Id id, std::optional<std::size_t> parent, bool visible = true) {
            specs[id] = {parent, 1, id, visible};
        };
        set(root, {});
        set(sidebar, root, wide);
        set(main_panel, root);
        set(title, main_panel);
        set(toolbar, main_panel);
        set(ready, toolbar, phase() == Phase::loading);
        for (const auto id : {top, end, update}) set(id, toolbar, ready_now);
        set(theme, toolbar);
        set(fail, toolbar, ready_now);
        set(latency, toolbar, ready_now && modified_);
        set(retry, toolbar, phase() == Phase::error);
        set(status, main_panel, !ready_now);
        set(cards, main_panel, ready_now);
        for (std::size_t i = 0; i < card_ids.size(); ++i) set(card_ids[i], cards, i < card_count);
        set(chart, main_panel, ready_now);
        set(listing, main_panel, ready_now);
        screen.mount(specs);
        constexpr std::array<std::string_view, count> roles{
            "background", "surface", "plain", "heading", "plain", "surface", "surface", "surface", "surface",
            "surface", "surface", "surface", "surface", "error", "plain", "surface", "surface", "surface", "surface",
            "accent", "surface"};
        screen.style(width, dark(), roles);
        std::array<LayoutNode, count> layout;
        const auto slot = [&](Id id, LayoutKind kind, double w, std::optional<double> h = {}) -> LayoutStyle& {
            layout[id] = box(screen.handle(id), kind, w, h);
            return layout[id].style;
        };
        slot(root, LayoutKind::row, width, df::height);
        slot(sidebar, LayoutKind::leaf, df::sidebar_width, df::height);
        auto& main = slot(main_panel, LayoutKind::column, main_width);
        main.padding = {padding, padding, padding, padding};
        main.gap = screen.properties(main_panel).gap;
        slot(title, LayoutKind::leaf, body_width, 38);
        slot(toolbar, LayoutKind::row, body_width).gap = screen_tokens::small;
        for (const auto id : action_ids) slot(id, LayoutKind::leaf, 108, 34);
        slot(status, LayoutKind::leaf, body_width, 42);
        auto& grid = slot(cards, LayoutKind::grid, body_width);
        grid.gap = screen_tokens::small;
        grid.grid_columns = columns;
        for (const auto id : card_ids) slot(id, LayoutKind::leaf, body_width, card_height);
        slot(chart, LayoutKind::leaf, body_width, 116);
        slot(listing, LayoutKind::leaf, body_width, df::viewport_height);
        screen.arrange(layout);

        screen.shade(root);
        if (wide) {
            screen.shade(sidebar);
            screen.label(sidebar, "Workspace", {20, 24});
            screen.label(sidebar, "Overview", {20, 60});
        }
        screen.label(title, "Dashboard");
        for (std::size_t i = 0; i < action_ids.size(); ++i) {
            if (screen.visible(action_ids[i])) {
                screen.shade(action_ids[i]);
                screen.label(action_ids[i], action_labels[i]);
            }
        }
        if (ready_now) {
            for (std::size_t i = 0; i < df::cards.size(); ++i) metricCard(card_ids[i], df::cards[i]);
            if (modified_) metricCard(fourth_card, "Latency: " + std::to_string(latencyMs()) + " ms");
            paintData();
        } else {
            screen.label(status, phase() == Phase::loading ? "Loading" : df::error);
        }
        screen.publish();
    }

    void lastClick() {
        const auto index = rows.indexOf(df::selection).value();
        const auto rect = rows.visibleRow(index).value().hit_bounds;
        const auto bounds = screen.geometry(listing);
        require(screen.click({bounds.x + 8, bounds.y + rect.y + rect.height / 2}), "Dashboard final row click failed");
    }

    std::size_t submittedRows() const {
        return std::ranges::count_if(screen.mock.recording()->draws(), [](const RecordedDraw& draw) {
            const auto* label = std::get_if<DrawText>(&draw.command);
            return label && (label->utf8.starts_with("Item ") || label->utf8.starts_with("Updated Item "));
        });
    }
    bool dark() const { return screen.read<bool>(dark_); }
    Integer latencyMs() const { return screen.read<Integer>(latency_); }
    RenderColor accent() const { return screen.properties(chart).fill; }
    Screen<Id, count> screen;
    ListView rows;
    unsigned columns{};

private:
    Phase phase() const { return Phase(screen.read<Integer>(phase_)); }
    void setPhase(Phase value) { screen.write(phase_, Integer(value)); }

    void metricCard(Id id, std::string_view value) {
        screen.shade(id);
        screen.draws(id).emplace_back(FillRect{{0, 0, 4, screen.geometry(id).height}, accent()});
        screen.label(id, value, {14, 11});
    }

    void paintData() {
        const auto chart_bounds = screen.geometry(chart);
        screen.draws(chart).emplace_back(FillRect{{0, 0, chart_bounds.width, chart_bounds.height}, screen.properties(listing).fill});
        screen.label(chart, "Activity");
        const auto column = (chart_bounds.width - 48) / df::chart.size();
        const auto maximum = *std::ranges::max_element(df::chart);
        for (std::size_t i = 0; i < df::chart.size(); ++i) {
            const auto height = 66.0 * df::chart[i] / maximum;
            screen.draws(chart).emplace_back(FillRect{{24 + i * column, 100 - height, column * 0.56, height}, accent()});
        }
        const auto bounds = screen.geometry(listing);
        checked(rows.resize({bounds.width, bounds.height}, df::row_height), "size Dashboard viewport");
        screen.shade(listing);
        const auto range = rows.visibleRange();
        for (auto index = range.first; index < range.past; ++index) {
            const auto row = rows.visibleRow(index).value();
            if (row.selected) screen.draws(listing).emplace_back(FillRect{{0, row.bounds.y, 4, row.bounds.height}, accent()});
            const auto label = (row.key == updated_ ? "Updated Item " : "Item ") + std::to_string(row.key);
            screen.label(listing, label, {12, row.bounds.y + 8});
        }
    }
    const bool modified_;
    StateField phase_, dark_, latency_;
    std::optional<Button> row_button_;
    std::optional<ListItemKey> pressed_, updated_;
};
} // namespace

void dashboardFixture(bool modified, const ScreenCapture& capture) {
    Dashboard scene(modified);
    auto& screen = scene.screen;
    const auto show = [&](std::string_view name) { capture(name, screen.frame, screen.display); };
    const auto click = [&](Id id, double width = df::width) { screen.click(id); scene.render(width); };
    const auto label = std::to_string(df::selection);
    const auto chartTop = [&] { return screen.geometry(chart).y; };
    std::size_t peak{};
    const auto bounded = [&] {
        const auto actual = scene.submittedRows();
        require(scene.rows.itemCount() == df::count && actual > 0 && actual == scene.rows.visibleRange().size() && actual <= 20,
                "Dashboard did not bound submitted rows for the 100k fixture");
        peak = std::max(peak, actual);
    };
    const auto grid = [&](bool wide) {
        const auto required = modified ? (wide ? 4u : 2u) : (wide ? 3u : 1u);
        require(scene.columns == required && screen.visible(sidebar) == wide, "Dashboard responsive columns or sidebar differed");
        const auto first = screen.geometry(first_card);
        const auto total = modified ? card_ids.size() : df::cards.size();
        for (std::size_t i = 0; i < total; ++i) {
            const auto box = screen.geometry(card_ids[i]);
            require(std::abs(box.x - (first.x + i % required * (first.width + screen_tokens::small))) < 0.000001 &&
                    box.y == first.y + i / required * (first.height + screen_tokens::small) &&
                    std::abs(box.width - first.width) < 0.000001 && box.height == first.height,
                    "Dashboard card did not occupy its grid cell");
        }
        require(chartTop() - (screen.geometry(modified ? fourth_card : third_card).y + first.height) ==
                (modified ? mf::medium : screen_tokens::medium), "Dashboard card-to-chart spacing differed from the token");
    };

    require(screen.shows("Loading") && !screen.visible(listing), "Dashboard loading mixed ready content");
    click(ready);
    grid(true);
    bounded();
    require(screen.geometry(root) == LayoutRect{0, 0, df::width, df::height} && scene.rows.visibleRange().first == 0,
            "Dashboard wide fixture or first row differed");
    for (const auto title : df::cards) require(screen.shows(title), "Dashboard metric card is missing");
    const auto chart_bounds = screen.geometry(chart);
    std::vector<double> plotted;
    for (const auto& draw : screen.mock.recording()->draws()) {
        const auto* bar = std::get_if<FillRect>(&draw.command);
        if (bar && draw.clip == chart_bounds && bar->color == scene.accent()) plotted.push_back(bar->bounds.height);
    }
    require(plotted.size() == df::chart.size(), "Dashboard chart did not submit every fixture bar");
    for (std::size_t i = 0; i < plotted.size(); ++i)
        require(plotted[i] == 66.0 * df::chart[i] / *std::ranges::max_element(df::chart), "Dashboard bar height did not bind its datum");
    show("wide-dark");
    if (modified) {
        require(scene.latencyMs() == mf::initial_latency && screen.shows("Latency: 24 ms") &&
                screen.properties(fourth_card).font.em_size == mf::font_px, "M1 initial card binding or font differed");
        click(latency);
        require(scene.latencyMs() == mf::updated_latency && screen.shows("Latency: 42 ms"), "M1 model update did not repaint");
        show("bound-dark");
    }
    click(end);
    bounded();
    require(screen.shows("Item " + label), "Dashboard final row is not in the display list");
    scene.lastClick();
    click(update);
    require(scene.rows.selection() == df::selection && screen.shows("Updated Item " + label), "Dashboard selection or edit was lost");
    if (!modified) show("end-dark");
    click(top);
    bounded();
    require(scene.rows.selection() == df::selection && !screen.shows("Updated Item " + label), "Dashboard offscreen selection changed");
    click(end);
    require(screen.shows("Updated Item " + label), "Dashboard edit disappeared on return");

    constexpr double narrow = 800;
    scene.render(narrow);
    grid(false);
    bounded();
    require(screen.geometry(root).width == narrow && (!modified || screen.shows("Latency: 42 ms")), "Dashboard narrow binding differed");
    show("narrow-dark");
    click(theme, narrow);
    require(!scene.dark() && std::get<FillRect>(screen.mock.recording()->draws().front().command).color ==
            rgb(screen_tokens::light.background), "Dashboard Light did not repaint the background");
    show("narrow-light");
    click(fail, narrow);
    require(screen.shows(df::error) && !screen.visible(listing) && !screen.shows(df::cards[0]), "Dashboard error included ready content");
    show("error-light");
    click(retry, narrow);
    require(screen.visible(listing) && scene.rows.selection() == df::selection && screen.shows("Updated Item " + label) &&
            (!modified || screen.shows("Latency: 42 ms")), "Retry lost bound Dashboard state");
    scene.render();
    grid(true);
    show("wide-light");
    std::cout << "{\"screen\":\"" << (modified ? "m1" : "dashboard") << "\",\"model_rows\":" << scene.rows.itemCount()
              << ",\"peak_submitted_rows\":" << peak << ",\"selected\":" << *scene.rows.selection()
              << ",\"wide_columns\":" << scene.columns << ",\"latency_ms\":" << (modified ? std::to_string(scene.latencyMs()) : "null")
              << ",\"status\":\"passed\"}\n";
}

} // namespace graphics_ui::example

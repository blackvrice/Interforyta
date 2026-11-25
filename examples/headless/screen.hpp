#pragma once

#include "example.hpp"
#include "screen_tokens.hpp"
#include "screens.hpp"

#include <graphics-ui/core/controls.hpp>
#include <graphics-ui/core/state_store.hpp>
#include <graphics-ui/core/style.hpp>

#include <algorithm>
#include <exception>
#include <ranges>

namespace graphics_ui::example {

inline constexpr PointerId screen_pointer = 1;

inline RenderColor rgb(std::uint32_t packed) noexcept {
    return {std::uint8_t(packed >> 16), std::uint8_t(packed >> 8), std::uint8_t(packed)};
}

inline ThemeDefinition screenTheme(bool dark, double medium, double body, std::optional<RenderColor> accent) {
    const auto palette = dark ? screen_tokens::dark : screen_tokens::light;
    ThemeDefinition theme{{
        {"background", rgb(palette.background)}, {"surface", rgb(palette.surface)}, {"ink", rgb(palette.ink)},
        {"accent", accent.value_or(rgb(palette.accent))}, {"error", rgb(palette.error)}, {"medium", medium},
        {"body", StyleFont{1, body}}, {"heading", StyleFont{1, screen_tokens::heading}}
    }, {}};
    for (const auto role : {"background", "surface", "accent", "error", "plain", "heading"}) {
        StylePatch patch;
        patch.gap = StyleTokenRef<double>{"medium"};
        patch.ink = StyleTokenRef<RenderColor>{role == std::string_view("error") ? "error" : "ink"};
        patch.font = StyleTokenRef<StyleFont>{role == std::string_view("heading") ? "heading" : "body"};
        if (role == std::string_view("surface") || role == std::string_view("background") || role == std::string_view("accent"))
            patch.fill = StyleTokenRef<RenderColor>{role};
        theme.rules.push_back({StyleLayer::role, role, {}, std::move(patch)});
    }
    return theme;
}

template<class Id, std::size_t Count>
class Screen {
public:
    struct Design {
        double medium = screen_tokens::medium, body = screen_tokens::body;
        std::optional<RenderColor> accent;
    };

    explicit Screen(Design design = {}) : tree(checked(ComponentTree::create(), "create screen tree")),
        state(checked(StateStore::create(*tree), "create screen state")),
        input(checked(InputDispatcher::create(*tree), "create screen input")), design_(design) {}

    void mount(std::span<const ComponentSpec> specs) {
        checked(tree->commit(specs), "mount screen");
        model = checked(tree->snapshot(), "snapshot screen");
        for (const auto& component : model.components) handles_.at(component.key) = component.handle;
    }

    void style(double width, bool dark, const std::array<std::string_view, Count>& roles) {
        std::vector<StyleNode> targets;
        for (const auto& component : model.components) {
            if (component.effectively_visible) targets.push_back({component.handle, roles.at(component.key), {}, {}, {}, {}});
        }
        const auto result = dark_ == dark ? styles_.update(model, targets, width)
            : styles_.reload(screenTheme(dark, design_.medium, design_.body, design_.accent), model, targets, width);
        if (!result) throw std::runtime_error("Resolve screen style: " + result.error().name);
        dark_ = dark;
    }

    void arrange(std::span<const LayoutNode> layout) {
        frame = checked(arrangeLayout(checked(measureLayout(model, layout), "measure screen")), "arrange screen");
        for (auto& draws : paint_) draws.clear();
    }

    void publish() {
        std::vector<RenderNode> nodes;
        for (const auto& item : model.components) {
            const auto& draws = paint_.at(item.key);
            if (!draws.empty()) nodes.push_back({item.handle, true, draws});
        }
        display = checked(buildDisplayList(frame, nodes), "record screen");
        checked(mock.replay(display), "replay screen");
    }

    template<class Callback>
    void on(Id id, Callback callback) {
        checked(input->setHandler(handle(id), [this, callback = std::move(callback)](const RoutedEvent& event) noexcept {
            if (event.phase != EventPhase::target) return EventReply{};
            try { return callback(event); }
            catch (...) { failure_ = std::current_exception(); return EventReply{}; }
        }), "register screen input");
    }

    template<class Callback>
    void button(Id id, Callback callback) {
        auto& control = buttons_[index(id)].emplace(*input, handle(id));
        checked(control.setEnabled(true), "enable screen button");
        on(id, [&control, callback = std::move(callback)](const RoutedEvent& event) {
            const auto action = checked(control.handle(event), "route button input");
            if (action.activated) callback();
            return action.reply;
        });
    }

    template<class Callback>
    void shortcut(Id id, KeyChord chord, Callback callback) {
        checked(input->setShortcut(handle(id), chord, [this, callback = std::move(callback)](const KeyEvent&) noexcept {
            try { callback(); return true; }
            catch (...) { failure_ = std::current_exception(); return false; }
        }), "register screen shortcut");
    }

    bool pointer(PointerAction action, LayoutPoint point) {
        const auto result = checked(input->dispatchPointer({action, screen_pointer, point.x, point.y, PointerButton::primary},
            frame.hitTest(point)), "route screen pointer");
        rethrow();
        return result.handled;
    }

    bool click(LayoutPoint point) {
        const auto down = pointer(PointerAction::down, point);
        const auto up = pointer(PointerAction::up, point);
        return down && up;
    }

    void click(Id id) {
        const auto& bounds = geometry(id);
        require(click({bounds.x + bounds.width / 2, bounds.y + bounds.height / 2}), "Screen button did not handle pointer");
    }

    template<class T>
    T read(StateField field) const { return std::get<T>(checked(state->read(field), "read screen field")); }
    void write(StateField field, StateValue value) {
        checked(state->transact(std::array{StateWrite{field, std::move(value)}}), "write screen field");
    }

    ComponentHandle handle(Id id) const { return handles_[index(id)]; }
    LayoutRect geometry(Id id) const {
        const auto found = std::ranges::find(frame.boxes(), handle(id), &LayoutBox::component);
        require(found != frame.boxes().end(), "Expected component has no layout box");
        return found->bounds;
    }
    bool visible(Id id) const { return std::ranges::find(frame.boxes(), handle(id), &LayoutBox::component) != frame.boxes().end(); }
    const StyleProperties& properties(Id id) const {
        const auto* found = styles_.frame().find(handle(id));
        require(found, "Expected component has no style");
        return found->properties;
    }
    std::vector<DrawCommand>& draws(Id id) { return paint_[index(id)]; }

    void shade(Id id) {
        const auto bounds = geometry(id);
        draws(id).emplace_back(FillRect{{0, 0, bounds.width, bounds.height}, properties(id).fill});
    }

    void label(Id id, std::string_view text, LayoutPoint origin = {8, 4}) {
        const auto bounds = geometry(id);
        const auto& style = properties(id);
        draws(id).emplace_back(checked(makeText({origin.x, origin.y, std::max(0.0, bounds.width - origin.x - 6),
            style.font.em_size + 4}, text, style), "record screen label"));
    }

    bool shows(std::string_view text) const {
        return std::ranges::any_of(mock.recording()->draws(), [&](const RecordedDraw& draw) {
            const auto* label = std::get_if<DrawText>(&draw.command);
            return label && label->utf8 == text;
        });
    }

    void rethrow() { if (const auto error = std::exchange(failure_, {})) std::rethrow_exception(error); }

    std::unique_ptr<ComponentTree> tree;
    std::unique_ptr<StateStore> state;
    std::unique_ptr<InputDispatcher> input;
    ComponentSnapshot model;
    LayoutFrame frame;
    DisplayList display;
    MockRenderer mock;

private:
    static std::size_t index(Id id) noexcept { return static_cast<std::size_t>(id); }
    const Design design_;
    std::array<ComponentHandle, Count> handles_;
    std::array<std::vector<DrawCommand>, Count> paint_;
    std::array<std::optional<Button>, Count> buttons_;
    StyleEngine styles_;
    std::optional<bool> dark_;
    std::exception_ptr failure_;
};

} // namespace graphics_ui::example

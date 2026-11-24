#pragma once

#include "example.hpp"

#include <graphics-ui/core/controls.hpp>
#include <graphics-ui/core/state_store.hpp>
#include <graphics-ui/core/style.hpp>

#include <algorithm>
#include <array>
#include <exception>
#include <iostream>

namespace graphics_ui::example {
using Integer = std::int64_t;

enum class Control : ComponentKey { root, title, row, volume, notifications, language, username, dark, save, status };
constexpr auto key(Control control) { return static_cast<ComponentKey>(control); }
constexpr KeyChord save_shortcut{83, KeyModifiers::control};
constexpr PointerId pointer_id = 1;
constexpr std::array<std::string_view, 3> languages{"English", "한국어", "日本語"};

inline ThemeDefinition settingsTheme(bool dark) {
    ThemeDefinition theme{{
        {"background", dark ? RenderColor{24, 32, 48} : RenderColor{242, 245, 252}},
        {"tile", dark ? RenderColor{46, 58, 80} : RenderColor{220, 229, 245}},
        {"ink", dark ? RenderColor{244, 248, 255} : RenderColor{23, 34, 55}},
        {"disabled", RenderColor{102, 52, 52}},
        {"panel.padding", LayoutInsets{10, 8, 10, 8}},
        {"compact.padding", LayoutInsets{8, 6, 8, 6}},
        {"gap", 6.0}, {"compact.gap", 4.0},
        {"body.font", StyleFont{1, 12}}, {"title.font", StyleFont{1, 16}},
    }, {}};
    StylePatch panel;
    panel.fill = StyleTokenRef<RenderColor>{"background"};
    panel.padding = StyleTokenRef<LayoutInsets>{"panel.padding"};
    panel.gap = StyleTokenRef<double>{"gap"};
    StylePatch compact;
    compact.padding = StyleTokenRef<LayoutInsets>{"compact.padding"};
    compact.gap = StyleTokenRef<double>{"compact.gap"};
    StylePatch row;
    row.gap = StyleTokenRef<double>{"gap"};
    StylePatch control;
    control.fill = StyleTokenRef<RenderColor>{"tile"};
    control.ink = StyleTokenRef<RenderColor>{"ink"};
    control.font = StyleTokenRef<StyleFont>{"body.font"};
    StylePatch title;
    title.font = StyleTokenRef<StyleFont>{"title.font"};
    StylePatch disabled;
    disabled.fill = StyleTokenRef<RenderColor>{"disabled"};
    theme.rules = {{StyleLayer::role, "panel", {}, panel}, {StyleLayer::role, "panel", {0, 280}, compact},
                   {StyleLayer::role, "row", {}, row}, {StyleLayer::role, "control", {}, control},
                   {StyleLayer::class_name, "title", {}, title}, {StyleLayer::state, "disabled", {}, disabled}};
    return theme;
}

class Settings {
public:
    Settings()
        : tree_(checked(ComponentTree::create(), "create settings tree")),
          store_(checked(StateStore::create(*tree_), "create settings state")),
          input_(checked(InputDispatcher::create(*tree_), "create settings input")) {
        volume_ = checked(store_->define(Integer{50}, [](const StateValue& value) {
            const auto level = std::get<Integer>(value);
            return level >= 0 && level <= 100;
        }), "define volume");
        notifications_ = checked(store_->define(true), "define notifications");
        language_ = checked(store_->define(std::string(languages[0])), "define language");
        username_ = checked(store_->define(std::string("Guest")), "define username");
        dark_ = checked(store_->define(true), "define theme");
        saves_ = checked(store_->define(Integer{0}), "define save count");
        can_save_ = checked(store_->defineComputed(StateType::boolean,
            [name = username_](const StateReader& read) -> Result<StateValue> {
                const auto value = read.read(name);
                if (!value) return std::unexpected(value.error());
                return !std::get<std::string>(*value).empty();
            }), "define save eligibility");
        mount(true);
        bindButton(Control::volume, volume_button_);
        bindButton(Control::language, language_button_);
        bindButton(Control::username, username_button_);
        bindToggle(Control::notifications, notifications_, notifications_toggle_);
        bindToggle(Control::dark, dark_, theme_toggle_);
        checked(input_->setShortcut(handle(Control::root), save_shortcut, [this](const KeyEvent&) noexcept {
            return onInput([&] { return activateButton(Control::save); });
        }), "bind Ctrl+S");
    }

    void mount(bool include_save) {
        const std::array<ComponentSpec, 10> components{{
            {std::nullopt, 1, key(Control::root)}, {0, 2, key(Control::title)}, {0, 1, key(Control::row)},
            {2, 2, key(Control::volume)}, {2, 2, key(Control::notifications)}, {0, 2, key(Control::language)},
            {0, 2, key(Control::username)}, {0, 2, key(Control::dark)}, {0, 2, key(Control::status)},
            {0, 2, key(Control::save)},
        }};
        checked(tree_->commit(std::span(components).first(include_save ? components.size() : components.size() - 1)),
                "mount settings components");
        mounted_ = checked(tree_->snapshot(), "read current tree");
        if (include_save && !save_button_) {
            bindButton(Control::save, save_button_, read<bool>(can_save_));
            save_watch_ = checked(store_->subscribe(can_save_, handle(Control::save), [this](const StateChange& change) noexcept {
                ++gate_notices_;
                onInput([&] {
                    checked(save_button_->setEnabled(std::get<bool>(change.value)), "update Save eligibility");
                    return true;
                });
            }), "subscribe to save eligibility");
        } else if (!include_save) save_button_.reset();
    }

    void render(double width) {
        const bool dark = read<bool>(dark_);
        const bool allowed = read<bool>(can_save_);
        std::vector<StyleNode> targets;
        targets.reserve(mounted_.components.size());
        for (const auto& component : mounted_.components) {
            const auto control = static_cast<Control>(component.key);
            const auto role = control == Control::root ? "panel" : control == Control::row ? "row" : "control";
            targets.push_back({component.handle, role, control == Control::title ? "title" : "",
                               control == Control::save && !allowed ? "disabled" : "", {}, {}});
        }
        const auto styled = active_dark_ == dark ? styles_.update(mounted_, targets, width) :
            styles_.reload(settingsTheme(dark), mounted_, targets, width);
        if (!styled) throw std::runtime_error("Resolve Settings style: " + styled.error().name);
        active_dark_ = dark;
        layout_dirty_ = layout_dirty_ || layout_width_ != width ||
            frame_.treeRevision() != mounted_.revision || styles_.frame().changed().layout;
        if (layout_dirty_) {
            std::vector<LayoutNode> layout;
            layout.reserve(mounted_.components.size());
            for (const auto& component : mounted_.components) {
                const auto control = static_cast<Control>(component.key);
                switch (control) {
                case Control::root: layout.push_back(box(component.handle, LayoutKind::column, width)); break;
                case Control::row:
                    layout.push_back({component.handle, {}, {}});
                    layout.back().style.kind = LayoutKind::row;
                    break;
                case Control::title: layout.push_back(box(component.handle, LayoutKind::leaf, 300, 26)); break;
                case Control::volume: layout.push_back(box(component.handle, LayoutKind::leaf, 118, 24)); break;
                case Control::notifications: layout.push_back(box(component.handle, LayoutKind::leaf, 124, 24)); break;
                case Control::status: layout.push_back(box(component.handle, LayoutKind::leaf, 300, 20)); break;
                default: layout.push_back(box(component.handle, LayoutKind::leaf, 300, 24)); break;
                }
                const auto& properties = styles_.frame().find(component.handle)->properties;
                layout.back().style.padding = properties.padding;
                layout.back().style.gap = properties.gap;
            }
            frame_ = checked(arrangeLayout(checked(measureLayout(mounted_, layout), "measure settings")), "arrange settings");
            layout_width_ = width;
            layout_dirty_ = false;
        }
        const auto boxes = frame_.boxes();
        std::vector<std::array<DrawCommand, 2>> commands(boxes.size());
        std::vector<RenderNode> paint;
        paint.reserve(boxes.size());
        for (std::size_t index = 0; index < boxes.size(); ++index) {
            const auto& item = boxes[index];
            const auto found = std::ranges::find(mounted_.components, item.component, &ComponentInfo::handle);
            const auto control = static_cast<Control>(found->key);
            const auto& bounds = item.bounds;
            if (control == Control::row) continue;
            const auto& properties = styles_.frame().find(item.component)->properties;
            commands[index][0] = FillRect{{0, 0, bounds.width, bounds.height}, properties.fill};
            if (control == Control::root) {
                paint.push_back({item.component, false, std::span(commands[index]).first(1)});
            } else {
                commands[index][1] = checked(makeText({6, 2, std::max(0.0, bounds.width - 12), bounds.height - 4},
                    label(control), properties), "paint Settings label");
                paint.push_back({item.component, true, commands[index]});
            }
        }
        display_ = checked(buildDisplayList(frame_, paint), "record settings");
    }

    void print(std::string_view name) const {
        MockRenderer renderer;
        checked(renderer.replay(display_), "replay settings");
        std::cout << "state " << name << " volume=" << read<Integer>(volume_) << " notifications=" << read<bool>(notifications_)
            << " language=" << std::quoted(read<std::string>(language_)) << " username=" << std::quoted(read<std::string>(username_))
            << " dark=" << read<bool>(dark_) << " save_count=" << saveCount() << " can_save=" << read<bool>(can_save_) << '\n';
        snapshot(std::cout, name, frame_, *renderer.recording());
    }

    [[nodiscard]] ComponentHandle handle(Control control) const {
        const auto found = std::ranges::find(mounted_.components, key(control), &ComponentInfo::key);
        require(found != mounted_.components.end(), "Control is absent from the current tree");
        return found->handle;
    }

    [[nodiscard]] LayoutPoint point(Control control) const {
        const auto boxes = frame_.boxes();
        const auto found = std::ranges::find(boxes, handle(control), &LayoutBox::component);
        require(found != boxes.end(), "Control has no layout box");
        return {found->bounds.x + 2, found->bounds.y + 2};
    }

    [[nodiscard]] bool pointer(PointerAction action, LayoutPoint point) {
        const auto result = checked(input_->dispatchPointer({action, pointer_id, point.x, point.y, PointerButton::primary},
                                                            frame_.hitTest(point)), "dispatch settings pointer");
        rethrowInputError();
        return result.handled;
    }

    [[nodiscard]] bool click(Control control) {
        const auto position = point(control);
        const bool down = pointer(PointerAction::down, position);
        const bool up = pointer(PointerAction::up, position);
        return down && up;
    }

    [[nodiscard]] bool keyEvent(KeyEvent event) {
        const auto result = checked(input_->dispatchKey(event), "dispatch Settings key");
        rethrowInputError();
        return result.handled;
    }

    [[nodiscard]] bool saveWithShortcut() { return keyEvent({KeyAction::down, save_shortcut}); }

    void editName(std::string name) {
        write(username_, std::move(name));
        rethrowInputError();
    }
    [[nodiscard]] Integer saveCount() const { return read<Integer>(saves_); }
    [[nodiscard]] Integer volume() const { return read<Integer>(volume_); }
    [[nodiscard]] unsigned gateNotices() const noexcept { return gate_notices_; }
    [[nodiscard]] bool saveSubscribed() const noexcept { return save_watch_.active(); }
    [[nodiscard]] StateStore& state() const { return *store_; }
    [[nodiscard]] InputDispatcher& input() const { return *input_; }
    [[nodiscard]] StateField volumeField() const noexcept { return volume_; }
    [[nodiscard]] const DisplayList& displayList() const noexcept { return display_; }
    [[nodiscard]] const LayoutFrame& frame() const noexcept { return frame_; }
    [[nodiscard]] const StyleFrame& styleFrame() const noexcept { return styles_.frame(); }

    void close() {
        checked(tree_->close(), "close settings tree");
        require(!save_watch_.active() && !checked(input_->focus(), "read closed focus") &&
                !checked(input_->capturedPointer(pointer_id), "read closed capture"), "Tree shutdown retained UI state");
        checked(input_->close(), "close input");
        checked(store_->close(), "close state");
    }

private:
    template<class T>
    [[nodiscard]] T read(StateField field) const { return std::get<T>(checked(store_->read(field), "read state")); }

    void write(StateField field, StateValue value) {
        checked(store_->transact(std::array{StateWrite{field, std::move(value)}}), "write state");
    }

    [[nodiscard]] std::string label(Control control) const {
        switch (control) {
        case Control::title: return "Settings";
        case Control::volume: return "Volume: " + std::to_string(volume());
        case Control::notifications: return read<bool>(notifications_) ? "Notifications: on" : "Notifications: off";
        case Control::language: return "Language: " + read<std::string>(language_);
        case Control::username: return "Name: " + read<std::string>(username_);
        case Control::dark: return read<bool>(dark_) ? "Theme: dark" : "Theme: light";
        case Control::status: return read<bool>(can_save_) ? "Saved: " + std::to_string(saveCount()) : "Enter a name to save";
        case Control::save: return read<bool>(can_save_) ? "Save" : "Save unavailable";
        default: throw std::runtime_error("A container has no text label");
        }
    }

    [[nodiscard]] bool activateButton(Control control) {
        switch (control) {
        case Control::volume: write(volume_, std::min(Integer{100}, volume() + 25)); return true;
        case Control::language: {
            const auto language = read<std::string>(language_);
            const auto active = std::ranges::find(languages, std::string_view(language));
            const auto index = static_cast<std::size_t>(active - languages.begin());
            write(language_, std::string(languages[(index + 1) % languages.size()]));
            return true;
        }
        case Control::username: return true;
        case Control::save:
            if (!save_button_ || !save_button_->enabled()) return false;
            write(saves_, saveCount() + 1);
            return true;
        default: return false;
        }
    }

    template<class Function>
    auto onInput(Function&& callback) noexcept -> decltype(callback()) {
        try { return callback(); }
        catch (...) { input_error_ = std::current_exception(); return {}; }
    }

    void rethrowInputError() {
        if (const auto failure = std::exchange(input_error_, {})) std::rethrow_exception(failure);
    }

    void bindButton(Control control, std::optional<Button>& slot, bool enabled = true) {
        const auto target = handle(control);
        auto& button = slot.emplace(*input_, target);
        checked(button.setEnabled(enabled), "set Settings button eligibility");
        checked(input_->setHandler(target, [this, control, &slot](const RoutedEvent& event) noexcept {
            return onInput([&] {
                auto action = checked(slot->handle(event), "handle Settings button");
                if (action.activated) action.reply.handled = activateButton(control);
                return action.reply;
            });
        }), "bind Settings button");
    }

    void bindToggle(Control control, StateField field, std::optional<Toggle>& slot) {
        const auto target = handle(control);
        auto& toggle = slot.emplace(*input_, target);
        checked(toggle.setEnabled(true), "enable Settings toggle");
        checked(input_->setHandler(target, [this, field, &slot](const RoutedEvent& event) noexcept -> EventReply {
            if (event.phase != EventPhase::target) return {};
            return onInput([&] {
                const auto action = checked(slot->handle(event, read<bool>(field)), "handle Settings toggle");
                if (action.proposed) write(field, *action.proposed);
                return action.reply;
            });
        }), "bind Settings toggle");
    }

    std::unique_ptr<ComponentTree> tree_;
    std::unique_ptr<StateStore> store_;
    std::unique_ptr<InputDispatcher> input_;
    std::optional<Button> volume_button_, language_button_, username_button_, save_button_;
    std::optional<Toggle> notifications_toggle_, theme_toggle_;
    StateField volume_, notifications_, language_, username_, dark_, saves_, can_save_;
    unsigned gate_notices_{};
    ComponentSnapshot mounted_;
    StyleEngine styles_;
    std::optional<bool> active_dark_;
    double layout_width_{};
    bool layout_dirty_ = true;
    LayoutFrame frame_;
    DisplayList display_;
    std::exception_ptr input_error_;
    StateSubscription save_watch_;
};

} // namespace graphics_ui::example

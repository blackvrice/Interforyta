#pragma once

#include "example.hpp"

#include <graphics-ui/core/application_host.hpp>
#include <graphics-ui/core/controls.hpp>
#include <graphics-ui/core/state_store.hpp>
#include <graphics-ui/core/style.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <exception>
#include <iostream>

namespace graphics_ui::example {
using Integer = std::int64_t;

enum class Control : ComponentKey { root, title, row, volume, notifications, language, username, dark, save, status };
enum class SemanticRole { window, label, slider, toggle, combo, edit, button };
enum class SemanticAction { focus, invoke, toggle, set_text, set_number };
using SemanticValue = std::variant<std::monostate, bool, double, std::string>;

struct SemanticNode {
    ComponentHandle target;
    std::optional<ComponentHandle> parent;
    Control control;
    SemanticRole role;
    std::string name;
    SemanticValue value;
    LayoutRect bounds;
    bool enabled{true};
    bool focusable{};
    bool focused{};
};
constexpr auto key(Control control) { return static_cast<ComponentKey>(control); }
constexpr KeyChord save_shortcut{83, KeyModifiers::control};
constexpr PointerId pointer_id = 1;
constexpr std::string_view name_prefix = "Name: ";
constexpr std::size_t name_max_bytes = 32 * 4;
constexpr std::array<std::string_view, 3> languages{"English", "한국어", "日本語"};
constexpr SliderRange volume_range{0, 100, 25};
constexpr double combo_row_height = 24;

struct NameDecoration {
    std::vector<FillRect> selection;
    FillRect caret;
};
using DecorateName = std::function<NameDecoration(const DrawText&, TextSelection)>;

struct SettingsLayoutUpdate {
    bool initial{}, capture_requested{}, viewport{}, tree{}, style{}, popup{};
    bool rebuild() const noexcept { return initial || capture_requested || viewport || tree || style || popup; }
};

struct SettingsFrameTiming {
    double update_cpu_ms{}, display_list_cpu_ms{};
    std::optional<double> layout_cpu_ms;
    bool layout_cache_hit{};
};

struct NameComposition {
    std::string text;
    TextSelection caret, range;
    std::vector<TextFeedbackSpan> feedback{}; // Projected grapheme ranges in text.
};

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
        : owned_tree_(checked(ComponentTree::create(), "create settings tree")), tree_(owned_tree_.get()),
          store_(checked(StateStore::create(*tree_), "create settings state")),
          owned_input_(checked(InputDispatcher::create(*tree_), "create settings input")), input_(owned_input_.get()) {
        initialize();
    }

    // Native hosts own the window tree/dispatcher. The borrowed context must
    // remain alive through Settings shutdown; the independent headless path
    // continues to own its original resources.
    explicit Settings(HostWindowContext context)
        : tree_(&context.tree), store_(checked(StateStore::create(*tree_), "create hosted settings state")),
          input_(&context.input) {
        initialize();
    }

    Settings(const Settings&) = delete;
    Settings& operator=(const Settings&) = delete;

private:
    void initialize() {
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
        bindValueControls();
        bindToggle(Control::notifications, notifications_, notifications_toggle_);
        bindToggle(Control::dark, dark_, theme_toggle_);
        checked(input_->setShortcut(handle(Control::root), save_shortcut, [this](const KeyEvent&) noexcept {
            return onInput([&] { return activateSave(); });
        }), "bind Ctrl+S");
    }

public:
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
            bindSaveButton();
            save_watch_ = checked(store_->subscribe(can_save_, handle(Control::save), [this](const StateChange& change) noexcept {
                ++gate_notices_;
                onInput([&] {
                    checked(save_button_->setEnabled(std::get<bool>(change.value)), "update Save eligibility");
                    return true;
                });
            }), "subscribe to save eligibility");
        } else if (!include_save) save_button_.reset();
    }

    void render(double width, std::optional<double> height = {}, const DecorateName& decorate_name = {},
                const NameComposition* composition = nullptr, SettingsFrameTiming* timing = nullptr) {
        using Clock = std::chrono::steady_clock;
        const auto elapsed = [](Clock::time_point begin, Clock::time_point end) {
            return std::chrono::duration<double, std::milli>(end - begin).count();
        };
        auto stage = timing ? Clock::now() : Clock::time_point{};
        const bool dark_mode = dark();
        const auto targets = styleTargets();
        const auto& preview = theme_previews_[dark_mode];
        StyleResult<void> styled;
        if (active_dark_ == dark_mode) styled = styles_.update(mounted_, targets, width);
        else if (preview) styled = styles_.reload(*preview, mounted_, targets, width);
        else styled = styles_.reload(settingsTheme(dark_mode), mounted_, targets, width);
        if (!styled) throw std::runtime_error("Resolve Settings style: " + styled.error().name);
        active_dark_ = dark_mode;
        const auto language_highlight = checked(language_combo_->highlighted(), "read language list");
        const bool initial = frame_.treeRevision() == 0;
        const bool requested = !initial && layout_diagnostics_ &&
            (layout_diagnostics_->tree_revision == 0 || layout_diagnostics_->failure.has_value());
        const SettingsLayoutUpdate update{initial, requested, layout_width_ != width || layout_height_ != height,
            frame_.treeRevision() != mounted_.revision, theme_layout_dirty_ || styles_.frame().changed().layout,
            language_open_ != language_highlight.has_value()};
        if (timing) {
            const auto now = Clock::now();
            timing->update_cpu_ms = elapsed(stage, now);
            timing->layout_cpu_ms.reset();
            timing->layout_cache_hit = false;
            stage = now;
        }
        if (update.rebuild()) {
            std::vector<LayoutNode> layout;
            layout.reserve(mounted_.components.size());
            for (const auto& component : mounted_.components) {
                const auto control = static_cast<Control>(component.key);
                switch (control) {
                case Control::root: layout.push_back(box(component.handle, LayoutKind::column, width, height)); break;
                case Control::row:
                    layout.push_back({component.handle, {}, {}});
                    layout.back().style.kind = LayoutKind::row;
                    break;
                case Control::title: layout.push_back(box(component.handle, LayoutKind::leaf, 300, 26)); break;
                case Control::volume: layout.push_back(box(component.handle, LayoutKind::leaf, 118, 24)); break;
                case Control::notifications: layout.push_back(box(component.handle, LayoutKind::leaf, 124, 24)); break;
                case Control::language:
                    layout.push_back(box(component.handle, LayoutKind::leaf, 300,
                        combo_row_height * (language_highlight ? languages.size() + 1 : 1)));
                    break;
                case Control::status: layout.push_back(box(component.handle, LayoutKind::leaf, 300, 20)); break;
                default: layout.push_back(box(component.handle, LayoutKind::leaf, 300, 24)); break;
                }
                const auto& properties = styles_.frame().find(component.handle)->properties;
                layout.back().style.padding = properties.padding;
                layout.back().style.gap = properties.gap;
            }
            bool reused = false;
            if (reuse_layout_ && !layout_diagnostics_) {
                // These Settings descriptors have no callback/intrinsic input. The
                // exact mounted revision and styles therefore identify the arrangement.
                for (std::size_t index = 0; index < layout_cache_.size(); ++index) {
                    const auto& entry = layout_cache_[index];
                    if (!entry || entry->revision != mounted_.revision || entry->nodes.size() != layout.size() ||
                        !std::ranges::equal(entry->nodes, layout, [](const LayoutNode& before, const LayoutNode& now) {
                            return !before.intrinsic && !now.intrinsic && !before.intrinsic_revision && !now.intrinsic_revision &&
                                before.component == now.component && before.style == now.style;
                        })) continue;
                    frame_ = entry->frame;
                    next_layout_slot_ = 1 - index;
                    reused = true;
                    break;
                }
            }
            if (!reused) {
                auto measurement = layout_diagnostics_ ? measureLayout(mounted_, layout, {}, *layout_diagnostics_) : measureLayout(mounted_, layout);
                frame_ = checked(arrangeLayout(checked(std::move(measurement), "measure settings")), "arrange settings");
                if (reuse_layout_ && !layout_diagnostics_ && layout.size() <= 64) {
                    try {
                        SavedLayout next{mounted_.revision, std::move(layout), frame_};
                        layout_cache_[next_layout_slot_].emplace(std::move(next));
                        next_layout_slot_ = 1 - next_layout_slot_;
                    } catch (const std::bad_alloc&) {
                        // Optional cache allocation is not necessary to publish a layout.
                    }
                }
            }
            layout_width_ = width;
            layout_height_ = height;
            language_open_ = language_highlight.has_value();
            theme_layout_dirty_ = false;
            if (timing) {
                const auto now = Clock::now();
                timing->layout_cpu_ms = elapsed(stage, now);
                timing->layout_cache_hit = reused;
                stage = now;
            }
        }
        if (layout_diagnostics_) {
            last_layout_update_ = update;
            if (update.rebuild()) last_layout_rebuild_ = update;
        }
        const auto boxes = frame_.boxes();
        std::vector<std::array<DrawCommand, 2>> commands(boxes.size());
        std::vector<DrawCommand> language_paint;
        std::vector<DrawCommand> name_paint;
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
                const auto heading_height = control == Control::language ? combo_row_height : bounds.height;
                const auto text = control == Control::username && composition ? std::string(name_prefix) + composition->text : label(control);
                commands[index][1] = checked(makeText({6, 2, std::max(0.0, bounds.width - 12), heading_height - 4},
                    text, properties), "paint Settings label");
                if (control == Control::language && language_highlight) {
                    language_paint.assign(commands[index].begin(), commands[index].end());
                    for (std::size_t row = 0; row < languages.size(); ++row) {
                        auto row_style = properties;
                        if (row == *language_highlight) std::swap(row_style.fill, row_style.ink);
                        const auto y = (row + 1) * combo_row_height;
                        language_paint.emplace_back(FillRect{{0, y, bounds.width, combo_row_height}, row_style.fill});
                        language_paint.emplace_back(checked(makeText({6, y + 2, std::max(0.0, bounds.width - 12),
                            combo_row_height - 4}, languages[row], row_style), "paint language option"));
                    }
                    paint.push_back({item.component, true, language_paint});
                } else if (control == Control::username && decorate_name &&
                           checked(beginNameInput(), "read focus for name paint")) {
                    const auto& label = std::get<DrawText>(commands[index][1]);
                    const auto decoration = decorate_name(label, composition ? composition->caret : nameSelection());
                    name_paint.push_back(commands[index][0]);
                    for (const auto& region : decoration.selection) name_paint.emplace_back(region);
                    if (composition) {
                        const auto paint_feedback = [&](TextSelection range, TextFeedbackStyle style) {
                            const auto clause = decorate_name(label, range);
                            for (const auto& region : clause.selection) {
                                if (hasTextFeedback(style, TextFeedbackStyle::reverse | TextFeedbackStyle::highlight |
                                        TextFeedbackStyle::primary))
                                    name_paint.emplace_back(region);
                                if (hasTextFeedback(style, TextFeedbackStyle::underline | TextFeedbackStyle::secondary |
                                        TextFeedbackStyle::tertiary)) {
                                    const auto thickness = hasTextFeedback(style, TextFeedbackStyle::secondary) ? 2.5 :
                                        hasTextFeedback(style, TextFeedbackStyle::underline) ? 1.5 : 0.75;
                                    const auto& rect = region.bounds;
                                    name_paint.emplace_back(FillRect{{rect.x, rect.y + std::max(0.0, rect.height - thickness),
                                        rect.width, std::min(rect.height, thickness)}, label.color});
                                }
                            }
                        };
                        if (composition->feedback.empty())
                            paint_feedback(composition->range, TextFeedbackStyle::underline);
                        else for (const auto& span : composition->feedback)
                            paint_feedback({span.begin, span.end}, span.style);
                    }
                    name_paint.push_back(std::move(commands[index][1]));
                    name_paint.emplace_back(decoration.caret);
                    paint.push_back({item.component, true, name_paint});
                } else paint.push_back({item.component, true, commands[index]});
            }
        }
        display_ = checked(buildDisplayList(frame_, paint), "record settings");
        if (timing) timing->display_list_cpu_ms = elapsed(stage, Clock::now());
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
        const auto& bounds = controlBox(control).bounds;
        return {bounds.x + 2, bounds.y + 2};
    }

    [[nodiscard]] bool pointer(PointerAction action, LayoutPoint point, KeyModifiers modifiers = KeyModifiers::none) {
        const auto hit = frame_.hitTest(point);
        const bool dismissed = dismissPointerPopup(action, hit);
        const auto result = checked(input_->dispatchPointer({action, pointer_id, point.x, point.y, PointerButton::primary, modifiers},
                                                            hit), "dispatch settings pointer");
        return finishHostInput(result) || dismissed;
    }

    [[nodiscard]] bool dismissPointerPopup(PointerAction action, std::optional<ComponentHandle> hit) {
        const bool dismissed = action == PointerAction::down && hit != handle(Control::language) &&
            checked(language_combo_->highlighted(), "read open language list").has_value();
        if (dismissed) language_combo_->dismiss();
        return dismissed;
    }

    [[nodiscard]] bool finishHostInput(const DispatchResult& result) {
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
        return finishHostInput(result);
    }

    [[nodiscard]] bool saveWithShortcut() { return keyEvent({KeyAction::down, save_shortcut}); }

    void editName(std::string name) {
        checked(input_->setFocus(handle(Control::username)), "focus Settings name");
        const auto session = checked(name_input_->beginInput(), "begin Settings name input");
        require(session.has_value(), "Settings name input has no active session");
        checked(commitName(*session, name), "commit Settings name");
        rethrowInputError();
    }
    [[nodiscard]] Result<std::optional<TextInput::EditSession>> beginNameInput() const noexcept {
        return name_input_->beginInput();
    }
    [[nodiscard]] std::string name() const { return read<std::string>(username_); }
    [[nodiscard]] bool notifications() const { return read<bool>(notifications_); }
    [[nodiscard]] std::string language() const { return read<std::string>(language_); }
    [[nodiscard]] bool dark() const { return read<bool>(dark_); }
    [[nodiscard]] Result<void> commitName(TextInput::EditSession session, std::string_view value) {
        const auto result = editName(session, {TextEditAction::replace_all, value});
        if (!result) return std::unexpected(result.error());
        return {};
    }
    [[nodiscard]] Result<bool> editName(TextInput::EditSession session, TextEdit edit) {
        auto result = name_input_->edit(session, edit, name_callbacks_);
        rethrowInputError();
        return result;
    }
    [[nodiscard]] TextSelection nameSelection() const noexcept { return name_input_->selection(); }
    [[nodiscard]] Result<bool> selectName(TextInput::EditSession session, TextSelection selection) noexcept {
        return name_input_->setSelection(session, selection);
    }
    [[nodiscard]] Result<std::string> validateNamePreview(TextInput::EditSession session, std::string_view value) const {
        return name_input_->commit(session, value);
    }
    void setNameClipboard(TextEditCallbacks clipboard) {
        name_callbacks_.read_clipboard = std::move(clipboard.read_clipboard);
        name_callbacks_.write_clipboard = std::move(clipboard.write_clipboard);
    }
    [[nodiscard]] DrawText nameDraw(const NameComposition* composition = nullptr) const {
        const auto bounds = controlBox(Control::username).bounds;
        const auto& properties = styles_.frame().find(handle(Control::username))->properties;
        return checked(makeText({bounds.x + 6, bounds.y + 2, std::max(0.0, bounds.width - 12), bounds.height - 4},
            composition ? std::string(name_prefix) + composition->text : label(Control::username), properties),
            "locate Settings name label");
    }
    [[nodiscard]] Integer saveCount() const { return read<Integer>(saves_); }
    [[nodiscard]] Integer volume() const { return read<Integer>(volume_); }
    [[nodiscard]] unsigned gateNotices() const noexcept { return gate_notices_; }
    [[nodiscard]] bool saveSubscribed() const noexcept { return save_watch_.active(); }
    [[nodiscard]] StateStore& state() const { return *store_; }
    [[nodiscard]] InputDispatcher& input() const { return *input_; }
    [[nodiscard]] const ComponentTree& tree() const noexcept { return *tree_; }
    [[nodiscard]] StateField volumeField() const noexcept { return volume_; }
    [[nodiscard]] StateField nameField() const noexcept { return username_; }
    [[nodiscard]] StateField saveEligibilityField() const noexcept { return can_save_; }
    [[nodiscard]] const DisplayList& displayList() const noexcept { return display_; }
    void enableLayoutReuse(bool enabled) noexcept {
        reuse_layout_ = enabled;
        if (!enabled) { layout_cache_ = {}; next_layout_slot_ = 0; }
    }
    [[nodiscard]] std::uint32_t layoutCacheEntries() const noexcept {
        return static_cast<std::uint32_t>(std::ranges::count_if(layout_cache_, [](const auto& entry) { return entry.has_value(); }));
    }
    [[nodiscard]] const LayoutFrame& frame() const noexcept { return frame_; }
    [[nodiscard]] const StyleFrame& styleFrame() const noexcept { return styles_.frame(); }

    [[nodiscard]] ThemeDefinition editableTheme() const {
        const bool mode = dark();
        const auto& preview = theme_previews_[mode];
        return preview ? *preview : settingsTheme(mode);
    }

    [[nodiscard]] StyleResult<void> reloadThemePreview(std::optional<ThemeDefinition> theme) {
        const bool mode = dark();
        const auto targets = styleTargets();
        auto reloaded = theme ? styles_.reload(*theme, mounted_, targets, layout_width_) :
            styles_.reload(settingsTheme(mode), mounted_, targets, layout_width_);
        if (!reloaded) return reloaded;
        // The next render resolves again. Preserve this reload's layout change until it is arranged.
        theme_layout_dirty_ |= styles_.frame().changed().layout;
        theme_previews_[mode] = std::move(theme);
        active_dark_ = mode;
        return {};
    }

    void captureLayoutDiagnostics(bool enabled) {
        if (enabled == layout_diagnostics_.has_value()) return;
        if (enabled) layout_diagnostics_.emplace();
        else layout_diagnostics_.reset();
    }
    [[nodiscard]] const std::optional<LayoutDiagnostics>& layoutDiagnostics() const noexcept { return layout_diagnostics_; }
    [[nodiscard]] SettingsLayoutUpdate lastLayoutUpdate() const noexcept { return last_layout_update_; }
    [[nodiscard]] SettingsLayoutUpdate lastLayoutRebuild() const noexcept { return last_layout_rebuild_; }

    [[nodiscard]] std::vector<SemanticNode> semantics() const {
        const auto focus = checked(input_->focus(), "read Settings semantic focus");
        const auto root = handle(Control::root);
        const auto boxes = frame_.boxes();
        std::vector<SemanticNode> nodes;
        nodes.reserve(mounted_.components.size());
        for (const auto& component : mounted_.components) {
            const auto control = static_cast<Control>(component.key);
            if (!component.effectively_visible || control == Control::row) continue;
            const auto box = std::ranges::find(boxes, component.handle, &LayoutBox::component);
            const auto bounds = box != boxes.end() ? box->hit_bounds : LayoutRect{};
            SemanticNode node{component.handle, root, control, SemanticRole::label, {}, {}, bounds};
            switch (control) {
            case Control::root:
                node.parent.reset(); node.role = SemanticRole::window; node.name = "GraphicsUI Settings";
                break;
            case Control::title:
            case Control::status: node.name = label(control); break;
            case Control::volume:
                node.role = SemanticRole::slider; node.name = "Volume"; node.value = static_cast<double>(volume());
                break;
            case Control::notifications:
                node.role = SemanticRole::toggle; node.name = "Notifications"; node.value = notifications();
                break;
            case Control::language:
                node.role = SemanticRole::combo; node.name = "Language"; node.value = language();
                break;
            case Control::username:
                node.role = SemanticRole::edit; node.name = "Name"; node.value = name();
                break;
            case Control::dark:
                node.role = SemanticRole::toggle; node.name = "Dark theme"; node.value = dark();
                break;
            case Control::save:
                node.role = SemanticRole::button; node.name = "Save"; node.enabled = save_button_->enabled();
                break;
            case Control::row: continue;
            }
            node.focusable = node.enabled && node.role != SemanticRole::label && node.role != SemanticRole::window;
            node.focused = focus == component.handle;
            nodes.push_back(std::move(node));
        }
        return nodes;
    }

    [[nodiscard]] Result<void> performSemanticAction(ComponentHandle target, SemanticAction action, const SemanticValue& value = {}) {
        const auto found = std::ranges::find(mounted_.components, target, &ComponentInfo::handle);
        if (found == mounted_.components.end() || !found->effectively_visible) return std::unexpected(ErrorCode::stale_handle);
        const auto control = static_cast<Control>(found->key);
        switch (action) {
        case SemanticAction::focus: return input_->setFocus(target);
        case SemanticAction::invoke:
            if (control == Control::save && activateSave()) return {};
            break;
        case SemanticAction::toggle:
            if (control == Control::notifications) { write(notifications_, !notifications()); return {}; }
            if (control == Control::dark) { write(dark_, !dark()); return {}; }
            break;
        case SemanticAction::set_text:
            if (const auto* text = std::get_if<std::string>(&value); control == Control::username && text) {
                const auto result = name_input_->replaceValue(*text, name_callbacks_);
                rethrowInputError();
                if (!result) return std::unexpected(result.error());
                return {};
            }
            break;
        case SemanticAction::set_number:
            if (const auto* number = std::get_if<double>(&value); control == Control::volume && number &&
                std::isfinite(*number) && *number >= volume_range.minimum && *number <= volume_range.maximum &&
                *number == std::trunc(*number)) {
                write(volume_, static_cast<Integer>(*number));
                return {};
            }
            break;
        }
        return std::unexpected(ErrorCode::invalid_argument);
    }

    void close() {
        if (owned_tree_) checked(tree_->close(), "close settings tree");
        else checked(tree_->commit({}), "unmount hosted Settings tree");
        require(!save_watch_.active() && !checked(input_->focus(), "read closed focus") &&
                !checked(input_->capturedPointer(pointer_id), "read closed capture"), "Tree shutdown retained UI state");
        if (owned_input_) checked(input_->close(), "close input");
        checked(store_->close(), "close state");
    }

private:
    [[nodiscard]] const LayoutBox& controlBox(Control control) const {
        const auto boxes = frame_.boxes();
        const auto found = std::ranges::find(boxes, handle(control), &LayoutBox::component);
        require(found != boxes.end(), "Control has no layout box");
        return *found;
    }

    template<class T>
    [[nodiscard]] T read(StateField field) const { return std::get<T>(checked(store_->read(field), "read state")); }

    void write(StateField field, StateValue value) {
        checked(store_->transact(std::array{StateWrite{field, std::move(value)}}), "write state");
    }

    [[nodiscard]] std::vector<StyleNode> styleTargets() const {
        const bool allowed = read<bool>(can_save_);
        std::vector<StyleNode> targets;
        targets.reserve(mounted_.components.size());
        for (const auto& component : mounted_.components) {
            const auto control = static_cast<Control>(component.key);
            const auto role = control == Control::root ? "panel" : control == Control::row ? "row" : "control";
            targets.push_back({component.handle, role, control == Control::title ? "title" : "",
                               control == Control::save && !allowed ? "disabled" : "", {}, {}});
        }
        return targets;
    }

    [[nodiscard]] std::string label(Control control) const {
        switch (control) {
        case Control::title: return "Settings";
        case Control::volume: return "Volume: " + std::to_string(volume());
        case Control::notifications: return read<bool>(notifications_) ? "Notifications: on" : "Notifications: off";
        case Control::language: return "Language: " + read<std::string>(language_);
        case Control::username: return std::string(name_prefix) + name();
        case Control::dark: return read<bool>(dark_) ? "Theme: dark" : "Theme: light";
        case Control::status: return read<bool>(can_save_) ? "Saved: " + std::to_string(saveCount()) : "Enter a name to save";
        case Control::save: return read<bool>(can_save_) ? "Save" : "Save unavailable";
        default: throw std::runtime_error("A container has no text label");
        }
    }

    [[nodiscard]] bool activateSave() {
        if (!save_button_ || !save_button_->enabled()) return false;
        write(saves_, saveCount() + 1);
        return true;
    }

    template<class Function>
    auto onInput(Function&& callback) noexcept -> decltype(callback()) {
        try { return callback(); }
        catch (...) { input_error_ = std::current_exception(); return {}; }
    }

    void rethrowInputError() {
        if (const auto failure = std::exchange(input_error_, {})) std::rethrow_exception(failure);
    }

    void bindSaveButton() {
        const auto target = handle(Control::save);
        auto& button = save_button_.emplace(*input_, target);
        checked(button.setEnabled(read<bool>(can_save_)), "set Settings button eligibility");
        checked(input_->setHandler(target, [this](const RoutedEvent& event) noexcept {
            return onInput([&] {
                auto action = checked(save_button_->handle(event), "handle Settings button");
                if (action.activated) action.reply.handled = activateSave();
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

    void bindValueControls() {
        const auto volume_handle = handle(Control::volume);
        volume_slider_.emplace(*input_, volume_handle);
        checked(volume_slider_->setEnabled(true), "enable Settings volume");
        checked(input_->setHandler(volume_handle, [this](const RoutedEvent& event) noexcept -> EventReply {
            if (event.phase != EventPhase::target) return {};
            return onInput([&] {
                const auto action = checked(volume_slider_->handle(event, controlBox(Control::volume).hit_bounds,
                    volume_range, static_cast<std::int32_t>(volume())), "handle Settings volume");
                if (action.proposed) write(volume_, Integer{*action.proposed});
                return action.reply;
            });
        }), "bind Settings volume");

        const auto language_handle = handle(Control::language);
        language_combo_.emplace(*input_, language_handle);
        checked(language_combo_->setEnabled(true), "enable Settings language");
        checked(input_->setHandler(language_handle, [this](const RoutedEvent& event) noexcept -> EventReply {
            if (event.phase != EventPhase::target) return {};
            return onInput([&] {
                const auto language = read<std::string>(language_);
                const auto active = std::ranges::find(languages, std::string_view(language));
                std::optional<std::size_t> selected;
                if (active != languages.end()) selected = static_cast<std::size_t>(active - languages.begin());
                std::optional<std::size_t> item_hit;
                if (const auto* pointer = std::get_if<PointerEvent>(&event.input);
                    pointer && pointer->action == PointerAction::up && event.pointer_hit == event.target && language_open_) {
                    const auto offset = pointer->y - controlBox(Control::language).bounds.y;
                    if (offset >= combo_row_height && offset < (languages.size() + 1) * combo_row_height)
                        item_hit = static_cast<std::size_t>(offset / combo_row_height) - 1;
                }
                const auto action = checked(language_combo_->handle(event, languages.size(), selected, item_hit),
                    "handle Settings language");
                if (action.proposed) write(language_, std::string(languages[*action.proposed]));
                return action.reply;
            });
        }), "bind Settings language");

        const auto name_handle = handle(Control::username);
        name_input_.emplace(*input_, name_handle, name_max_bytes);
        checked(name_input_->setText(name()), "initialize Settings name buffer");
        name_callbacks_.publish = [this](std::string_view value) -> Result<void> {
            if (std::ranges::count_if(value, [](unsigned char byte) { return (byte & 0xc0u) != 0x80u; }) > 32)
                return std::unexpected(ErrorCode::limit_exceeded);
            const auto result = store_->transact(std::array{StateWrite{username_, std::string(value)}});
            if (!result) return std::unexpected(result.error());
            return {};
        };
        checked(name_input_->setEnabled(true), "enable Settings name");
        checked(input_->setHandler(name_handle, [this](const RoutedEvent& event) noexcept {
            return onInput([&] {
                auto result = name_input_->handle(event, name_callbacks_);
                if (!result && std::holds_alternative<KeyEvent>(event.input) &&
                    (result.error() == ErrorCode::invalid_argument || result.error() == ErrorCode::limit_exceeded ||
                     result.error() == ErrorCode::busy || result.error() == ErrorCode::evaluation_failed))
                    return EventReply{true, true};
                return checked(std::move(result), "handle Settings name");
            });
        }), "bind Settings name");
    }

    std::unique_ptr<ComponentTree> owned_tree_;
    ComponentTree* tree_;
    std::unique_ptr<StateStore> store_;
    std::unique_ptr<InputDispatcher> owned_input_;
    InputDispatcher* input_;
    std::optional<Button> save_button_;
    std::optional<Toggle> notifications_toggle_, theme_toggle_;
    std::optional<Slider> volume_slider_;
    std::optional<ComboBox> language_combo_;
    std::optional<TextInput> name_input_;
    TextEditCallbacks name_callbacks_;
    StateField volume_, notifications_, language_, username_, dark_, saves_, can_save_;
    unsigned gate_notices_{};
    ComponentSnapshot mounted_;
    StyleEngine styles_;
    std::optional<bool> active_dark_;
    std::array<std::optional<ThemeDefinition>, 2> theme_previews_;
    bool theme_layout_dirty_{};
    double layout_width_{};
    std::optional<double> layout_height_;
    std::optional<LayoutDiagnostics> layout_diagnostics_;
    SettingsLayoutUpdate last_layout_update_, last_layout_rebuild_;
    bool language_open_{};
    struct SavedLayout { std::uint64_t revision; std::vector<LayoutNode> nodes; LayoutFrame frame; };
    bool reuse_layout_{};
    std::array<std::optional<SavedLayout>, 2> layout_cache_;
    std::size_t next_layout_slot_{};
    LayoutFrame frame_;
    DisplayList display_;
    std::exception_ptr input_error_;
    StateSubscription save_watch_;
};

} // namespace graphics_ui::example

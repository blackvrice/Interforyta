#include "example.hpp"

#include <graphics-ui/core/input_dispatcher.hpp>
#include <graphics-ui/core/state_store.hpp>

#include <algorithm>
#include <array>
#include <cstdlib>
#include <exception>
#include <iostream>
#include <locale>

namespace {
using namespace graphics_ui::example;
using Integer = std::int64_t;

enum class Control : ComponentKey { root, title, row, volume, notifications, language, username, dark, save, status };
constexpr auto key(Control control) { return static_cast<ComponentKey>(control); }
constexpr KeyChord save_shortcut{83, KeyModifiers::control};
constexpr PointerId pointer_id = 1;
constexpr std::array<std::string_view, 3> languages{"English", "한국어", "日本語"};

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
        for (const auto control : {Control::volume, Control::notifications, Control::language, Control::username, Control::dark})
            bind(control);
        checked(input_->setShortcut(handle(Control::root), save_shortcut, [this](const KeyEvent&) noexcept {
            return onInput([&] { return activate(Control::save); });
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
        if (include_save) {
            bind(Control::save);
            save_watch_ = checked(store_->subscribe(can_save_, handle(Control::save), [this](const StateChange&) noexcept {
                ++gate_notices_;
            }), "subscribe to save eligibility");
        }
    }

    void render(double width) {
        std::vector<LayoutNode> layout;
        layout.reserve(mounted_.components.size());
        for (const auto& component : mounted_.components) {
            const auto control = static_cast<Control>(component.key);
            switch (control) {
            case Control::root:
                layout.push_back(box(component.handle, LayoutKind::column, width));
                layout.back().style.padding = {10, 8, 10, 8};
                layout.back().style.gap = 6;
                break;
            case Control::row:
                layout.push_back({component.handle, {}, {}});
                layout.back().style.kind = LayoutKind::row;
                layout.back().style.gap = 6;
                break;
            case Control::title: layout.push_back(box(component.handle, LayoutKind::leaf, 300, 26)); break;
            case Control::volume: layout.push_back(box(component.handle, LayoutKind::leaf, 118, 24)); break;
            case Control::notifications: layout.push_back(box(component.handle, LayoutKind::leaf, 124, 24)); break;
            case Control::status: layout.push_back(box(component.handle, LayoutKind::leaf, 300, 20)); break;
            default: layout.push_back(box(component.handle, LayoutKind::leaf, 300, 24)); break;
            }
        }
        const auto measured = checked(measureLayout(mounted_, layout), "measure settings");
        frame_ = checked(arrangeLayout(measured), "arrange settings");
        const auto boxes = frame_.boxes();
        std::vector<std::array<DrawCommand, 2>> commands(boxes.size());
        std::vector<RenderNode> paint;
        paint.reserve(boxes.size());
        const bool dark = read<bool>(dark_);
        const bool allowed = read<bool>(can_save_);
        const RenderColor background = dark ? RenderColor{24, 32, 48} : RenderColor{242, 245, 252};
        const RenderColor tile = dark ? RenderColor{46, 58, 80} : RenderColor{220, 229, 245};
        const RenderColor ink = dark ? RenderColor{244, 248, 255} : RenderColor{23, 34, 55};
        for (std::size_t index = 0; index < boxes.size(); ++index) {
            const auto& item = boxes[index];
            const auto found = std::ranges::find(mounted_.components, item.component, &ComponentInfo::handle);
            const auto control = static_cast<Control>(found->key);
            const auto& bounds = item.bounds;
            if (control == Control::row) continue;
            if (control == Control::root) {
                commands[index][0] = FillRect{{0, 0, bounds.width, bounds.height}, background};
                paint.push_back({item.component, false, std::span(commands[index]).first(1)});
            } else {
                const auto fill = control == Control::save && !allowed ? RenderColor{102, 52, 52} : tile;
                commands[index][0] = FillRect{{0, 0, bounds.width, bounds.height}, fill};
                commands[index][1] = DrawText{{6, 2, std::max(0.0, bounds.width - 12), bounds.height - 4}, 1,
                    control == Control::title ? 16.0 : 12.0, label(control), ink};
                paint.push_back({item.component, true, commands[index]});
            }
        }
        checked(renderer_.replay(checked(buildDisplayList(frame_, paint), "record settings")), "replay settings");
    }

    void print(std::string_view name) const {
        std::cout << "state " << name << " volume=" << read<Integer>(volume_) << " notifications=" << read<bool>(notifications_)
            << " language=" << std::quoted(read<std::string>(language_)) << " username=" << std::quoted(read<std::string>(username_))
            << " dark=" << read<bool>(dark_) << " save_count=" << saveCount() << " can_save=" << read<bool>(can_save_) << '\n';
        snapshot(std::cout, name, frame_, *renderer_.recording());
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
        require(pointer(PointerAction::down, position), "Settings press was unhandled");
        return pointer(PointerAction::up, position);
    }

    [[nodiscard]] bool saveWithShortcut() {
        const auto result = checked(input_->dispatchKey({KeyAction::down, save_shortcut}), "dispatch Ctrl+S");
        rethrowInputError();
        return result.handled;
    }

    void editName(std::string name) { write(username_, std::move(name)); }
    [[nodiscard]] Integer saveCount() const { return read<Integer>(saves_); }
    [[nodiscard]] Integer volume() const { return read<Integer>(volume_); }
    [[nodiscard]] unsigned gateNotices() const noexcept { return gate_notices_; }
    [[nodiscard]] bool saveSubscribed() const noexcept { return save_watch_.active(); }
    [[nodiscard]] StateStore& state() const { return *store_; }
    [[nodiscard]] InputDispatcher& input() const { return *input_; }
    [[nodiscard]] StateField volumeField() const noexcept { return volume_; }
    [[nodiscard]] const LayoutFrame& frame() const noexcept { return frame_; }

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

    [[nodiscard]] bool activate(Control control) {
        switch (control) {
        case Control::volume: write(volume_, std::min(Integer{100}, volume() + 25)); return true;
        case Control::notifications: write(notifications_, !read<bool>(notifications_)); return true;
        case Control::language: {
            const auto language = read<std::string>(language_);
            const auto active = std::ranges::find(languages, std::string_view(language));
            const auto index = static_cast<std::size_t>(active - languages.begin());
            write(language_, std::string(languages[(index + 1) % languages.size()]));
            return true;
        }
        case Control::username: return true;
        case Control::dark: write(dark_, !read<bool>(dark_)); return true;
        case Control::save:
            if (std::ranges::find(mounted_.components, key(Control::save), &ComponentInfo::key) == mounted_.components.end() ||
                !read<bool>(can_save_)) return false;
            write(saves_, saveCount() + 1);
            return true;
        default: return false;
        }
    }

    template<class Function>
    bool onInput(Function&& callback) noexcept {
        try { return callback(); }
        catch (...) { input_error_ = std::current_exception(); return false; }
    }

    void rethrowInputError() {
        if (const auto failure = std::exchange(input_error_, {})) std::rethrow_exception(failure);
    }

    void bind(Control control) {
        const auto target = handle(control);
        checked(input_->setFocusable(target, true), "enable settings focus");
        checked(input_->setHandler(target, [this, control](const RoutedEvent& event) noexcept -> EventReply {
            const auto* pointer = std::get_if<PointerEvent>(&event.input);
            if (event.phase != EventPhase::target || !pointer || pointer->button != PointerButton::primary) return {};
            return {onInput([&] {
                if (pointer->action == PointerAction::down) {
                    checked(input_->setFocus(event.target), "focus pressed control");
                    checked(input_->capturePointer(pointer->pointer, event.target), "capture pressed pointer");
                    return true;
                }
                if (pointer->action == PointerAction::up && frame_.hitTest({pointer->x, pointer->y}) == event.target)
                    return activate(control);
                return false;
            }), true};
        }), "bind settings control");
    }

    std::unique_ptr<ComponentTree> tree_;
    std::unique_ptr<StateStore> store_;
    std::unique_ptr<InputDispatcher> input_;
    StateField volume_, notifications_, language_, username_, dark_, saves_, can_save_;
    unsigned gate_notices_{};
    ComponentSnapshot mounted_;
    LayoutFrame frame_;
    MockRenderer renderer_;
    std::exception_ptr input_error_;
    StateSubscription save_watch_;
};

void showSettings() {
    Settings settings;
    settings.render(340);
    require(settings.frame().boxes().size() == 10 && settings.frame().boxes().front().bounds == LayoutRect{0, 0, 340, 218},
            "Unexpected Settings geometry");
    settings.print("initial");
    require(settings.click(Control::volume) && settings.click(Control::notifications) && settings.click(Control::language) &&
            settings.click(Control::username), "An edit control did not consume its input");
    settings.editName("");
    require(!settings.click(Control::save) && !settings.saveWithShortcut() && settings.saveCount() == 0 && settings.gateNotices() == 1,
            "Invalid form accepted Save");
    settings.render(340);
    settings.print("invalid");

    settings.editName("홍길동");
    require(settings.click(Control::dark) && settings.saveWithShortcut() && settings.saveCount() == 1 && settings.volume() == 75 &&
            settings.gateNotices() == 2, "Valid form did not produce one Save after re-enabling");
    require(settings.state().transact(std::array{StateWrite{settings.volumeField(), Integer{101}}}) ==
            std::unexpected(ErrorCode::invalid_argument) && settings.volume() == 75, "Invalid volume changed committed state");
    settings.render(280);
    require(settings.frame().boxes().front().bounds == LayoutRect{0, 0, 280, 218}, "Settings resize did not remeasure");
    settings.print("saved-and-resized");
    settings.close();
}

void verifyLifetimes() {
    constexpr unsigned cycles = 64;
    for (unsigned cycle = 0; cycle < cycles; ++cycle) {
        Settings settings;
        settings.render(340);
        const auto save = settings.handle(Control::save);
        const auto name = settings.handle(Control::username);
        const auto position = settings.point(Control::save);
        require(settings.pointer(PointerAction::down, position) && settings.saveSubscribed() &&
                checked(settings.input().focus(), "read focus") == save &&
                checked(settings.input().capturedPointer(pointer_id), "read capture") == save, "Save was not mounted and captured");
        const auto sender = checked(settings.state().sender(), "open sender");
        const std::array delayed{StateWrite{settings.volumeField(), Integer{99}}};
        checked(sender.post(save, delayed), "queue work for the old Save generation");

        settings.mount(false);
        require(!settings.saveSubscribed() && !checked(settings.input().focus(), "read removed focus") &&
                !checked(settings.input().capturedPointer(pointer_id), "read removed capture") && !settings.saveWithShortcut(),
                "Unmount retained subscription or input");
        require(settings.input().dispatchPointer({PointerAction::up, pointer_id, position.x, position.y, PointerButton::primary},
                    settings.frame().hitTest(position)) == std::unexpected(ErrorCode::stale_handle), "Former frame accepted stale input");
        const auto applied = checked(settings.state().drain(), "drain work for removed generation");
        require(applied.size() == 1 && applied.front() == std::unexpected(ErrorCode::stale_handle) && settings.volume() == 50,
                "Work for a removed generation changed state");
        settings.editName("");
        require(settings.gateNotices() == 0, "Removed Save still observed changes");

        settings.mount(true);
        settings.render(280);
        require(settings.handle(Control::save) != save && settings.handle(Control::username) == name && settings.saveSubscribed(),
                "Remount did not replace only the removed generation");
        settings.editName("Guest");
        require(settings.gateNotices() == 1 && settings.click(Control::save) && settings.saveCount() == 1,
                "Remounted Save did not observe state and accept fresh input");
        require(settings.click(Control::volume) && settings.volume() == 75, "Remount discarded a retained input binding");
        settings.close();
        require(sender.post(save, delayed) == std::unexpected(ErrorCode::closed), "Closed example accepted queued work");
    }
    std::cout << "Verified " << cycles << " complete Settings create/remove/remount/close cycles\n";
}
} // namespace

int main(int argc, char* argv[]) {
    try {
        std::cout.imbue(std::locale::classic());
        if (argc == 1) showSettings();
        else if (argc == 2 && std::string_view(argv[1]) == "--verify-lifetimes") verifyLifetimes();
        else throw std::runtime_error("Usage: gui_core_settings [--verify-lifetimes]");
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}

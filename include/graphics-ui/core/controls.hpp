#pragma once

#include <graphics-ui/core/input_dispatcher.hpp>
#include <graphics-ui/core/style.hpp>

namespace graphics_ui::core {

[[nodiscard]] Result<DrawText> makeText(LayoutRect bounds, std::string_view utf8, const StyleProperties& style);

inline constexpr KeyCode enter_key = 13;
inline constexpr KeyCode space_key = 32;

struct ControlVisualState {
    bool enabled{}, hovered{}, focused{}, pressed{};
    bool operator==(const ControlVisualState&) const = default;
};

struct ButtonInteraction {
    EventReply reply;
    bool activated{};
};

class Button {
public:
    // The dispatcher outlives the button. The host owns the handler binding and mounts the target.
    Button(InputDispatcher& input, ComponentHandle target) noexcept : input_(input), target_(target) {}
    Button(const Button&) = delete;
    Button& operator=(const Button&) = delete;

    [[nodiscard]] Result<void> setEnabled(bool enabled);
    [[nodiscard]] bool enabled() const noexcept { return enabled_; }
    [[nodiscard]] Result<ButtonInteraction> handle(const RoutedEvent& event);
    // hit is the current host hit-test target, independent of capture.
    [[nodiscard]] Result<ControlVisualState> visualState(std::optional<ComponentHandle> hit = {}) const noexcept;

private:
    struct Press { PointerId pointer; std::uint64_t capture; };
    InputDispatcher& input_;
    ComponentHandle target_;
    std::optional<Press> pressed_;
    bool enabled_{};
};

struct ToggleInteraction {
    EventReply reply;
    // The host validates and publishes this proposal through its state model.
    std::optional<bool> proposed;
};

class Toggle {
public:
    Toggle(InputDispatcher& input, ComponentHandle target) noexcept : button_(input, target) {}
    [[nodiscard]] Result<void> setEnabled(bool enabled) { return button_.setEnabled(enabled); }
    [[nodiscard]] Result<ToggleInteraction> handle(const RoutedEvent& event, bool checked);
    [[nodiscard]] Result<ControlVisualState> visualState(std::optional<ComponentHandle> hit = {}) const noexcept {
        return button_.visualState(hit);
    }

private:
    Button button_;
};

} // namespace graphics_ui::core

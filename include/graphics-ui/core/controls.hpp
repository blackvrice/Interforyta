#pragma once

#include <graphics-ui/core/input_dispatcher.hpp>
#include <graphics-ui/core/style.hpp>

#include <limits>

namespace graphics_ui::core {

[[nodiscard]] Result<DrawText> makeText(LayoutRect bounds, std::string_view utf8, const StyleProperties& style);

inline constexpr KeyCode enter_key = 13;
inline constexpr KeyCode escape_key = 27;
inline constexpr KeyCode space_key = 32;
inline constexpr KeyCode end_key = 35;
inline constexpr KeyCode home_key = 36;
inline constexpr KeyCode left_key = 37;
inline constexpr KeyCode up_key = 38;
inline constexpr KeyCode right_key = 39;
inline constexpr KeyCode down_key = 40;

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
    friend class Slider;
    friend class ComboBox;
    friend class TextInput;
    [[nodiscard]] bool accepts(const RoutedEvent& event) const noexcept;
    [[nodiscard]] Result<std::uint64_t> focusIdentity() const noexcept { return input_.focusIdentity(target_); }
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

struct SliderRange {
    std::int32_t minimum{}, maximum = 100, step = 1;
};

struct SliderInteraction {
    EventReply reply;
    std::optional<std::int32_t> proposed;
};

class Slider {
public:
    Slider(InputDispatcher& input, ComponentHandle target) noexcept : button_(input, target) {}
    [[nodiscard]] Result<void> setEnabled(bool enabled) { return button_.setEnabled(enabled); }
    [[nodiscard]] Result<SliderInteraction> handle(const RoutedEvent& event, LayoutRect track,
        SliderRange range, std::int32_t current);
    [[nodiscard]] Result<ControlVisualState> visualState(std::optional<ComponentHandle> hit = {}) const noexcept {
        return button_.visualState(hit);
    }

private:
    Button button_;
};

struct ComboInteraction {
    EventReply reply;
    std::optional<std::size_t> proposed;
};

class ComboBox {
public:
    ComboBox(InputDispatcher& input, ComponentHandle target) noexcept : button_(input, target) {}
    [[nodiscard]] Result<void> setEnabled(bool enabled);
    // The host uses item_hit only for a pointer release over a row in its open list.
    [[nodiscard]] Result<ComboInteraction> handle(const RoutedEvent& event, std::size_t item_count,
        std::optional<std::size_t> selected, std::optional<std::size_t> item_hit = {});
    [[nodiscard]] Result<std::optional<std::size_t>> highlighted() const noexcept;
    void dismiss() noexcept { highlight_.reset(); }
    [[nodiscard]] Result<ControlVisualState> visualState(std::optional<ComponentHandle> hit = {}) const noexcept {
        return button_.visualState(hit);
    }

private:
    Button button_;
    std::optional<std::size_t> highlight_;
    std::uint64_t open_focus_{};
};

class TextInput {
public:
    class EditSession {
    public:
        bool operator==(const EditSession&) const = default;

    private:
        friend class TextInput;
        explicit EditSession(std::uint64_t focus) noexcept : focus_(focus) {}
        std::uint64_t focus_{};
    };

    TextInput(InputDispatcher& input, ComponentHandle target,
        std::size_t max_bytes = std::numeric_limits<std::size_t>::max()) noexcept
        : button_(input, target), max_bytes_(max_bytes) {}
    [[nodiscard]] Result<void> setEnabled(bool enabled) { return button_.setEnabled(enabled); }
    [[nodiscard]] Result<EventReply> handle(const RoutedEvent& event);
    // A successful result contains a session only while enabled and focused.
    [[nodiscard]] Result<std::optional<EditSession>> beginInput() const noexcept;
    // Validate and copy a complete single-line UTF-8 value from the host.
    [[nodiscard]] Result<std::string> commit(EditSession session, std::string_view utf8) const;
    [[nodiscard]] Result<ControlVisualState> visualState(std::optional<ComponentHandle> hit = {}) const noexcept {
        return button_.visualState(hit);
    }

private:
    Button button_;
    std::size_t max_bytes_;
};

} // namespace graphics_ui::core

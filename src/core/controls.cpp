#include <graphics-ui/core/controls.hpp>

namespace graphics_ui::core {
namespace {
constexpr ButtonInteraction handled{{true, true}, false};
constexpr ButtonInteraction activated{{true, true}, true};
} // namespace

Result<void> Button::setEnabled(bool enabled) {
    if (auto result = input_.setFocusable(target_, enabled); !result) return result;
    enabled_ = enabled;
    if (!enabled && pressed_) {
        const auto captor = input_.captureIdentity(pressed_->pointer);
        if (!captor) return std::unexpected(captor.error());
        if (*captor == pressed_->capture) {
            if (auto result = input_.releasePointer(pressed_->pointer); !result) return result;
        }
        pressed_.reset();
    }
    return {};
}

Result<ButtonInteraction> Button::handle(const RoutedEvent& event) {
    if (!enabled_ || event.phase != EventPhase::target || event.target != target_ || event.receiver != target_)
        return ButtonInteraction{};
    if (const auto* key = std::get_if<KeyEvent>(&event.input)) {
        if (key->chord.modifiers != KeyModifiers::none ||
            (key->chord.key != enter_key && key->chord.key != space_key))
            return ButtonInteraction{};
        return key->action == KeyAction::down && !key->repeat ? activated : handled;
    }

    const auto& pointer = std::get<PointerEvent>(event.input);
    switch (pointer.action) {
    case PointerAction::down: {
        if (pointer.button != PointerButton::primary || event.pointer_hit != target_) return ButtonInteraction{};
        if (pressed_) {
            const auto captor = input_.captureIdentity(pressed_->pointer);
            if (!captor) return std::unexpected(captor.error());
            if (*captor == pressed_->capture)
                return pressed_->pointer == pointer.pointer ? handled : ButtonInteraction{};
            pressed_.reset();
        }
        if (event.pointer_capture) return ButtonInteraction{};
        const auto capture = input_.acquirePointer(pointer.pointer, target_);
        if (!capture) return std::unexpected(capture.error());
        if (auto focus = input_.setFocus(target_); !focus) {
            (void) input_.releasePointer(pointer.pointer);
            return std::unexpected(focus.error());
        }
        pressed_ = Press{pointer.pointer, *capture};
        return handled;
    }
    case PointerAction::move:
        return pressed_ && pressed_->pointer == pointer.pointer && pressed_->capture == event.pointer_capture ?
            handled : ButtonInteraction{};
    case PointerAction::up:
    case PointerAction::cancel: {
        if (!pressed_ || pressed_->pointer != pointer.pointer) return ButtonInteraction{};
        const bool owns_capture = pressed_->capture == event.pointer_capture;
        pressed_.reset();
        if (!owns_capture) return ButtonInteraction{};
        return pointer.action == PointerAction::up && pointer.button == PointerButton::primary &&
            event.pointer_hit == target_ ? activated : handled;
    }
    }
    return ButtonInteraction{};
}

Result<ControlVisualState> Button::visualState(std::optional<ComponentHandle> hit) const noexcept {
    if (!enabled_) return ControlVisualState{};
    const auto focus = input_.focus();
    if (!focus) return std::unexpected(focus.error());
    const bool hovered = hit == target_;
    bool pressed{};
    if (hovered && pressed_) {
        const auto capture = input_.captureIdentity(pressed_->pointer);
        if (!capture) return std::unexpected(capture.error());
        pressed = *capture == pressed_->capture;
    }
    return ControlVisualState{true, hovered, *focus == target_, pressed};
}

Result<ToggleInteraction> Toggle::handle(const RoutedEvent& event, bool checked) {
    const auto press = button_.handle(event);
    if (!press) return std::unexpected(press.error());
    ToggleInteraction result{press->reply, {}};
    if (press->activated) result.proposed = !checked;
    return result;
}

} // namespace graphics_ui::core

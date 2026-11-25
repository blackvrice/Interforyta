#pragma once

#include "../headless/name_composition.hpp"

namespace graphics_ui::example {

class NameField {
public:
    void focus(bool focused) {
        composition.end();
        auto target = focused ? std::optional(settings.handle(Control::username)) : std::nullopt;
        checked(settings.input().setFocus(target), "change native Settings focus");
    }

    bool focused() const { return checked(settings.beginNameInput(), "query native Settings focus").has_value(); }

    std::string displayText() const {
        if (const auto* preview = composition.preview()) return preview->text;
        return settings.name();
    }

    TextSelection displaySelection() const noexcept {
        if (const auto* preview = composition.preview()) return preview->caret;
        return settings.nameSelection();
    }

    bool insert(std::string_view text, std::optional<TextSelection> replacement = {}) {
        if (!composition.active()) composition.start(settings);
        const auto result = composition.commit(settings, text, replacement);
        composition.end();
        return result.has_value();
    }

    bool edit(TextEdit edit) {
        const auto session = checked(settings.beginNameInput(), "read native Settings focus");
        if (!session) return false;
        composition.end();
        return settings.editName(*session, edit).has_value();
    }

    Settings settings;
    NameCompositionSession composition;
};

} // namespace graphics_ui::example

#pragma once

#include "settings.hpp"

#include <graphics-ui/core/text.hpp>

namespace graphics_ui::example {

inline std::optional<std::size_t> utf16ToByte(const TextBoundaries& boundaries, std::size_t offset) noexcept {
    std::size_t units = 0, previous = 0;
    for (const auto byte : boundaries.scalars) {
        if (byte != previous) units += byte - previous == 4 ? 2 : 1;
        if (units == offset) return byte;
        if (units > offset) break;
        previous = byte;
    }
    return {};
}

inline std::optional<std::size_t> byteToUtf16(const TextBoundaries& boundaries, std::size_t offset) noexcept {
    std::size_t units = 0, previous = 0;
    for (const auto byte : boundaries.scalars) {
        if (byte != previous) units += byte - previous == 4 ? 2 : 1;
        if (byte == offset) return units;
        if (byte > offset) break;
        previous = byte;
    }
    return {};
}

class NameCompositionSession {
public:
    void start(Settings& settings) {
        end();
        session_ = checked(settings.beginNameInput(), "read composition focus session");
        if (session_) snapshot(settings);
    }

    void end() noexcept {
        session_.reset();
        clear();
        base_.clear();
    }

    void clear() noexcept { preview_.reset(); replacement_.reset(); mark_.reset(); selection_.reset(); }

    bool synchronize(Settings& settings) {
        if (!session_ || (checked(settings.beginNameInput(), "verify composition focus session") == session_ &&
                settings.nameSelection() == selected_ && settings.name() == base_)) return false;
        end();
        return true;
    }

    [[nodiscard]] Result<bool> update(Settings& settings, std::string_view preedit, TextSelection cursor,
                                      std::optional<TextSelection> replacement = {},
                                      std::span<const TextFeedbackSpan> feedback = {}) {
        if (synchronize(settings) || !session_) return std::unexpected(ErrorCode::stale_handle);
        const auto range = replacement.value_or(replacement_.value_or(selected_));
        auto boundaries = textBoundaries(preedit);
        if (!boundaries) return std::unexpected(boundaries.error());
        if (!std::ranges::binary_search(boundaries->scalars, cursor.anchor) ||
            !std::ranges::binary_search(boundaries->scalars, cursor.caret) || !validRange(range) ||
            !validateTextFeedback(preedit, feedback))
            return std::unexpected(ErrorCode::invalid_argument);
        if (preedit.empty()) {
            const auto changed = preview_.has_value();
            clear();
            return changed;
        }
        const auto first = std::min(range.anchor, range.caret), past = std::max(range.anchor, range.caret);
        if (preedit.size() > name_max_bytes - (base_.size() - (past - first))) return std::unexpected(ErrorCode::limit_exceeded);
        auto projected = base_;
        projected.replace(first, past - first, preedit);
        auto valid = settings.validateNamePreview(*session_, projected);
        if (!valid) return std::unexpected(valid.error());
        auto edges = textBoundaries(*valid);
        if (!edges) return std::unexpected(edges.error());
        const auto& graphemes = edges->graphemes;
        const auto floor = [&](std::size_t byte) { return *std::prev(std::ranges::upper_bound(graphemes, byte)); };
        const auto ceil = [&](std::size_t byte) { return *std::ranges::lower_bound(graphemes, byte); };
        const auto end = first + preedit.size();
        std::vector<TextFeedbackSpan> projected_feedback;
        if (!feedback.empty()) {
            auto styled = projectTextFeedback(*valid, first, preedit.size(), feedback);
            if (!styled) return std::unexpected(styled.error());
            projected_feedback = std::move(*styled);
        }
        preview_ = NameComposition{std::move(*valid), {ceil(first + cursor.anchor), ceil(first + cursor.caret)},
                                   {floor(first), ceil(end)}, std::move(projected_feedback)};
        replacement_ = range;
        mark_ = TextSelection{first, end};
        selection_ = TextSelection{first + cursor.anchor, first + cursor.caret};
        return true;
    }

    [[nodiscard]] Result<bool> commit(Settings& settings, std::string_view value, std::optional<TextSelection> replacement = {}) {
        if (synchronize(settings) || !session_) return std::unexpected(ErrorCode::stale_handle);
        const auto changed = preview_.has_value();
        const auto range = replacement ? replacement : replacement_;
        clear();
        if (value.empty() && !range) return changed;
        const auto committed = settings.editName(*session_, {TextEditAction::replace_selection, value, false, range});
        if (!committed) return std::unexpected(committed.error());
        snapshot(settings);
        return *committed || changed;
    }

    bool active() const noexcept { return session_.has_value(); }
    const NameComposition* preview() const & noexcept { return preview_ ? &*preview_ : nullptr; }
    const NameComposition* preview() const && = delete;
    std::optional<TextSelection> markedBytes() const noexcept { return mark_; }
    std::optional<TextSelection> selectedBytes() const noexcept { return selection_; }
    std::optional<TextSelection> replacedBytes() const noexcept { return replacement_; }

private:
    void snapshot(Settings& settings) {
        base_ = settings.name();
        selected_ = settings.nameSelection();
    }

    bool validRange(TextSelection range) const {
        if (range == selected_) return true;
        const auto boundaries = checked(textBoundaries(base_), "read composition replacement range");
        return std::ranges::binary_search(boundaries.graphemes, range.anchor) &&
               std::ranges::binary_search(boundaries.graphemes, range.caret);
    }

    std::optional<TextInput::EditSession> session_;
    TextSelection selected_;
    std::string base_;
    std::optional<TextSelection> replacement_, mark_, selection_;
    std::optional<NameComposition> preview_;
};

} // namespace graphics_ui::example

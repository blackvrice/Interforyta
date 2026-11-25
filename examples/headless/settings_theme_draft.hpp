#pragma once

#include "settings.hpp"

#include <charconv>
#include <iomanip>
#include <limits>
#include <locale>
#include <sstream>

namespace graphics_ui::example {

struct ThemeDraftError {
    std::string field;
    std::string message;
};

inline std::string formatThemeToken(const ThemeToken& token) {
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << std::setprecision(std::numeric_limits<double>::max_digits10);
    std::visit([&](const auto& value) {
        using T = std::decay_t<decltype(value)>;
        if constexpr (std::is_same_v<T, RenderColor>) {
            out << '#' << std::hex << std::setfill('0') << std::setw(2) << unsigned(value.red)
                << std::setw(2) << unsigned(value.green) << std::setw(2) << unsigned(value.blue);
        } else if constexpr (std::is_same_v<T, LayoutInsets>) {
            out << value.left << ' ' << value.top << ' ' << value.right << ' ' << value.bottom;
        } else if constexpr (std::is_same_v<T, StyleFont>) {
            out << value.em_size;
        } else out << value;
    }, token.value);
    return std::move(out).str();
}

inline std::string_view trimThemeValue(std::string_view text) noexcept {
    const auto first = text.find_first_not_of(" \t");
    if (first == text.npos) return {};
    return text.substr(first, text.find_last_not_of(" \t") - first + 1);
}

inline bool themeNumbers(std::string_view text, std::span<double> values, double minimum, double maximum) noexcept {
    for (auto& value : values) {
        text = trimThemeValue(text);
        if (text.empty()) return false;
        const auto word = text.substr(0, text.find_first_of(" \t"));
        const auto end = word.data() + word.size();
        const auto parsed = std::from_chars(word.data(), end, value);
        if (parsed.ec != std::errc{} || parsed.ptr != end || !std::isfinite(value) || value < minimum || value > maximum) return false;
        text.remove_prefix(word.size());
    }
    return trimThemeValue(text).empty();
}

inline std::string_view editThemeToken(ThemeToken& token, std::string_view text) {
    return std::visit([&](auto& value) -> std::string_view {
        using T = std::decay_t<decltype(value)>;
        if constexpr (std::is_same_v<T, RenderColor>) {
            text = trimThemeValue(text);
            if (text.size() != 7 || text.front() != '#') return "Use #RRGGBB";
            std::uint32_t rgb{};
            const auto parsed = std::from_chars(text.data() + 1, text.data() + text.size(), rgb, 16);
            if (parsed.ec != std::errc{} || parsed.ptr != text.data() + text.size()) return "Use #RRGGBB";
            value.red = static_cast<std::uint8_t>(rgb >> 16);
            value.green = static_cast<std::uint8_t>(rgb >> 8);
            value.blue = static_cast<std::uint8_t>(rgb);
        } else if constexpr (std::is_same_v<T, LayoutInsets>) {
            std::array<double, 4> padding{};
            if (!themeNumbers(text, padding, 0, 128)) return "Use four values from 0 to 128 (left top right bottom)";
            value = {padding[0], padding[1], padding[2], padding[3]};
        } else if constexpr (std::is_same_v<T, StyleFont>) {
            if (!themeNumbers(text, std::span(&value.em_size, 1), 6, 48)) return "Use a font size from 6 to 48";
        } else {
            if (!themeNumbers(text, std::span(&value, 1), 0, 128)) return "Use a gap from 0 to 128";
        }
        return {};
    }, token.value);
}

inline std::expected<void, ThemeDraftError> applyThemeDraft(Settings& settings, std::span<const std::string> fields) {
    auto candidate = settings.editableTheme();
    if (candidate.tokens.size() != fields.size()) return std::unexpected(ThemeDraftError{{}, "The theme field count changed"});
    bool changed{};
    for (auto& token : candidate.tokens) {
        const auto previous = token.value;
        if (const auto error = editThemeToken(token, fields.front()); !error.empty())
            return std::unexpected(ThemeDraftError{token.name, std::string(error)});
        changed |= previous != token.value;
        fields = fields.subspan(1);
    }
    if (changed) {
        const auto applied = settings.reloadThemePreview(std::move(candidate));
        if (!applied) return std::unexpected(ThemeDraftError{applied.error().name, "The style engine rejected this theme"});
    }
    return {};
}

} // namespace graphics_ui::example

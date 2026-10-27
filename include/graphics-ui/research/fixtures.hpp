#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <string_view>

// Experimental fixture contracts, NOT a selected GraphicsUI component/state API.
namespace graphics_ui::research {
inline constexpr std::string_view fixture_version = "1";
inline std::size_t utf8_length(std::string_view text) {
    std::size_t count = 0;
    for (std::size_t i = 0; i < text.size(); ++count) {
        auto lead = static_cast<unsigned char>(text[i]);
        std::size_t n = lead < 0x80 ? 1 : lead >= 0xc2 && lead <= 0xdf ? 2 :
            lead >= 0xe0 && lead <= 0xef ? 3 : lead >= 0xf0 && lead <= 0xf4 ? 4 : 0;
        if (!n || i + n > text.size()) throw std::invalid_argument("Invalid UTF-8");
        for (std::size_t j = 1; j < n; ++j)
            if ((static_cast<unsigned char>(text[i+j]) & 0xc0) != 0x80)
                throw std::invalid_argument("Invalid UTF-8 continuation");
        if (n == 3 && ((lead == 0xe0 && static_cast<unsigned char>(text[i+1]) < 0xa0) ||
                      (lead == 0xed && static_cast<unsigned char>(text[i+1]) >= 0xa0)))
            throw std::invalid_argument("Invalid UTF-8 scalar");
        if (n == 4 && ((lead == 0xf0 && static_cast<unsigned char>(text[i+1]) < 0x90) ||
                      (lead == 0xf4 && static_cast<unsigned char>(text[i+1]) >= 0x90)))
            throw std::invalid_argument("Invalid UTF-8 scalar");
        i += n;
    }
    return count;
}
struct SettingsModel {
    int volume = 50;
    bool notifications = true;
    std::string language = "English";
    std::string username = "Guest";
    bool dark = true;
    int save_count = 0;
    [[nodiscard]] bool valid() const {
        try { const auto n = utf8_length(username); return n > 0 && n <= 32 && volume >= 0 && volume <= 100; }
        catch (const std::invalid_argument&) { return false; }
    }
    bool save() { if (!valid()) return false; ++save_count; return true; }
};
struct VisibleRange { std::size_t begin{}, end{}; };
inline VisibleRange visible_range(std::size_t count, double scroll, double height,
                                  double row_height, std::size_t overscan = 2) {
    if (!std::isfinite(scroll) || !std::isfinite(height) || !std::isfinite(row_height) ||
        height < 0 || row_height <= 0) throw std::invalid_argument("Invalid list geometry");
    if (!count || height == 0) return {};
    scroll = std::clamp(scroll, 0.0, std::max(0.0, double(count) * row_height - height));
    auto first = std::min(count, static_cast<std::size_t>(std::floor(scroll / row_height)));
    auto last = std::min(count, static_cast<std::size_t>(std::ceil((scroll + height) / row_height)));
    return {first > overscan ? first - overscan : 0, last + std::min(overscan, count-last)};
}
}

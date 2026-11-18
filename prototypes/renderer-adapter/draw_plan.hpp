#pragma once

#include "recording.hpp"
#include <array>
#include <span>

namespace graphics_ui::sdk_study {

namespace pc = prototype_contract;
using Rect = pc::Rect;
using Pixel = std::array<std::uint8_t, 4>;
static_assert(sizeof(Pixel) == 4);
inline constexpr Pixel background{16, 24, 32, 255};
inline constexpr Pixel white{255, 255, 255, 255};

struct Bitmap {
    int width{}, height{};
    std::vector<Pixel> pixels;
};
struct GlyphRun {
    Rect bounds;
    std::vector<std::uint8_t> coverage;
    unsigned glyphs{}, hangul{};
};
std::vector<GlyphRun> glyph_runs(std::string_view text, Rect bounds, Rect clip);

enum class Page : unsigned { color, glyph, count };
struct Quad {
    Rect destination, source, clip;
    Page page{};
    Pixel tint{};
};
struct Batch {
    Rect clip;
    Page page{};
    unsigned first_index{}, count{};
};
struct DrawPlan {
    int width{}, height{};
    std::array<Bitmap, static_cast<unsigned>(Page::count)> atlas;
    std::vector<Quad> quads;
    std::vector<Batch> batches;
    unsigned images{}, glyphs{}, hangul{}, glyph_pixels{};
};
struct Reference {
    Bitmap bitmap;
    std::vector<bool> blended;
};

Rect intersect(Rect a, Rect b);
DrawPlan prepare(const pc::Frame& frame, const std::map<std::string, Bitmap>& images);
Reference mock(const DrawPlan& plan);

} // namespace graphics_ui::sdk_study

#include "draw_plan.hpp"
#include <algorithm>
#include <charconv>

namespace graphics_ui::sdk_study {
namespace {
constexpr int atlas_width = 1000;
constexpr int atlas_height_limit = 2048;
constexpr unsigned max_batches = 240;

bool same(Rect a, Rect b) { return a.x == b.x && a.y == b.y && a.width == b.width && a.height == b.height; }
bool empty(Rect r) { return r.width <= 0 || r.height <= 0; }
void validate(Rect r) {
    if (r.x < -4096 || r.y < -4096 || r.x > 4096 || r.y > 4096 ||
        r.width < 0 || r.height < 0 || r.width > 4096 || r.height > 4096)
        throw std::invalid_argument("Unsupported UI command bounds");
}

Pixel color(std::string_view text) {
    if ((text.size() != 7 && text.size() != 9) || text.front() != '#')
        throw std::invalid_argument("UI color must be #RRGGBB or #RRGGBBAA");
    auto pixel = white;
    for (std::size_t i = 0; i < (text.size() - 1) / 2; ++i) {
        const char* begin = text.data() + 1 + 2 * i;
        unsigned v{};
        const auto parsed = std::from_chars(begin, begin + 2, v, 16);
        if (parsed.ec != std::errc{} || parsed.ptr != begin + 2) throw std::invalid_argument("Invalid UI color hex digits");
        pixel[i] = static_cast<std::uint8_t>(v);
    }
    return pixel;
}

class Atlas {
    int x_{1}, y_{1}, row_height_{};
public:
    Bitmap bitmap{atlas_width, 1, std::vector<Pixel>(atlas_width)};
    Rect insert(const Bitmap& item) {
        if (item.width < 1 || item.height < 1 || item.width > atlas_width - 2 || item.height > atlas_height_limit - 2 ||
            item.pixels.size() != std::size_t(item.width) * item.height)
            throw std::invalid_argument("Invalid or oversized atlas entry");
        if (x_ + item.width >= atlas_width) {
            x_ = 1;
            y_ += row_height_ + 1;
            row_height_ = 0;
        }
        if (y_ + item.height >= atlas_height_limit) throw std::invalid_argument("Atlas page capacity exceeded");
        const Rect result{x_, y_, item.width, item.height};
        bitmap.height = std::max(bitmap.height, y_ + item.height + 1);
        bitmap.pixels.resize(std::size_t(atlas_width) * bitmap.height);
        for (int row = 0; row < item.height; ++row) {
            const auto first = item.pixels.begin() + std::ptrdiff_t(row) * item.width;
            std::copy_n(first, item.width, bitmap.pixels.begin() + std::ptrdiff_t(y_ + row) * atlas_width + x_);
        }
        x_ += item.width + 1;
        row_height_ = std::max(row_height_, item.height);
        return result;
    }
};

void append(DrawPlan& plan, Rect dst, Rect src, Rect clip, Page page, Pixel tint) {
    if (empty(intersect(dst, clip)) || tint[3] == 0) return;
    if (plan.batches.empty() || plan.batches.back().page != page || !same(plan.batches.back().clip, clip)) {
        if (plan.batches.size() >= max_batches) throw std::invalid_argument("Frame exceeds SDK descriptor plan");
        plan.batches.push_back({clip, page, static_cast<unsigned>(plan.quads.size()) * 6, 0});
    }
    plan.quads.push_back({dst, src, clip, page, tint});
    plan.batches.back().count += 6;
}
}

Rect intersect(Rect a, Rect b) {
    const int x = std::max(a.x, b.x), y = std::max(a.y, b.y);
    return {x, y, std::max(0, std::min(a.x + a.width, b.x + b.width) - x),
                  std::max(0, std::min(a.y + a.height, b.y + b.height) - y)};
}

DrawPlan prepare(const pc::Frame& frame, const std::map<std::string, Bitmap>& images) {
    if (frame.width < 1 || frame.height < 1 || frame.width > 2048 || frame.height > 2048 || frame.paint.size() > 1024)
        throw std::invalid_argument("Unsupported UI frame size");
    DrawPlan plan{};
    plan.width = frame.width;
    plan.height = frame.height;
    Atlas colors, glyphs;
    const auto solid = colors.insert({1, 1, {white}});
    std::map<std::string, Rect> packed_images;
    std::vector<Rect> clips{{0, 0, frame.width, frame.height}};
    for (const auto& cmd : frame.paint) {
        validate(cmd.bounds);
        if (cmd.op == "push_clip") {
            if (clips.size() == 33) throw std::invalid_argument("UI clip nesting limit exceeded");
            clips.push_back(intersect(clips.back(), cmd.bounds));
            continue;
        }
        if (cmd.op == "pop_clip") {
            if (clips.size() == 1) throw std::invalid_argument("UI clip stack underflow");
            clips.pop_back();
            continue;
        }
        const auto clip = clips.back();
        const auto tint = color(cmd.color);
        if (cmd.op == "fill_rect") {
            append(plan, cmd.bounds, solid, clip, Page::color, tint);
        } else if (cmd.op == "image") {
            const auto image = images.find(cmd.text);
            if (image == images.end()) throw std::invalid_argument("Unknown UI image identifier");
            if (empty(intersect(cmd.bounds, clip)) || tint[3] == 0) continue;
            auto placed = packed_images.find(cmd.text);
            if (placed == packed_images.end()) placed = packed_images.emplace(cmd.text, colors.insert(image->second)).first;
            append(plan, cmd.bounds, placed->second, clip, Page::color, tint);
            ++plan.images;
        } else if (cmd.op == "text") {
            if (cmd.text.size() > 512) throw std::invalid_argument("UI text byte limit exceeded");
            const auto text_clip = intersect(cmd.bounds, clip);
            if (empty(text_clip) || cmd.text.empty() || tint[3] == 0) continue;
            for (const auto& run : glyph_runs(cmd.text, cmd.bounds, text_clip)) {
                Bitmap mask{run.bounds.width, run.bounds.height, {}};
                mask.pixels.reserve(run.coverage.size());
                for (const auto alpha : run.coverage) mask.pixels.push_back({255, 255, 255, alpha});
                append(plan, run.bounds, glyphs.insert(mask), clip, Page::glyph, tint);
                plan.glyphs += run.glyphs;
                plan.hangul += run.hangul;
                plan.glyph_pixels += static_cast<unsigned>(std::count(run.coverage.begin(), run.coverage.end(), std::uint8_t{255}));
            }
        } else {
            throw std::invalid_argument("Unknown UI paint command");
        }
    }
    if (clips.size() != 1) throw std::invalid_argument("Unclosed UI clip stack");
    plan.atlas = {std::move(colors.bitmap), std::move(glyphs.bitmap)};
    return plan;
}

Reference mock(const DrawPlan& plan) {
    constexpr int byte_max = 255;
    constexpr int alpha_scale = byte_max * byte_max;
    constexpr int channel_scale = alpha_scale * byte_max;
    const auto size = std::size_t(plan.width) * plan.height;
    Reference expected{{plan.width, plan.height, std::vector<Pixel>(size, background)}, std::vector<bool>(size)};
    for (const auto& q : plan.quads) {
        const auto& sheet = plan.atlas.at(static_cast<unsigned>(q.page));
        const auto area = intersect(q.destination, q.clip);
        for (int y = area.y; y < area.y + area.height; ++y) {
            for (int x = area.x; x < area.x + area.width; ++x) {
                const int u = q.source.x + ((2 * (x - q.destination.x) + 1) * q.source.width) / (2 * q.destination.width);
                const int v = q.source.y + ((2 * (y - q.destination.y) + 1) * q.source.height) / (2 * q.destination.height);
                const auto source = sheet.pixels.at(std::size_t(v) * sheet.width + u);
                const int alpha_product = int(source[3]) * q.tint[3];
                const int alpha = (alpha_product + byte_max / 2) / byte_max;
                if (alpha == 0) continue;
                const auto index = std::size_t(y) * plan.width + x;
                auto& pixel = expected.bitmap.pixels[index];
                for (int c = 0; c < 3; ++c) {
                    // Keep continuous tint and alpha until the target channel is quantized.
                    const auto over = std::int64_t(source[c]) * q.tint[c] * alpha_product +
                        std::int64_t(pixel[c]) * (alpha_scale - alpha_product) * byte_max;
                    pixel[c] = static_cast<std::uint8_t>((over + channel_scale / 2) / channel_scale);
                }
                pixel[3] = static_cast<std::uint8_t>(alpha);
                expected.blended[index] = (source[3] != 255 || q.tint[3] != 255) ||
                    ((q.tint != white && q.page == Page::color) && !std::all_of(source.begin(), source.begin() + 3,
                                                                  [](auto part) { return part == 255; }));
            }
        }
    }
    return expected;
}

} // namespace graphics_ui::sdk_study

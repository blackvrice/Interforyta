#include "glyph_atlas.hpp"

#include <pango/pangoft2.h>

#include <algorithm>
#include <cmath>
#include <exception>
#include <limits>
#include <map>
#include <tuple>
#include <utility>

namespace graphics_ui::sdk::detail {
namespace {
constexpr std::uint32_t page_edge = 256, page_limit = 32;
constexpr double max_text_coordinate = 1048576;

struct TextFailure { Error error; };

struct GObjectDeleter {
    template<class T> void operator()(T* object) const noexcept { if (object) g_object_unref(object); }
};
template<class T> using ObjectPtr = std::unique_ptr<T, GObjectDeleter>;
using DescriptionPtr = std::unique_ptr<PangoFontDescription, decltype(&pango_font_description_free)>;
using GlyphStringPtr = std::unique_ptr<PangoGlyphString, decltype(&pango_glyph_string_free)>;

void validateUtf8(std::string_view value) {
    if (value.size() > static_cast<std::size_t>(std::numeric_limits<int>::max()))
        throw TextFailure{{ErrorCode::limit_exceeded, "UTF-8 input exceeds the Linux text layout limit"}};
    // PangoLayout is NUL-terminated internally. Never silently truncate a
    // valid Core string containing an embedded NUL.
    if (value.contains('\0'))
        throw TextFailure{{ErrorCode::unsupported_command, "Embedded NUL is unsupported by the Linux glyph layout"}};
    if (!g_utf8_validate(value.data(), static_cast<gssize>(value.size()), nullptr))
        throw TextFailure{{ErrorCode::invalid_argument, "Invalid UTF-8 text or font family"}};
}

int physicalUnits(double logical, double scale) {
    const auto value = logical * scale;
    if (!std::isfinite(value) || std::abs(value) > max_text_coordinate)
        throw TextFailure{{ErrorCode::limit_exceeded, "Text coordinates exceed the Linux rasterizer range"}};
    return static_cast<int>(std::lround(value * PANGO_SCALE));
}

int snap(std::int64_t units) {
    if (std::abs(static_cast<double>(units)) > max_text_coordinate * PANGO_SCALE)
        throw TextFailure{{ErrorCode::limit_exceeded, "Shaped glyph origin exceeds the Linux rasterizer range"}};
    return PANGO_PIXELS(static_cast<int>(units));
}

struct GlyphKey {
    std::size_t font;
    PangoGlyph glyph;
    bool operator<(const GlyphKey& other) const noexcept { return std::tie(font, glyph) < std::tie(other.font, other.glyph); }
};

struct Entry {
    int bearing_x{}, bearing_y{};
    std::uint32_t x{}, y{}, width{}, height{};
};

// Pango computes visual run order, fallback, bidi and baseline positions.
// The renderer callback only captures glyph runs; no C++ exception may cross
// the C ABI and the sink lives exclusively during synchronous draw_layout.
struct RunSink {
    void* data{};
    void (*append)(void*, PangoFont*, PangoGlyphString*, int, int){};
    std::exception_ptr failure;
};
struct GraphicsUIAtlasLayoutRenderer { PangoRenderer parent_instance; RunSink* sink; };
struct GraphicsUIAtlasLayoutRendererClass { PangoRendererClass parent_class; };
G_DEFINE_TYPE(GraphicsUIAtlasLayoutRenderer, graphicsui_atlas_layout_renderer, PANGO_TYPE_RENDERER)

void captureGlyphs(PangoRenderer* renderer, PangoFont* font, PangoGlyphString* glyphs, int x, int y) noexcept {
    auto* sink = reinterpret_cast<GraphicsUIAtlasLayoutRenderer*>(renderer)->sink;
    if (!sink || sink->failure) return;
    try {
        sink->append(sink->data, font, glyphs, x, y);
    } catch (...) {
        sink->failure = std::current_exception();
    }
}

void graphicsui_atlas_layout_renderer_class_init(GraphicsUIAtlasLayoutRendererClass* type) {
    PANGO_RENDERER_CLASS(type)->draw_glyphs = captureGlyphs;
}
void graphicsui_atlas_layout_renderer_init(GraphicsUIAtlasLayoutRenderer* renderer) { renderer->sink = nullptr; }

bool colorFont(PangoFont* font) noexcept {
    if (!PANGO_IS_FC_FONT(font)) return false;
    const auto* pattern = pango_fc_font_get_pattern(PANGO_FC_FONT(font));
    FcBool color = FcFalse;
    return pattern && FcPatternGetBool(pattern, FC_COLOR, 0, &color) == FcResultMatch && color;
}
} // namespace

struct GlyphAtlas::Impl {
    std::size_t fontIndex(PangoFont* font) {
        const auto found = std::ranges::find_if(fonts, [&](const auto& entry) { return entry.get() == font; });
        if (found != fonts.end()) return static_cast<std::size_t>(found - fonts.begin());
        // A strong reference prevents a retired font object address from
        // aliasing an unrelated face/size already represented in the atlas.
        ObjectPtr<PangoFont> retained{PANGO_FONT(g_object_ref(font))};
        fonts.push_back(std::move(retained));
        return fonts.size() - 1;
    }

    Entry store(PangoRectangle bounds, std::span<const std::uint8_t> coverage, std::size_t pitch) {
        const auto width = static_cast<std::uint32_t>(bounds.width), height = static_cast<std::uint32_t>(bounds.height);
        auto next_x = x, next_y = y, next_row_height = row_height, next_page = page;
        if (next_x + width >= page_edge) {
            next_x = 1;
            next_y += next_row_height + 1;
            next_row_height = 0;
        }
        if (next_y + height >= page_edge) {
            ++next_page;
            next_x = next_y = 1;
            next_row_height = 0;
        }
        if (next_page == page_limit)
            throw TextFailure{{ErrorCode::limit_exceeded, "Glyph atlas reached its page limit; reset it before retrying"}};
        const auto pixel_count = std::size_t(next_page + 1) * page_edge * page_edge;
        if (pixels.size() < pixel_count) pixels.resize(pixel_count, {0, 0, 0, 0});
        const auto atlas_y = next_page * page_edge + next_y;
        for (std::uint32_t row = 0; row < height; ++row)
            for (std::uint32_t col = 0; col < width; ++col)
                pixels[std::size_t(atlas_y + row) * page_edge + next_x + col] =
                    {255, 255, 255, coverage[std::size_t(row) * pitch + col]};
        x = next_x + width + 1;
        y = next_y;
        row_height = std::max(next_row_height, height);
        page = next_page;
        ++revision;
        return {bounds.x, bounds.y, next_x, atlas_y, width, height};
    }

    Entry rasterize(PangoFont* font, PangoGlyph glyph) {
        PangoRectangle ink{};
        pango_font_get_glyph_extents(font, glyph, &ink, nullptr);
        pango_extents_to_pixels(&ink, nullptr);
        if (ink.width <= 0 || ink.height <= 0) return {};
        if (ink.width > int(page_edge - 2) || ink.height > int(page_edge - 2))
            throw TextFailure{{ErrorCode::limit_exceeded, "Glyph bitmap exceeds one atlas page"}};
        // Hinting and antialiasing can extend beyond the font's nominal ink
        // metrics (observed on Noto CJK). Rasterize with a small guard and
        // pack the actual nonzero bitmap, never clip at the metric edge.
        constexpr int guard = 4;
        const int pitch = ink.width + 2 * guard, rows = ink.height + 2 * guard;
        std::vector<std::uint8_t> coverage(std::size_t(pitch) * rows);
        FT_Bitmap bitmap{};
        bitmap.rows = static_cast<unsigned int>(rows);
        bitmap.width = static_cast<unsigned int>(pitch);
        bitmap.pitch = pitch;
        bitmap.buffer = coverage.data();
        bitmap.num_grays = 256;
        bitmap.pixel_mode = FT_PIXEL_MODE_GRAY;
        GlyphStringPtr one{pango_glyph_string_new(), &pango_glyph_string_free};
        pango_glyph_string_set_size(one.get(), 1);
        one->glyphs[0] = {};
        one->glyphs[0].glyph = glyph;
        one->log_clusters[0] = 0;
        // PangoFT2 uses the same loaded font that shaped the run. Rasterize at
        // an integer baseline independently of the glyph's final screen position.
        pango_ft2_render(&bitmap, font, one.get(), guard - ink.x, guard - ink.y);
        int left = pitch, top = rows, right = -1, bottom = -1;
        for (int row = 0; row < rows; ++row) {
            for (int col = 0; col < pitch; ++col) {
                if (!coverage[std::size_t(row) * pitch + col]) continue;
                left = std::min(left, col); right = std::max(right, col);
                top = std::min(top, row); bottom = std::max(bottom, row);
            }
        }
        if (right < left) return {};
        if (left == 0 || top == 0 || right == pitch - 1 || bottom == rows - 1)
            throw TextFailure{{ErrorCode::backend_failure, "Glyph ink exceeded the PangoFT2 raster guard"}};
        const PangoRectangle actual{ink.x - guard + left, ink.y - guard + top, right - left + 1, bottom - top + 1};
        if (actual.width > int(page_edge - 2) || actual.height > int(page_edge - 2))
            throw TextFailure{{ErrorCode::limit_exceeded, "Glyph bitmap exceeds one atlas page"}};
        return store(actual, std::span(coverage).subspan(std::size_t(top) * pitch + left), pitch);
    }

    void appendRun(std::vector<GlyphQuad>& result, PangoFont* font, PangoGlyphString* glyphs,
                   int origin_x, int baseline, core::RenderColor color) {
        if (!glyphs || glyphs->num_glyphs == 0 || color.alpha == 0) return;
        if (!font) throw TextFailure{{ErrorCode::backend_failure, "Pango returned a shaped run without a font"}};
        const auto index = fontIndex(font);
        const bool color_font = colorFont(font);
        std::int64_t pen = origin_x;
        for (int i = 0; i < glyphs->num_glyphs; ++i) {
            const auto& info = glyphs->glyphs[i];
            const auto glyph = info.glyph;
            const auto left = snap(pen + info.geometry.x_offset);
            const auto top = snap(std::int64_t(baseline) + info.geometry.y_offset);
            pen += info.geometry.width;
            if (glyph == PANGO_GLYPH_EMPTY) continue;
            // This provider uses a coverage-only atlas. Do not pretend that
            // a color font/glyph was rendered correctly by discarding RGB.
            if (info.attr.is_color || color_font)
                throw TextFailure{{ErrorCode::unsupported_command, "Color glyphs require the future Linux color font provider"}};
            if (glyph == 0 || (glyph & PANGO_GLYPH_UNKNOWN_FLAG)) ++statistics.missing_glyphs;
            const GlyphKey key{index, glyph};
            auto [cached, inserted] = entries.try_emplace(key);
            if (inserted) {
                try {
                    cached->second = rasterize(font, glyph);
                    ++statistics.rasterizations;
                } catch (...) {
                    entries.erase(cached);
                    throw;
                }
            } else {
                ++statistics.cache_hits;
            }
            const auto& entry = cached->second;
            if (entry.width == 0) continue;
            result.push_back({left + entry.bearing_x, top + entry.bearing_y,
                              entry.x, entry.y, entry.width, entry.height, color});
        }
    }

    ObjectPtr<PangoFontMap> font_map;
    ObjectPtr<PangoContext> context;
    ObjectPtr<GraphicsUIAtlasLayoutRenderer> layout_renderer;
    std::map<core::FontId, std::string> names;
    std::vector<ObjectPtr<PangoFont>> fonts;
    std::map<GlyphKey, Entry> entries;
    std::vector<core::RenderColor> pixels;
    std::uint32_t x = 1, y = 1, row_height{}, page{};
    std::uint64_t revision{};
    GlyphAtlasStatistics statistics;
};

Result<std::unique_ptr<GlyphAtlas>> GlyphAtlas::create() {
    auto impl = std::make_unique<Impl>();
    impl->font_map.reset(pango_ft2_font_map_new());
    if (!impl->font_map) return std::unexpected(Error{ErrorCode::backend_failure, "Create Linux PangoFT2 font map"});
    pango_ft2_font_map_set_resolution(PANGO_FT2_FONT_MAP(impl->font_map.get()), 96., 96.);
    impl->context.reset(pango_font_map_create_context(impl->font_map.get()));
    if (!impl->context) return std::unexpected(Error{ErrorCode::backend_failure, "Create Linux Pango text context"});
    pango_context_set_round_glyph_positions(impl->context.get(), TRUE);
    impl->layout_renderer.reset(static_cast<GraphicsUIAtlasLayoutRenderer*>(g_object_new(graphicsui_atlas_layout_renderer_get_type(), nullptr)));
    if (!impl->layout_renderer) return std::unexpected(Error{ErrorCode::backend_failure, "Create Linux glyph run capture"});
    return std::unique_ptr<GlyphAtlas>(new GlyphAtlas(std::move(impl)));
}

Result<void> GlyphAtlas::registerFont(core::FontId id, std::string_view family) {
    try {
        validateUtf8(family);
        if (const auto current = impl_->names.find(id); current != impl_->names.end()) {
            if (current->second == family) return {};
            return std::unexpected(Error{ErrorCode::invalid_state, "Font ID already names a different family"});
        }
        std::string name(family);
        if (!pango_font_map_get_family(impl_->font_map.get(), name.c_str()))
            return std::unexpected(Error{ErrorCode::invalid_argument, "System font family was not found"});
        impl_->names.emplace(id, std::move(name));
        return {};
    } catch (TextFailure& failure) {
        return std::unexpected(std::move(failure.error));
    }
}

Result<std::vector<GlyphQuad>> GlyphAtlas::layout(const core::DrawText& text, double dpi_scale) {
    try {
        const auto found = impl_->names.find(text.font);
        if (found == impl_->names.end())
            return std::unexpected(Error{ErrorCode::unsupported_command, "DisplayList references an unregistered font ID"});
        validateUtf8(text.utf8);
        if (text.utf8.empty() || text.color.alpha == 0) return std::vector<GlyphQuad>{};
        const auto size = physicalUnits(text.em_size, dpi_scale);
        const auto x = physicalUnits(text.bounds.x, dpi_scale), y = physicalUnits(text.bounds.y, dpi_scale);
        (void)physicalUnits(text.bounds.width, dpi_scale);
        (void)physicalUnits(text.bounds.height, dpi_scale);
        if (size <= 0) return std::unexpected(Error{ErrorCode::limit_exceeded, "Scaled font size is below rasterizer precision"});
        // Bound the native fixed-point layout's input before the library adds
        // advances. Large editor documents must be sliced into visible runs.
        if (double(text.utf8.size()) * std::max(1., double(size) / PANGO_SCALE) > max_text_coordinate)
            return std::unexpected(Error{ErrorCode::limit_exceeded, "Text run exceeds the Linux layout budget"});
        DescriptionPtr desc{pango_font_description_new(), &pango_font_description_free};
        std::string family_chain = text.style.font_family.empty() ? found->second : text.style.font_family;
        for (const auto& fb : text.style.fallback_families) {
            if (!fb.empty()) {
                family_chain += ",";
                family_chain += fb;
            }
        }
        if (family_chain != found->second) {
            family_chain += ",";
            family_chain += found->second;
        }
        pango_font_description_set_family(desc.get(), family_chain.c_str());
        pango_font_description_set_absolute_size(desc.get(), size);
        const int clamped_weight = std::clamp<int>(text.style.weight == 0 ? 400 : text.style.weight, 100, 1000);
        pango_font_description_set_weight(desc.get(), static_cast<PangoWeight>(clamped_weight));
        const PangoStyle pstyle = (text.style.style == core::FontStyle::italic) ? PANGO_STYLE_ITALIC
                                : (text.style.style == core::FontStyle::oblique) ? PANGO_STYLE_OBLIQUE
                                                                                 : PANGO_STYLE_NORMAL;
        pango_font_description_set_style(desc.get(), pstyle);
        const PangoStretch pstretch = static_cast<PangoStretch>(
            std::clamp<int>(static_cast<int>(text.style.stretch) - 1, 0, 8));
        pango_font_description_set_stretch(desc.get(), pstretch);

        ObjectPtr<PangoLayout> layout{pango_layout_new(impl_->context.get())};
        pango_layout_set_font_description(layout.get(), desc.get());
        if (text.style.wrapping == core::TextWrapping::no_wrap) {
            pango_layout_set_width(layout.get(), -1);
        } else {
            pango_layout_set_width(layout.get(), physicalUnits(text.bounds.width, dpi_scale));
            pango_layout_set_wrap(layout.get(),
                text.style.wrapping == core::TextWrapping::word_wrap ? PANGO_WRAP_WORD_CHAR : PANGO_WRAP_CHAR);
        }
        if (text.style.alignment == core::TextAlignment::center) {
            pango_layout_set_alignment(layout.get(), PANGO_ALIGN_CENTER);
        } else if (text.style.alignment == core::TextAlignment::right) {
            pango_layout_set_alignment(layout.get(), PANGO_ALIGN_RIGHT);
        } else if (text.style.alignment == core::TextAlignment::justify) {
            pango_layout_set_justify(layout.get(), TRUE);
        }
        if (text.style.trimming == core::TextTrimming::character_ellipsis ||
            text.style.trimming == core::TextTrimming::word_ellipsis) {
            pango_layout_set_ellipsize(layout.get(), PANGO_ELLIPSIZE_END);
        }
        if (text.style.letter_spacing != 0.0 || text.style.tabular_numbers) {
            PangoAttrList* attrs = pango_attr_list_new();
            if (text.style.letter_spacing != 0.0) {
                pango_attr_list_insert(attrs, pango_attr_letter_spacing_new(
                    physicalUnits(text.style.letter_spacing, dpi_scale)));
            }
            if (text.style.tabular_numbers) {
                pango_attr_list_insert(attrs, pango_attr_font_features_new("tnum=1"));
            }
            pango_layout_set_attributes(layout.get(), attrs);
            pango_attr_list_unref(attrs);
        }
        pango_layout_set_text(layout.get(), text.utf8.data(), static_cast<int>(text.utf8.size()));
        std::vector<GlyphQuad> result;
        struct Invocation { Impl& atlas; std::vector<GlyphQuad>& quads; core::RenderColor color; } invocation{*impl_, result, text.color};
        RunSink sink{&invocation, [](void* data, PangoFont* font, PangoGlyphString* glyphs, int x, int y) {
            auto& call = *static_cast<Invocation*>(data);
            call.atlas.appendRun(call.quads, font, glyphs, x, y, call.color);
        }, {}};
        impl_->layout_renderer->sink = &sink;
        pango_renderer_draw_layout(PANGO_RENDERER(impl_->layout_renderer.get()), layout.get(), x, y);
        impl_->layout_renderer->sink = nullptr;
        if (sink.failure) std::rethrow_exception(sink.failure);
        return result;
    } catch (TextFailure& failure) {
        return std::unexpected(std::move(failure.error));
    }
}

TextureView GlyphAtlas::texture() const noexcept {
    return {page_edge, static_cast<std::uint32_t>(impl_->pixels.size() / page_edge),
            Format::rgba8_unorm, page_edge * sizeof(core::RenderColor), std::as_bytes(std::span(impl_->pixels))};
}

std::uint64_t GlyphAtlas::revision() const noexcept { return impl_->revision; }

GlyphAtlasStatistics GlyphAtlas::statistics() const noexcept {
    auto current = impl_->statistics;
    current.pages = impl_->pixels.size() / (page_edge * page_edge);
    current.cached_glyphs = impl_->entries.size();
    return current;
}

void GlyphAtlas::reset() noexcept {
    std::vector<core::RenderColor>().swap(impl_->pixels);
    impl_->entries.clear();
    std::vector<ObjectPtr<PangoFont>>().swap(impl_->fonts);
    impl_->page = impl_->row_height = 0;
    impl_->x = impl_->y = 1;
    impl_->revision = 0;
}

GlyphAtlas::GlyphAtlas(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}
GlyphAtlas::~GlyphAtlas() = default;
} // namespace graphics_ui::sdk::detail

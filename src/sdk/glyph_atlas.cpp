#include "glyph_atlas.hpp"

#include <utility>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <dwrite_3.h>
#include <wrl/client.h>
#undef DrawText // Win32 macro collides with the portable command type.

#include <algorithm>
#include <cmath>
#include <exception>
#include <limits>
#include <map>
#include <tuple>
#include <unordered_map>
#endif

namespace graphics_ui::sdk::detail {
namespace {
Error unavailable() {
    return {ErrorCode::unsupported_capability, "The glyph atlas requires Windows DirectWrite"};
}
} // namespace

#ifdef _WIN32
namespace {
using Microsoft::WRL::ComPtr;
// 512x512 페이지 x 최대 32페이지 = 최대 32 MiB 아틀라스 예산 (가득 차면 자동 리셋 복구).
constexpr std::uint32_t page_edge = 512, page_limit = 32;
constexpr float max_text_coordinate = 1048576;

struct TextFailure { Error error; };

void check(HRESULT status, const char* operation) {
    if (SUCCEEDED(status)) return;
    auto code = ErrorCode::backend_failure;
    if (status == E_OUTOFMEMORY) code = ErrorCode::out_of_memory;
    if (status == E_INVALIDARG) code = ErrorCode::invalid_argument;
    throw TextFailure{{code, operation, status}};
}

std::wstring utf16(std::string_view text) {
    if (text.empty()) return {};
    if (text.size() > static_cast<std::size_t>(std::numeric_limits<int>::max()))
        throw TextFailure{{ErrorCode::limit_exceeded, "UTF-8 input exceeds the DirectWrite conversion limit"}};
    const auto bytes = static_cast<int>(text.size());
    const auto units = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), bytes, nullptr, 0);
    if (!units) throw TextFailure{{ErrorCode::invalid_argument, "Invalid UTF-8 text or font family", GetLastError()}};
    std::wstring converted(units, L'\0');
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), bytes, converted.data(), units) != units)
        throw TextFailure{{ErrorCode::backend_failure, "UTF-8 conversion failed", GetLastError()}};
    return converted;
}

float physical(double logical, double scale) {
    const double value = logical * scale;
    if (!std::isfinite(value) || std::abs(value) > max_text_coordinate)
        throw TextFailure{{ErrorCode::limit_exceeded, "Text coordinates exceed the rasterizer range"}};
    return static_cast<float>(value);
}

DWRITE_FONT_WEIGHT toDWriteWeight(std::uint16_t weight) noexcept {
    const int clamped = std::clamp<int>(weight == 0 ? 400 : weight, 1, 999);
    return static_cast<DWRITE_FONT_WEIGHT>(clamped);
}

DWRITE_FONT_STYLE toDWriteStyle(core::FontStyle style) noexcept {
    switch (style) {
    case core::FontStyle::italic: return DWRITE_FONT_STYLE_ITALIC;
    case core::FontStyle::oblique: return DWRITE_FONT_STYLE_OBLIQUE;
    case core::FontStyle::normal:
    default: return DWRITE_FONT_STYLE_NORMAL;
    }
}

DWRITE_FONT_STRETCH toDWriteStretch(core::FontStretch stretch) noexcept {
    const int v = std::clamp<int>(static_cast<int>(stretch), 1, 9);
    return static_cast<DWRITE_FONT_STRETCH>(v);
}

DWRITE_TEXT_ALIGNMENT toDWriteTextAlignment(core::TextAlignment align) noexcept {
    switch (align) {
    case core::TextAlignment::center: return DWRITE_TEXT_ALIGNMENT_CENTER;
    case core::TextAlignment::right: return DWRITE_TEXT_ALIGNMENT_TRAILING;
    case core::TextAlignment::justify: return DWRITE_TEXT_ALIGNMENT_JUSTIFIED;
    case core::TextAlignment::left:
    default: return DWRITE_TEXT_ALIGNMENT_LEADING;
    }
}

DWRITE_PARAGRAPH_ALIGNMENT toDWriteParagraphAlignment(core::VerticalAlignment align) noexcept {
    switch (align) {
    case core::VerticalAlignment::center: return DWRITE_PARAGRAPH_ALIGNMENT_CENTER;
    case core::VerticalAlignment::bottom: return DWRITE_PARAGRAPH_ALIGNMENT_FAR;
    case core::VerticalAlignment::top:
    default: return DWRITE_PARAGRAPH_ALIGNMENT_NEAR;
    }
}

DWRITE_WORD_WRAPPING toDWriteWrapping(core::TextWrapping wrap) noexcept {
    switch (wrap) {
    case core::TextWrapping::wrap: return DWRITE_WORD_WRAPPING_CHARACTER;
    case core::TextWrapping::word_wrap: return DWRITE_WORD_WRAPPING_WRAP;
    case core::TextWrapping::no_wrap:
    default: return DWRITE_WORD_WRAPPING_NO_WRAP;
    }
}

DWRITE_FONT_FEATURE_TAG makeDWriteFeatureTag(const std::array<char, 4>& tag) noexcept {
    return static_cast<DWRITE_FONT_FEATURE_TAG>(
        DWRITE_MAKE_OPENTYPE_TAG(tag[0], tag[1], tag[2], tag[3]));
}

struct GlyphKey {
    std::size_t face;
    float em;
    UINT16 glyph;
    DWRITE_MEASURING_MODE measuring;
    core::FontSmoothing smoothing;

    bool operator<(const GlyphKey& other) const noexcept {
        return std::tie(face, em, glyph, measuring, smoothing) <
               std::tie(other.face, other.em, other.glyph, other.measuring, other.smoothing);
    }
};

struct Entry {
    int bearing_x{}, bearing_y{};
    std::uint32_t x{}, y{}, width{}, height{};
};
} // namespace

struct GlyphAtlas::Impl {
    struct LayoutRenderer;

    std::size_t faceIndex(IDWriteFontFace& face) {
        ComPtr<IDWriteFontFace3> advanced;
        check(face.QueryInterface(IID_PPV_ARGS(advanced.GetAddressOf())), "Read DirectWrite glyph face");
        ComPtr<IDWriteFontFaceReference> reference;
        check(advanced->GetFontFaceReference(&reference), "Read DirectWrite face reference");
        const auto found = std::ranges::find_if(faces, [&](const auto& entry) { return entry->Equals(reference.Get()); });
        if (found != faces.end()) return static_cast<std::size_t>(found - faces.begin());
        faces.push_back(std::move(reference));
        return faces.size() - 1;
    }

    void resetStorageForEviction() noexcept {
        pixels.clear();
        entries.clear();
        faces.clear();
        page = row_height = 0;
        x = y = 1;
        has_solid_pixel = false;
        ++revision;
    }

    static constexpr std::uint32_t solid_tile_edge = 16;

    void ensureSolidWhitePixel() {
        if (has_solid_pixel) return;
        std::array<std::uint8_t, solid_tile_edge * solid_tile_edge> opaque{};
        opaque.fill(255);
        const RECT r{0, 0, static_cast<LONG>(solid_tile_edge), static_cast<LONG>(solid_tile_edge)};
        const auto e = store(r, opaque);
        solid_x = e.x;
        solid_y = e.y;
        has_solid_pixel = true;
    }

    Entry store(const RECT& bounds, std::span<const std::uint8_t> coverage) {
        const auto width = static_cast<std::uint32_t>(bounds.right - bounds.left);
        const auto height = static_cast<std::uint32_t>(bounds.bottom - bounds.top);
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
        if (next_page >= page_limit) {
            // Atlas 메모리 예산 상한 도달 시 예외/크래시 대신 캐시 리셋 후 안전 복구.
            resetStorageForEviction();
            next_page = 0;
            next_x = next_y = 1;
            next_row_height = 0;
        }
        const auto pixel_count = std::size_t(next_page + 1) * page_edge * page_edge;
        if (pixels.size() < pixel_count) pixels.resize(pixel_count, {0, 0, 0, 0});
        const auto atlas_y = next_page * page_edge + next_y;
        for (std::uint32_t row = 0; row < height; ++row)
            for (std::uint32_t col = 0; col < width; ++col)
                pixels[std::size_t(atlas_y + row) * page_edge + next_x + col] =
                    {255, 255, 255, coverage[std::size_t(row) * width + col]};
        x = next_x + width + 1;
        y = next_y;
        row_height = std::max(next_row_height, height);
        page = next_page;
        ++revision;
        return {static_cast<int>(bounds.left), static_cast<int>(bounds.top), next_x, atlas_y, width, height};
    }

    Entry rasterize(IDWriteFontFace* face, const GlyphKey& key) {
        RECT bounds{};
        ComPtr<IDWriteGlyphRunAnalysis> analysis;
        const bool use_aliased = (key.smoothing == core::FontSmoothing::aliased);
        const DWRITE_TEXTURE_TYPE texture_type = use_aliased
            ? DWRITE_TEXTURE_ALIASED_1x1
            : DWRITE_TEXTURE_CLEARTYPE_3x1;
        const DWRITE_RENDERING_MODE render_mode = use_aliased
            ? DWRITE_RENDERING_MODE_ALIASED
            : DWRITE_RENDERING_MODE_NATURAL_SYMMETRIC;

        if (key.glyph == 0) {
            const auto width = static_cast<LONG>(std::max(3L, std::lround(key.em * 0.5)));
            const auto height = static_cast<LONG>(std::max(3L, std::lround(key.em * 0.75)));
            bounds = {0, -height, width, 0};
        } else {
            const DWRITE_GLYPH_RUN glyph{face, key.em, 1, &key.glyph, nullptr, nullptr, FALSE, 0};
            check(static_cast<IDWriteFactory&>(*factory.Get()).CreateGlyphRunAnalysis(
                      &glyph, 1.0f, nullptr, render_mode, key.measuring, 0, 0, &analysis),
                  "Create DirectWrite glyph analysis");
            check(analysis->GetAlphaTextureBounds(texture_type, &bounds), "Read DirectWrite glyph bounds");
        }
        const auto width = std::int64_t(bounds.right) - bounds.left;
        const auto height = std::int64_t(bounds.bottom) - bounds.top;
        if (width <= 0 || height <= 0) return {};
        if (width > page_edge - 2 || height > page_edge - 2)
            throw TextFailure{{ErrorCode::limit_exceeded, "Glyph bitmap exceeds one atlas page"}};

        std::vector<std::uint8_t> coverage(static_cast<std::size_t>(width * height));
        if (analysis) {
            if (use_aliased) {
                check(analysis->CreateAlphaTexture(
                          DWRITE_TEXTURE_ALIASED_1x1, &bounds, coverage.data(), static_cast<UINT32>(coverage.size())),
                      "Rasterize DirectWrite aliased glyph");
            } else {
                // DirectWrite 3x1 서브픽셀 안티앨리어싱을 고품질 8비트 Grayscale coverage로 합성한다.
                // 투명 배경 및 임의 GPU 타깃에서도 색상 번짐(fringing) 없이 선명한 256단계 안티앨리어싱을 제공한다.
                std::vector<std::uint8_t> rgb3(static_cast<std::size_t>(width * height * 3));
                check(analysis->CreateAlphaTexture(
                          DWRITE_TEXTURE_CLEARTYPE_3x1, &bounds, rgb3.data(), static_cast<UINT32>(rgb3.size())),
                      "Rasterize DirectWrite antialiased glyph");
                for (std::size_t i = 0; i < coverage.size(); ++i) {
                    const std::uint32_t r = rgb3[i * 3 + 0];
                    const std::uint32_t g = rgb3[i * 3 + 1];
                    const std::uint32_t b = rgb3[i * 3 + 2];
                    coverage[i] = static_cast<std::uint8_t>((r + g + b + 1u) / 3u);
                }
            }
            if (std::ranges::none_of(coverage, [](auto alpha) { return alpha != 0; })) return {};
        } else {
            for (std::int64_t row = 0; row < height; ++row)
                for (std::int64_t col = 0; col < width; ++col)
                    if (row == 0 || col == 0 || row == height - 1 || col == width - 1)
                        coverage[static_cast<std::size_t>(row * width + col)] = 255;
        }
        return store(bounds, coverage);
    }

    bool systemFamilyExists(const std::wstring& family_name) {
        if (const auto it = family_exists_cache.find(family_name); it != family_exists_cache.end()) {
            return it->second;
        }
        if (!system_collection) {
            check(static_cast<IDWriteFactory&>(*factory.Get()).GetSystemFontCollection(&system_collection),
                  "Read system font collection");
        }
        UINT32 idx{};
        BOOL exists{};
        check(system_collection->FindFamilyName(family_name.c_str(), &idx, &exists),
              "Find DirectWrite system font family");
        const bool ok = (exists != FALSE);
        family_exists_cache.emplace(family_name, ok);
        return ok;
    }

    std::wstring resolveFamilyName(const core::DrawText& text, const std::wstring& registered_fallback) {
        if (!text.style.font_family.empty()) {
            auto w = utf16(text.style.font_family);
            if (systemFamilyExists(w)) return w;
        }
        for (const auto& fb : text.style.fallback_families) {
            if (fb.empty()) continue;
            auto w = utf16(fb);
            if (systemFamilyExists(w)) return w;
        }
        return registered_fallback;
    }

    void appendRun(std::vector<GlyphQuad>& result, const DWRITE_GLYPH_RUN& run,
                   DWRITE_MEASURING_MODE mode, D2D1_POINT_2F baseline, core::RenderColor color,
                   core::FontSmoothing smoothing) {
        if (run.glyphCount == 0 || color.alpha == 0) return;
        if (run.isSideways) throw TextFailure{{ErrorCode::unsupported_command, "Vertical glyph layout is unsupported"}};
        const auto face = faceIndex(*run.fontFace);
        std::vector<D2D1_POINT_2F> origins(run.glyphCount);
        check(factory->ComputeGlyphOrigins(&run, mode, baseline, nullptr, origins.data()), "Position DirectWrite glyphs");
        for (UINT32 index = 0; index < run.glyphCount; ++index) {
            const auto glyph = run.glyphIndices[index];
            const GlyphKey key{face, run.fontEmSize, glyph, mode, smoothing};
            auto [cached, inserted] = entries.try_emplace(key);
            if (inserted) {
                try {
                    cached->second = rasterize(run.fontFace, key);
                    ++statistics.rasterizations;
                } catch (...) {
                    entries.erase(cached);
                    throw;
                }
            } else {
                ++statistics.cache_hits;
            }
            if (glyph == 0) ++statistics.missing_glyphs;
            const auto& entry = cached->second;
            if (entry.width == 0) continue;
            const auto left = static_cast<int>(std::lround(physical(origins[index].x, 1))) + entry.bearing_x;
            const auto top = static_cast<int>(std::lround(physical(origins[index].y, 1))) + entry.bearing_y;
            result.push_back({left, top, entry.x, entry.y, entry.width, entry.height, color});
        }
    }

    ComPtr<IDWriteFactory4> factory;
    ComPtr<IDWriteFontCollection> system_collection;
    std::unordered_map<std::wstring, bool> family_exists_cache;
    std::map<core::FontId, std::wstring> names;
    std::vector<ComPtr<IDWriteFontFaceReference>> faces;
    std::map<GlyphKey, Entry> entries;
    std::vector<core::RenderColor> pixels;
    std::uint32_t x = 1, y = 1, row_height{}, page{};
    bool has_solid_pixel{false};
    std::uint32_t solid_x{}, solid_y{};
    std::uint64_t revision{};
    GlyphAtlasStatistics statistics;
};

struct GlyphAtlas::Impl::LayoutRenderer final : IDWriteTextRenderer {
    LayoutRenderer(Impl& atlas, core::RenderColor color, core::FontSmoothing smoothing)
        : atlas(atlas), color(color), smoothing(smoothing) {}

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** object) noexcept override {
        if (!object) return E_POINTER;
        *object = nullptr;
        if (iid != __uuidof(IUnknown) && iid != __uuidof(IDWritePixelSnapping) && iid != __uuidof(IDWriteTextRenderer))
            return E_NOINTERFACE;
        *object = static_cast<IDWriteTextRenderer*>(this);
        AddRef();
        return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() noexcept override { return ++references; }
    ULONG STDMETHODCALLTYPE Release() noexcept override { return --references; }
    HRESULT STDMETHODCALLTYPE IsPixelSnappingDisabled(void*, BOOL* out) noexcept override { *out = FALSE; return S_OK; }
    HRESULT STDMETHODCALLTYPE GetCurrentTransform(void*, DWRITE_MATRIX* out) noexcept override {
        *out = {1, 0, 0, 1, 0, 0};
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetPixelsPerDip(void*, FLOAT* out) noexcept override { *out = 1; return S_OK; }

    HRESULT STDMETHODCALLTYPE DrawGlyphRun(void*, FLOAT x, FLOAT y, DWRITE_MEASURING_MODE mode,
        const DWRITE_GLYPH_RUN* run, const DWRITE_GLYPH_RUN_DESCRIPTION* description, IUnknown*) noexcept override try {
        constexpr auto formats = DWRITE_GLYPH_IMAGE_FORMATS_TRUETYPE | DWRITE_GLYPH_IMAGE_FORMATS_CFF |
                                 DWRITE_GLYPH_IMAGE_FORMATS_COLR;
        ComPtr<IDWriteColorGlyphRunEnumerator1> layers;
        const auto status = atlas.factory->TranslateColorGlyphRun({x, y}, run, description, formats, mode, nullptr, 0, &layers);
        if (status == DWRITE_E_NOCOLOR) {
            atlas.appendRun(quads, *run, mode, {x, y}, color, smoothing);
            return S_OK;
        }
        check(status, "Translate DirectWrite color glyph");
        BOOL more{};
        check(layers->MoveNext(&more), "Advance DirectWrite color glyph layers");
        while (more) {
            const DWRITE_COLOR_GLYPH_RUN1* layer{};
            check(layers->GetCurrentRun(&layer), "Read DirectWrite color glyph layer");
            auto tint = color;
            if (layer->paletteIndex != 0xffff) {
                const auto byte = [](float value) { return static_cast<std::uint8_t>(std::lround(value * 255)); };
                tint = {byte(layer->runColor.r), byte(layer->runColor.g), byte(layer->runColor.b),
                        static_cast<std::uint8_t>(std::lround(layer->runColor.a * color.alpha))};
                ++atlas.statistics.color_layers;
            }
            atlas.appendRun(quads, layer->glyphRun, mode, {layer->baselineOriginX, layer->baselineOriginY}, tint, smoothing);
            check(layers->MoveNext(&more), "Advance DirectWrite color glyph layers");
        }
        return S_OK;
    } catch (...) {
        error = std::current_exception();
        return E_FAIL;
    }

    void emitSolidRect(int left, int top, std::uint32_t w, std::uint32_t h) {
        atlas.ensureSolidWhitePixel();
        for (std::uint32_t dy = 0; dy < h; dy += Impl::solid_tile_edge) {
            const std::uint32_t ch = std::min(Impl::solid_tile_edge, h - dy);
            for (std::uint32_t dx = 0; dx < w; dx += Impl::solid_tile_edge) {
                const std::uint32_t cw = std::min(Impl::solid_tile_edge, w - dx);
                quads.push_back({left + static_cast<int>(dx), top + static_cast<int>(dy),
                                 atlas.solid_x, atlas.solid_y, cw, ch, color});
            }
        }
    }

    HRESULT STDMETHODCALLTYPE DrawUnderline(void*, FLOAT x, FLOAT y, const DWRITE_UNDERLINE* u, IUnknown*) noexcept override try {
        if (!u || u->width <= 0.0f) return S_OK;
        const int left = static_cast<int>(std::lround(x));
        const int top = static_cast<int>(std::lround(y + u->offset));
        const auto w = static_cast<std::uint32_t>(std::max(1.0f, std::round(u->width)));
        const auto h = static_cast<std::uint32_t>(std::max(1.0f, std::round(u->thickness)));
        emitSolidRect(left, top, w, h);
        return S_OK;
    } catch (...) {
        error = std::current_exception();
        return E_FAIL;
    }

    HRESULT STDMETHODCALLTYPE DrawStrikethrough(void*, FLOAT x, FLOAT y, const DWRITE_STRIKETHROUGH* s, IUnknown*) noexcept override try {
        if (!s || s->width <= 0.0f) return S_OK;
        const int left = static_cast<int>(std::lround(x));
        const int top = static_cast<int>(std::lround(y + s->offset));
        const auto w = static_cast<std::uint32_t>(std::max(1.0f, std::round(s->width)));
        const auto h = static_cast<std::uint32_t>(std::max(1.0f, std::round(s->thickness)));
        emitSolidRect(left, top, w, h);
        return S_OK;
    } catch (...) {
        error = std::current_exception();
        return E_FAIL;
    }

    HRESULT STDMETHODCALLTYPE DrawInlineObject(void*, FLOAT, FLOAT, IDWriteInlineObject*, BOOL, BOOL, IUnknown*) noexcept override { return E_NOTIMPL; }

    Impl& atlas;
    core::RenderColor color;
    core::FontSmoothing smoothing;
    ULONG references = 1;
    std::vector<GlyphQuad> quads;
    std::exception_ptr error;
};

Result<std::unique_ptr<GlyphAtlas>> GlyphAtlas::create() {
    try {
        auto impl = std::make_unique<Impl>();
        const auto status = DWriteCreateFactory(DWRITE_FACTORY_TYPE_ISOLATED, __uuidof(IDWriteFactory4),
            reinterpret_cast<IUnknown**>(impl->factory.GetAddressOf()));
        if (status == E_NOINTERFACE) return std::unexpected(unavailable());
        check(status, "Create DirectWrite glyph factory");
        return std::unique_ptr<GlyphAtlas>(new GlyphAtlas(std::move(impl)));
    } catch (TextFailure& failure) {
        return std::unexpected(std::move(failure.error));
    }
}

Result<void> GlyphAtlas::registerFont(core::FontId id, std::string_view family) {
    try {
        auto name = utf16(family);
        if (const auto current = impl_->names.find(id); current != impl_->names.end()) {
            if (current->second == name) return {};
            return std::unexpected(Error{ErrorCode::invalid_state, "Font ID already names a different family"});
        }
        if (!impl_->systemFamilyExists(name)) {
            return std::unexpected(Error{ErrorCode::invalid_argument, "System font family was not found"});
        }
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
        const auto wide = utf16(text.utf8);
        const auto size = physical(text.em_size, dpi_scale);
        const auto width = physical(text.bounds.width, dpi_scale), height = physical(text.bounds.height, dpi_scale);
        const auto x = physical(text.bounds.x, dpi_scale), y = physical(text.bounds.y, dpi_scale);
        if (size <= 0) return std::unexpected(Error{ErrorCode::limit_exceeded, "Scaled font size is below rasterizer precision"});

        const std::wstring family = impl_->resolveFamilyName(text, found->second);
        const auto weight = toDWriteWeight(text.style.weight);
        const auto style = toDWriteStyle(text.style.style);
        const auto stretch = toDWriteStretch(text.style.stretch);

        ComPtr<IDWriteTextFormat> format;
        check(impl_->factory->CreateTextFormat(
                  family.c_str(), nullptr, weight, style, stretch, size, L"en-US", &format),
              "Create DirectWrite text format");
        check(format->SetWordWrapping(toDWriteWrapping(text.style.wrapping)), "Set DirectWrite text wrapping");
        check(format->SetTextAlignment(toDWriteTextAlignment(text.style.alignment)), "Set DirectWrite text alignment");
        check(format->SetParagraphAlignment(toDWriteParagraphAlignment(text.style.vertical_alignment)),
              "Set DirectWrite paragraph alignment");

        if (text.style.direction == core::TextDirectionMode::rtl) {
            check(format->SetReadingDirection(DWRITE_READING_DIRECTION_RIGHT_TO_LEFT), "Set DirectWrite RTL direction");
        } else if (text.style.direction == core::TextDirectionMode::ltr) {
            check(format->SetReadingDirection(DWRITE_READING_DIRECTION_LEFT_TO_RIGHT), "Set DirectWrite LTR direction");
        }

        if (text.style.line_height > 0.0) {
            const float lh_px = (text.style.line_height <= 4.0)
                ? static_cast<float>(size * text.style.line_height)
                : physical(text.style.line_height, dpi_scale);
            check(format->SetLineSpacing(DWRITE_LINE_SPACING_METHOD_UNIFORM, lh_px, lh_px * 0.8f),
                  "Set DirectWrite line spacing");
        }

        if (text.style.trimming == core::TextTrimming::character_ellipsis ||
            text.style.trimming == core::TextTrimming::word_ellipsis) {
            ComPtr<IDWriteInlineObject> ellipsis;
            check(impl_->factory->CreateEllipsisTrimmingSign(format.Get(), &ellipsis), "Create ellipsis trimming sign");
            DWRITE_TRIMMING trim{};
            trim.granularity = (text.style.trimming == core::TextTrimming::word_ellipsis)
                ? DWRITE_TRIMMING_GRANULARITY_WORD
                : DWRITE_TRIMMING_GRANULARITY_CHARACTER;
            check(format->SetTrimming(&trim, ellipsis.Get()), "Set DirectWrite trimming");
        }

        ComPtr<IDWriteTextLayout> layout;
        check(impl_->factory->CreateTextLayout(wide.data(), static_cast<UINT32>(wide.size()), format.Get(), width, height, &layout),
              "Shape DirectWrite text layout");

        const DWRITE_TEXT_RANGE full_range{0, static_cast<UINT32>(wide.size())};
        if (full_range.length > 0) {
            // Letter spacing (IDWriteTextLayout1)
            if (text.style.letter_spacing != 0.0) {
                ComPtr<IDWriteTextLayout1> layout1;
                if (SUCCEEDED(layout.As(&layout1))) {
                    const float spacing_px = physical(text.style.letter_spacing, dpi_scale);
                    (void)layout1->SetCharacterSpacing(0.0f, spacing_px, 0.0f, full_range);
                }
            }

            // Text Decoration (Underline / Strikethrough)
            const auto dec = static_cast<std::uint8_t>(text.style.decoration);
            if (dec & static_cast<std::uint8_t>(core::TextDecoration::underline)) {
                check(layout->SetUnderline(TRUE, full_range), "Set DirectWrite underline");
            }
            if (dec & static_cast<std::uint8_t>(core::TextDecoration::strikethrough)) {
                check(layout->SetStrikethrough(TRUE, full_range), "Set DirectWrite strikethrough");
            }

            // OpenType Features (TabularNumbers 'tnum' + 사용자 지정 기능)
            if (text.style.tabular_numbers || !text.style.features.empty()) {
                ComPtr<IDWriteTypography> typo;
                check(impl_->factory->CreateTypography(&typo), "Create DirectWrite typography");
                if (text.style.tabular_numbers) {
                    check(typo->AddFontFeature({DWRITE_FONT_FEATURE_TAG_TABULAR_FIGURES, 1}), "Add tnum feature");
                }
                for (const auto& feat : text.style.features) {
                    check(typo->AddFontFeature({makeDWriteFeatureTag(feat.tag), feat.value}), "Add OpenType feature");
                }
                check(layout->SetTypography(typo.Get(), full_range), "Apply DirectWrite typography");
            }
        }

        Impl::LayoutRenderer renderer(*impl_, text.color, text.style.smoothing);
        const auto status = layout->Draw(nullptr, &renderer, x, y);
        if (renderer.error) std::rethrow_exception(renderer.error);
        check(status, "Render DirectWrite text layout");
        return std::move(renderer.quads);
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
    std::vector<ComPtr<IDWriteFontFaceReference>>().swap(impl_->faces);
    impl_->page = impl_->row_height = 0;
    impl_->x = impl_->y = 1;
    impl_->has_solid_pixel = false;
    impl_->revision = 0;
}

#else
struct GlyphAtlas::Impl {};
Result<std::unique_ptr<GlyphAtlas>> GlyphAtlas::create() { return std::unexpected(unavailable()); }
Result<void> GlyphAtlas::registerFont(core::FontId, std::string_view) { return std::unexpected(unavailable()); }
Result<std::vector<GlyphQuad>> GlyphAtlas::layout(const core::DrawText&, double) { return std::unexpected(unavailable()); }
TextureView GlyphAtlas::texture() const noexcept { return {}; }
std::uint64_t GlyphAtlas::revision() const noexcept { return 0; }
GlyphAtlasStatistics GlyphAtlas::statistics() const noexcept { return {}; }
void GlyphAtlas::reset() noexcept {}
#endif

GlyphAtlas::GlyphAtlas(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}
GlyphAtlas::~GlyphAtlas() = default;
} // namespace graphics_ui::sdk::detail

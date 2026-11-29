#include <graphics-ui/sdk/renderer.hpp>
#include <pango/pangoft2.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <set>
#include <stdexcept>
#include <string_view>
#include <type_traits>
#include <utility>

namespace {
namespace core = graphics_ui::core;
namespace sdk = graphics_ui::sdk;
using Color = core::RenderColor;
constexpr Color clear{0, 0, 0, 0}, white{255, 255, 255, 255};
constexpr sdk::OffscreenTarget extent{320, 96, sdk::Format::rgba8_unorm, clear};
std::uint64_t checks{}, compared{}, exact{}, overlap_pixels{}, overlap_mask_differences{};
unsigned max_delta{};

void check(bool condition, const char* message) {
    ++checks;
    if (!condition) throw std::runtime_error(message);
}
template<class T> T must(sdk::Result<T> result) {
    if (!result) throw std::runtime_error(result.error().message);
    if constexpr (!std::is_void_v<T>) return std::move(*result);
}
template<class T> bool rejected(const sdk::Result<T>& result, sdk::ErrorCode code) { return !result && result.error().code == code; }

struct Unref { template<class T> void operator()(T* object) const noexcept { if (object) g_object_unref(object); } };
template<class T> using Object = std::unique_ptr<T, Unref>;
using Description = std::unique_ptr<PangoFontDescription, decltype(&pango_font_description_free)>;
using Iter = std::unique_ptr<PangoLayoutIter, decltype(&pango_layout_iter_free)>;

struct ReferenceImage {
    std::vector<Color> pixels;
    std::set<std::string> faces;
    std::size_t glyphs{}, rtl_runs{}, unknown{}, ink{}, overlaps{}, overlap_differences{};
};

// This reference obtains a whole-layout CPU bitmap and independent full-target
// glyph rasters directly from PangoFT2, without GraphicsUI's cache/atlas/placement.
// Pango's aggregate mask differs from UI source-over only on overlap pixels.
class Reference {
public:
    Reference() : map(pango_ft2_font_map_new()) {
        check(bool(map), "Reference Pango font map unavailable");
        pango_ft2_font_map_set_resolution(PANGO_FT2_FONT_MAP(map.get()), 96., 96.);
        context.reset(pango_font_map_create_context(map.get()));
        check(bool(context), "Reference Pango context unavailable");
        pango_context_set_round_glyph_positions(context.get(), TRUE);
    }
    ReferenceImage draw(const core::DrawText& text, double dpi = 1.) {
        Description desc{pango_font_description_new(), &pango_font_description_free};
        pango_font_description_set_family(desc.get(), "DejaVu Sans");
        pango_font_description_set_absolute_size(desc.get(), std::lround(text.em_size * dpi * PANGO_SCALE));
        Object<PangoLayout> layout{pango_layout_new(context.get())};
        pango_layout_set_font_description(layout.get(), desc.get());
        pango_layout_set_width(layout.get(), -1);
        pango_layout_set_text(layout.get(), text.utf8.data(), static_cast<int>(text.utf8.size()));
        ReferenceImage result;
        result.unknown = static_cast<std::size_t>(pango_layout_get_unknown_glyphs_count(layout.get()));
        const auto origin_x = static_cast<int>(std::lround(text.bounds.x * dpi * PANGO_SCALE));
        const auto origin_y = static_cast<int>(std::lround(text.bounds.y * dpi * PANGO_SCALE));
        const auto count = std::size_t(extent.width) * extent.height;
        std::vector<std::uint8_t> mask(count), single_mask(count);
        std::vector<double> accumulated(count), raw_accumulated(count);
        std::vector<std::uint32_t> contributions(count);
        FT_Bitmap bitmap{};
        bitmap.rows = extent.height; bitmap.width = extent.width; bitmap.pitch = static_cast<int>(extent.width);
        bitmap.buffer = mask.data(); bitmap.num_grays = 256; bitmap.pixel_mode = FT_PIXEL_MODE_GRAY;
        pango_ft2_render_layout_subpixel(&bitmap, layout.get(), origin_x, origin_y);
        bitmap.buffer = single_mask.data();
        std::unique_ptr<PangoGlyphString, decltype(&pango_glyph_string_free)> single(pango_glyph_string_new(), &pango_glyph_string_free);
        pango_glyph_string_set_size(single.get(), 1);
        single->log_clusters[0] = 0;
        Iter iter{pango_layout_get_iter(layout.get()), &pango_layout_iter_free};
        do {
            if (const auto* run = pango_layout_iter_get_run_readonly(iter.get())) {
                if (run->item->analysis.level & 1) ++result.rtl_runs;
                result.glyphs += static_cast<std::size_t>(run->glyphs->num_glyphs);
                Description font{pango_font_describe(run->item->analysis.font), &pango_font_description_free};
                if (const auto* family = pango_font_description_get_family(font.get())) result.faces.emplace(family);
                // Let Pango rasterize each original glyph (including offsets)
                // in its actual visual run position directly into the full image.
                PangoRectangle logical{};
                pango_layout_iter_get_run_extents(iter.get(), nullptr, &logical);
                int pen = origin_x + logical.x;
                const auto baseline = origin_y + pango_layout_iter_get_run_baseline(iter.get());
                for (int i = 0; i < run->glyphs->num_glyphs; ++i) {
                    const auto info = run->glyphs->glyphs[i];
                    single->glyphs[0] = info;
                    std::ranges::fill(single_mask, 0);
                    pango_ft2_render_transformed(&bitmap, nullptr, run->item->analysis.font, single.get(), pen, baseline);
                    pen += info.geometry.width;
                    for (std::size_t index = 0; index < count; ++index) {
                        if (!single_mask[index]) continue;
                        ++contributions[index];
                        const auto raw = double(single_mask[index]) / 255.;
                        const auto alpha = raw * (double(text.color.alpha) / 255.);
                        raw_accumulated[index] = raw + raw_accumulated[index] * (1. - raw);
                        accumulated[index] = alpha + accumulated[index] * (1. - alpha);
                    }
                }
            }
        } while (pango_layout_iter_next_run(iter.get()));
        result.pixels.resize(count, clear);
        for (std::uint32_t y = 0; y < extent.height; ++y) for (std::uint32_t x = 0; x < extent.width; ++x) {
            const auto index = std::size_t(y) * extent.width + x;
            const auto raw_coverage = std::lround(raw_accumulated[index] * 255.);
            if (contributions[index] <= 1) {
                check(raw_coverage == mask[index], "Independent per-glyph position differs from whole-layout mask");
            } else {
                ++result.overlaps;
                if (raw_coverage != mask[index]) ++result.overlap_differences;
            }
            // The UI clips every DrawText to its half-open physical bounds,
            // including typographic overhang outside the logical text area.
            const auto center_x = (double(x) + 0.5) / dpi, center_y = (double(y) + 0.5) / dpi;
            if (center_x < text.bounds.x || center_x >= text.bounds.x + text.bounds.width ||
                center_y < text.bounds.y || center_y >= text.bounds.y + text.bounds.height) continue;
            if (accumulated[index] > 0.) {
                result.pixels[index] = {text.color.red, text.color.green, text.color.blue,
                    static_cast<std::uint8_t>(std::lround(accumulated[index] * 255.))};
                ++result.ink;
            }
        }
        overlap_pixels += result.overlaps;
        overlap_mask_differences += result.overlap_differences;
        return result;
    }
private:
    Object<PangoFontMap> map;
    Object<PangoContext> context;
};

struct Scene {
    core::LayoutFrame frame;
    core::ComponentHandle root;
    Scene() {
        auto tree = core::ComponentTree::create().value();
        check(tree->commit(std::array{core::ComponentSpec{std::nullopt, 1, 0}}) == 1, "Mount glyph fixture");
        const auto snapshot = tree->snapshot().value();
        root = snapshot.components.front().handle;
        core::LayoutStyle style;
        style.preferred_width = extent.width; style.preferred_height = extent.height;
        frame = core::arrangeLayout(core::measureLayout(snapshot, std::array{core::LayoutNode{root, style, {}}}).value()).value();
    }
    core::DisplayList list(const core::DrawText& text) const {
        const std::array<core::DrawCommand, 1> draws{text};
        return core::buildDisplayList(frame, std::array{core::RenderNode{root, false, draws}}).value();
    }
};

sdk::OffscreenImage render(sdk::Renderer& renderer, const Scene& scene, const core::DrawText& text, double dpi = 1.) {
    auto image = std::get<sdk::OffscreenImage>(must(renderer.render(scene.list(text), extent, {dpi, {}})));
    check(image.validation_errors == 0 && image.width == extent.width && image.height == extent.height, "Vulkan glyph image or validation failed");
    return image;
}

void compare(const sdk::OffscreenImage& image, const ReferenceImage& reference, std::string_view name) {
    check(image.pixels.size() == reference.pixels.size(), "Glyph image extent mismatch");
    check(reference.ink > 0, "Independent reference has no glyph coverage");
    for (std::size_t i = 0; i < image.pixels.size(); ++i) {
        const auto actual = image.pixels[i], expected = reference.pixels[i];
        const auto delta = unsigned(std::max({std::abs(int(actual.red) - expected.red), std::abs(int(actual.green) - expected.green),
               std::abs(int(actual.blue) - expected.blue), std::abs(int(actual.alpha) - expected.alpha)}));
        max_delta = std::max(max_delta, delta);
        if (delta > 1) std::cerr << name << " pixel " << i % extent.width << ',' << i / extent.width << " expected "
            << int(expected.red) << ',' << int(expected.green) << ',' << int(expected.blue) << ',' << int(expected.alpha)
            << " actual " << int(actual.red) << ',' << int(actual.green) << ',' << int(actual.blue) << ',' << int(actual.alpha) << '\n';
        check(delta <= 1, "Linux glyph pixel differs from whole-layout CPU reference");
        ++compared; if (!delta) ++exact;
    }
}

void run(sdk::AdapterClass kind) {
    const auto adapters = must(sdk::enumerateAdapters(sdk::Backend::vulkan));
    const auto selected = std::ranges::find(adapters, kind, &sdk::AdapterInfo::kind);
    check(selected != adapters.end(), "Requested Vulkan adapter class unavailable");
    sdk::Options options;
    options.backend = sdk::Backend::vulkan;
    options.adapter_class = kind; options.exact_adapter = selected->id; options.validation = true;
    auto renderer = must(sdk::Renderer::create(options));
    check(renderer->selection().route == sdk::Route::vulkan && renderer->selection().adapter->id == selected->id &&
        renderer->selection().capabilities.display_list_text, "Linux glyph capability or exact Vulkan route missing");
    const Scene scene;
    Reference reference;
    const core::DrawText unregistered{{4, 4, 280, 80}, 1, 23, "office", white};
    check(rejected(renderer->render(scene.list(unregistered), extent), sdk::ErrorCode::unsupported_command), "Unregistered glyph ID accepted");
    check(rejected(renderer->registerFont(1, "GraphicsUI-missing-family-97f2"), sdk::ErrorCode::invalid_argument), "Unknown system font family accepted");
    check(rejected(renderer->registerFont(1, std::string(1, char(0xff))), sdk::ErrorCode::invalid_argument), "Malformed font family accepted");
    must(renderer->registerFont(1, "DejaVu Sans"));
    must(renderer->registerFont(1, "DejaVu Sans"));
    check(rejected(renderer->registerFont(1, "DejaVu Serif"), sdk::ErrorCode::invalid_state), "Font ID was rebound");

    auto first = reference.draw(unregistered);
    check(first.glyphs < unregistered.utf8.size() && first.unknown == 0, "Reference Latin ligature not shaped");
    compare(render(*renderer, scene, unregistered), first, "Latin ligature");
    const auto cold = must(renderer->glyphAtlasStatistics());
    check(cold.pages > 0 && cold.cached_glyphs > 0 && cold.rasterizations > 0 && cold.texture_uploads == 1, "Cold atlas was not uploaded");
    auto moved = unregistered; moved.bounds.x += 9;
    compare(render(*renderer, scene, moved), reference.draw(moved), "moved cached glyph");
    const auto warm = must(renderer->glyphAtlasStatistics());
    check(warm.rasterizations == cold.rasterizations && warm.cache_hits > cold.cache_hits && warm.texture_uploads == cold.texture_uploads,
        "Known glyphs rasterized or uploaded again");

    const std::array cases{
        core::DrawText{{4, 4, 280, 80}, 1, 23, "Á é", {220, 149, 61, 255}},
        core::DrawText{{4, 4, 280, 80}, 1, 23, "Hello 한글", white},
        core::DrawText{{4, 4, 280, 80}, 1, 23, "abc العربية 123", white},
        core::DrawText{{4, 4, 280, 80}, 1, 20, "first\n둘째", white}};
    const std::array names{"combining", "CJK fallback", "mixed bidi", "explicit newline"};
    std::size_t fallback_faces{}, rtl_runs{};
    for (std::size_t i = 0; i < cases.size(); ++i) {
        const auto expected = reference.draw(cases[i]);
        check(expected.unknown == 0, "Reference selected missing glyphs in covered script");
        if (i == 1) { fallback_faces = expected.faces.size(); check(fallback_faces >= 2, "System CJK font fallback did not occur"); }
        if (i == 2) {
            rtl_runs = expected.rtl_runs;
            check(rtl_runs > 0 && expected.overlaps > 0 && expected.overlap_differences > 0,
                  "Reference did not exercise RTL overlap and source-over difference");
        }
        compare(render(*renderer, scene, cases[i]), expected, names[i]);
    }
    const core::DrawText scaled{{4.25, 5.5, 200, 56}, 1, 18.5, "office 한글", white};
    compare(render(*renderer, scene, scaled, 1.25), reference.draw(scaled, 1.25), "fractional DPI");
    const core::DrawText translucent{{6, 7, 280, 80}, 1, 23, "abc العربية", {220, 149, 61, 128}};
    compare(render(*renderer, scene, translucent), reference.draw(translucent), "translucent glyph source-over");
    const core::DrawText clipped{{8, 5, 32, 18}, 1, 25, "office", white};
    compare(render(*renderer, scene, clipped), reference.draw(clipped), "clipped glyph");
    const auto before_missing = must(renderer->glyphAtlasStatistics());
    const core::DrawText missing{{4, 4, 280, 80}, 1, 23, "\xf4\x8f\xbf\xbf", white};
    auto expected_missing = reference.draw(missing);
    check(expected_missing.unknown == 1, "Reference missing codepoint unexpectedly covered");
    compare(render(*renderer, scene, missing), expected_missing, "missing glyph");
    check(must(renderer->glyphAtlasStatistics()).missing_glyphs == before_missing.missing_glyphs + 1, "Missing glyph diagnostics lost");

    must(renderer->registerFont(2, "Noto Color Emoji"));
    const core::DrawText color{{4, 4, 280, 80}, 2, 23, "😀", white};
    check(rejected(renderer->render(scene.list(color), extent), sdk::ErrorCode::unsupported_command), "Coverage-only provider silently handled a color glyph");
    auto nul = unregistered; nul.utf8 = std::string("a\0b", 3);
    check(rejected(renderer->render(scene.list(nul), extent), sdk::ErrorCode::unsupported_command), "Embedded NUL was silently truncated");
    auto huge = unregistered; huge.em_size = 512; huge.utf8 = "W";
    check(rejected(renderer->render(scene.list(huge), extent), sdk::ErrorCode::limit_exceeded), "Oversize glyph bypassed atlas bounds");
    compare(render(*renderer, scene, moved), reference.draw(moved), "after rejected draw");
    const auto before_reset = must(renderer->glyphAtlasStatistics());
    must(renderer->resetGlyphAtlas());
    const auto reset = must(renderer->glyphAtlasStatistics());
    check(reset.cached_glyphs == 0 && reset.pages == 0 && reset.texture_uploads == before_reset.texture_uploads, "Atlas reset did not retire old cache");
    compare(render(*renderer, scene, unregistered), first, "after atlas reset");
    const auto rebuilt = must(renderer->glyphAtlasStatistics());
    check(rebuilt.pages > 0 && rebuilt.rasterizations > before_reset.rasterizations && rebuilt.texture_uploads == before_reset.texture_uploads + 1,
        "Font registrations or atlas rebuild lost on reset");
    std::cout << "glyph_fingerprint=" << renderer->selection().sdk_fingerprint << " checks=" << checks
        << " pixels=" << compared << " exact_pixels=" << exact << " max_delta=" << max_delta
        << " fallback_faces=" << fallback_faces << " rtl_runs=" << rtl_runs
        << " overlap_pixels=" << overlap_pixels << " overlap_mask_differences=" << overlap_mask_differences << " missing=pass color_rejected=pass cache=pass reset=pass validation=pass"
        << " pango=" << pango_version_string() << " adapter=" << std::quoted(selected->name) << " adapter_id=" << selected->id.value
        << " software=" << (kind == sdk::AdapterClass::software) << '\n';
}
} // namespace

int main(int argc, char* argv[]) {
    try {
        const auto mode = argc == 2 ? std::string_view(argv[1]) : std::string_view{};
        if (mode != "--vulkan-software" && mode != "--vulkan-hardware") throw std::runtime_error("Use --vulkan-software or --vulkan-hardware");
        run(mode == "--vulkan-software" ? sdk::AdapterClass::software : sdk::AdapterClass::hardware);
        return EXIT_SUCCESS;
    } catch (const std::exception& failure) {
        std::cerr << failure.what() << '\n';
        return EXIT_FAILURE;
    }
}

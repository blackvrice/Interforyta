#include <ft2build.h>
#include FT_FREETYPE_H

#include <charconv>
#include <cstdint>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string_view>

namespace {
void check(FT_Error error, const char* message) {
    if (error != 0) throw std::runtime_error(message);
}
}

int main(int argc, char** argv) {
    try {
        if (argc < 3) throw std::runtime_error("Usage: gui_freetype_probe font-file glyph-id...");
        FT_Library raw_library{};
        check(FT_Init_FreeType(&raw_library), "Initialize FreeType");
        const std::unique_ptr<FT_LibraryRec_, decltype(&FT_Done_FreeType)> library(raw_library, FT_Done_FreeType);
        FT_Face raw_face{};
        check(FT_New_Face(library.get(), argv[1], 0, &raw_face), "Open FreeType font");
        const std::unique_ptr<FT_FaceRec_, decltype(&FT_Done_Face)> face(raw_face, FT_Done_Face);
        check(FT_Set_Pixel_Sizes(face.get(), 0, 32), "Set FreeType size");

        std::uint64_t ink{}, rasterized{};
        for (auto index = 2; index < argc; ++index) {
            const std::string_view input(argv[index]);
            FT_UInt glyph{};
            const auto parsed = std::from_chars(input.data(), input.data() + input.size(), glyph);
            if (parsed.ec != std::errc{} || parsed.ptr != input.data() + input.size() ||
                glyph == 0 || glyph >= static_cast<unsigned long>(face->num_glyphs))
                throw std::runtime_error("Expected a valid shaped glyph ID");
            check(FT_Load_Glyph(face.get(), glyph, FT_LOAD_NO_BITMAP), "Load FreeType glyph");
            check(FT_Render_Glyph(face->glyph, FT_RENDER_MODE_NORMAL), "Rasterize FreeType glyph");
            const auto& bitmap = face->glyph->bitmap;
            if (bitmap.width == 0 || bitmap.rows == 0) continue;
            if (bitmap.pixel_mode != FT_PIXEL_MODE_GRAY || bitmap.pitch <= 0 ||
                static_cast<unsigned>(bitmap.pitch) < bitmap.width || !bitmap.buffer)
                throw std::runtime_error("Unexpected FreeType grayscale layout");
            ++rasterized;
            for (unsigned y = 0; y < bitmap.rows; ++y) {
                const auto* row = bitmap.buffer + std::size_t(y) * bitmap.pitch;
                for (unsigned x = 0; x < bitmap.width; ++x) ink += row[x] != 0;
            }
        }
        FT_Int major{}, minor{}, patch{};
        FT_Library_Version(library.get(), &major, &minor, &patch);
        std::cout << "{\"freetype\":\"" << major << '.' << minor << '.' << patch << "\",\"glyphs\":" << argc - 2
                  << ",\"rasterized\":" << rasterized << ",\"nonzero_gray_samples\":" << ink << "}\n";
        if (ink == 0) throw std::runtime_error("FreeType produced no visible grayscale coverage");
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}

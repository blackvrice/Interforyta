#include <pango/pangoft2.h>
#include <cstdio>
#include <cstring>
int main(int argc, char** argv) {
    const bool fini = argc == 2 && std::strcmp(argv[1], "--fontconfig-fini") == 0;
    auto* map = pango_ft2_font_map_new();
    auto* context = pango_font_map_create_context(map);
    auto* layout = pango_layout_new(context);
    auto* desc = pango_font_description_from_string("DejaVu Sans 18");
    pango_layout_set_font_description(layout, desc);
    pango_layout_set_text(layout, "office Á 한글", -1);
    PangoRectangle ink{}, logical{};
    pango_layout_get_pixel_extents(layout, &ink, &logical);
    std::printf("Pango-only extent: %d x %d, fini=%d\n", ink.width, ink.height, fini);
    pango_font_description_free(desc);
    g_object_unref(layout);
    g_object_unref(context);
    g_object_unref(map);
    if (fini) FcFini();
    return ink.width > 0 && ink.height > 0 ? 0 : 1;
}

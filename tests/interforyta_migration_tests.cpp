// Interforyta <-> GraphicsUI Migration & Compatibility Verification Test.
// Verifies that new <interforyta/...> headers and legacy <graphics-ui/...> headers
// coexist in the same translation unit without symbol/type conflicts, that
// namespace interforyta aliases graphics_ui with zero ABI divergence, and that
// C ABI v1 symbols and macros remain intact.

#include <interforyta/interforyta.hpp>
#include <graphics-ui/core/component_tree.hpp>
#include <graphics-ui/core/layout.hpp>
#include <graphics-ui/core/version.hpp>
#include <interforyta/c_api/interforyta_c.h>
#include <graphics-ui/c_api/graphics_ui_c.h>

#include <array>
#include <iostream>
#include <type_traits>

static_assert(std::is_same_v<interforyta::core::ComponentTree, graphics_ui::core::ComponentTree>,
              "interforyta::core::ComponentTree must be identical to graphics_ui::core::ComponentTree");
static_assert(std::is_same_v<interforyta::core::LayoutCache, graphics_ui::core::LayoutCache>,
              "interforyta::core::LayoutCache must be identical to graphics_ui::core::LayoutCache");
static_assert(std::is_same_v<interforyta::core::StateStore, graphics_ui::core::StateStore>,
              "interforyta::core::StateStore must be identical to graphics_ui::core::StateStore");
static_assert(INTERFORYTA_VERSION_MAJOR == GUI_VERSION_MAJOR &&
              INTERFORYTA_VERSION_MINOR == GUI_VERSION_MINOR &&
              INTERFORYTA_VERSION_PATCH == GUI_VERSION_PATCH,
              "Interforyta and legacy GUI version macros must agree");
static_assert(INTERFORYTA_ABI_VERSION == 1, "Interforyta v1.x ABI version must be 1");
static_assert(INTERFORYTA_C_ABI_VERSION == GUI_C_ABI_VERSION,
              "Interforyta C ABI version must match legacy GUI_C_ABI_VERSION");

int main() {
    auto tree_res = interforyta::core::ComponentTree::create();
    if (!tree_res) {
        std::cerr << "Failed to create ComponentTree via interforyta namespace\n";
        return 1;
    }

    // Pass ComponentTree created via interforyta::core to legacy graphics_ui::core reference.
    graphics_ui::core::ComponentTree& legacy_ref = **tree_res;
    const std::array<graphics_ui::core::ComponentSpec, 1> specs{
        graphics_ui::core::ComponentSpec{std::nullopt, 1, 1, true}
    };
    auto rev = legacy_ref.commit(specs);
    if (!rev || *rev != 1) {
        std::cerr << "Commit failed via legacy graphics_ui reference\n";
        return 2;
    }

    auto snap = (*tree_res)->snapshot();
    if (!snap || snap->components.size() != 1) {
        std::cerr << "Snapshot mismatch\n";
        return 3;
    }

    // Verify C ABI version query still works seamlessly.
    if (gui_c_abi_version() != INTERFORYTA_C_ABI_VERSION) {
        std::cerr << "C ABI version mismatch\n";
        return 4;
    }

    std::cout << "INTERFORYTA_MIGRATION_TEST_PASS version="
              << interforyta::core::version.major << "."
              << interforyta::core::version.minor << "."
              << interforyta::core::version.patch
              << " abi=" << interforyta::core::abi_version << "\n";
    return 0;
}

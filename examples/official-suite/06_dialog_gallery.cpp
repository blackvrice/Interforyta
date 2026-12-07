// 06. Native/Custom Dialog Gallery (Auto/Custom 모드, Capability, 테마 상속)
#include <graphics-ui/core/unified_dialog.hpp>
#include <iostream>

using namespace graphics_ui::core;

int main() {
    UnifiedDialogService svc(DialogCapabilities{}, nullptr);
    svc.syncThemeContext("fluent2.dark", 1);
    if (svc.inheritedThemeId() != "fluent2.dark") return 1;
    auto mode = svc.resolveMode(
        UnifiedDialogKind::open_file, DialogMode::auto_select, DialogFallbackPolicy::fallback_to_custom);
    if (!mode || *mode != DialogMode::custom_only) return 2;
    std::cout << "EX06_DIALOG_GALLERY_PASS theme=" << svc.inheritedThemeId() << " mode=custom_fallback\n";
    return 0;
}

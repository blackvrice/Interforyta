#include <graphics-ui/core/official_themes.hpp>
#include <graphics-ui/core/theme_designer.hpp>

#include <iostream>
#include <string>

namespace {

int g_failures = 0;

void expect(bool cond, const char* msg) {
    if (!cond) {
        std::cerr << "[FAIL] " << msg << "\n";
        ++g_failures;
    }
}

} // namespace

int main() {
    using namespace graphics_ui::core;

    auto mgr_res = ThemeManager::create();
    expect(static_cast<bool>(mgr_res), "ThemeManager created");
    if (!mgr_res) return 1;
    auto& mgr = **mgr_res;
    expect(static_cast<bool>(registerStage2OfficialThemes(mgr)), "Stage-2 themes registered");

    // 1) 기존 공식 테마(material3.dark) 복제해 사용자 정의 테마 편집 세션 시작.
    auto sess_res = ThemeDesignerSession::createFromClone(mgr, "material3.dark", "custom.my_ide.dark", "My IDE Dark");
    expect(static_cast<bool>(sess_res), "ThemeDesignerSession cloned from material3.dark");
    if (!sess_res) return 1;
    auto& sess = **sess_res;

    expect(sess.currentProfile().id == "custom.my_ide.dark", "Cloned ID applied");
    expect(sess.accessibilityPreview().meets_wcag_aa, "Initial cloned theme meets WCAG AA");

    // 2) 시각적 편집 + Undo/Redo 스택 검증.
    const RenderColor orig_bg = sess.currentProfile().colors.background;
    expect(static_cast<bool>(sess.setColorSlot(ThemeColorSlot::background, RenderColor{14, 18, 28, 255})),
           "Visual background edit succeeds");
    expect(sess.currentProfile().colors.background == RenderColor{14, 18, 28, 255}, "Background updated");
    expect(sess.canUndo() && !sess.canRedo(), "Undo available after edit");

    expect(static_cast<bool>(sess.undo()) && sess.currentProfile().colors.background == orig_bg,
           "Undo restores original background");
    expect(sess.canRedo() && static_cast<bool>(sess.redo()) &&
               sess.currentProfile().colors.background == RenderColor{14, 18, 28, 255},
           "Redo reapplies edited background");

    // 3) 양방향 GCSS 동기화: 시각적 편집 -> GCSS 내보내기 -> GCSS 수정 -> 시각적 모델 반영.
    const std::string exported = sess.exportTokensGcss();
    expect(exported.find("--color-background: #0E121C;") != std::string::npos,
           "Exported GCSS reflects visual background color");

    const std::string edited_gcss = R"(
:root {
  --color-background: #10141E;
  --color-surface: #1A2232;
  --color-primary: #38BDF8;
  --color-on-primary: #0F172A;
  --color-accent: #38BDF8;
  --color-text-primary: #F1F5F9;
  --color-border: #334155;
  --radius-medium: 10px;
  --font-body-size: 15pt;
  --material-kind: acrylic;
  --material-blur: 14;
  --material-tint-opacity: 0.70;
  --shape-style: translucent;
}
)";
    expect(static_cast<bool>(sess.applyTokensGcss(edited_gcss, mgr)), "Valid GCSS source applied");
    expect(sess.currentProfile().colors.background == RenderColor{16, 20, 30, 255} &&
               sess.currentProfile().surface_material.kind == MaterialKind::acrylic_inspired,
           "GCSS edit reflected in visual ThemeProfile");

    // 4) 잘못된 GCSS 입력 시 직전 정상 상태 및 리비전 100% 보존 (세션 손상 방지).
    const std::uint64_t rev_before = sess.revision();
    const ThemeProfile profile_before = sess.currentProfile();
    expect(!sess.applyTokensGcss(":root { --color-background: #BADHEX; }", mgr),
           "Invalid GCSS rejected cleanly");
    expect(sess.revision() == rev_before && sess.currentProfile() == profile_before,
           "Last known good ThemeProfile and revision preserved on invalid GCSS");

    // 5) Theme Package Builder & Binary AOT 내보내기 + 라운드트립 검증.
    auto pkg_res = sess.buildPackageBundle("1.0.0", "MIT", "MIT License - My IDE Dark");
    expect(static_cast<bool>(pkg_res), "buildPackageBundle succeeds");
    if (pkg_res) {
        auto reloaded = loadThemeFromPackageBundle(pkg_res.value(), mgr);
        expect(static_cast<bool>(reloaded) &&
                   reloaded.value().colors.background == sess.currentProfile().colors.background &&
                   reloaded.value().surface_material.kind == sess.currentProfile().surface_material.kind,
               "Exported package bundle roundtrips cleanly");
    }

    auto aot_res = sess.buildBinaryAot();
    expect(static_cast<bool>(aot_res), "buildBinaryAot succeeds");
    if (aot_res) {
        auto from_aot = loadThemeFromBinaryAot(aot_res.value());
        expect(static_cast<bool>(from_aot) && from_aot.value() == sess.currentProfile(),
               "Exported binary AOT matches ThemeDesignerSession profile exactly");
    }

    if (g_failures == 0) {
        std::cout << "core_theme_designer_contracts PASS (clone, visual edit, undo/redo, 2-way GCSS sync, error preservation, package+AOT export)\n";
        return 0;
    }
    std::cerr << "core_theme_designer_contracts FAILED (" << g_failures << " failures)\n";
    return 1;
}

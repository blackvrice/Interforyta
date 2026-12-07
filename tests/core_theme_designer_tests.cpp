#include <graphics-ui/core/official_themes.hpp>
#include <graphics-ui/core/resource_compiler.hpp>
#include <graphics-ui/core/theme_designer.hpp>
#include <graphics-ui/core/theme_resource_loader.hpp>

#include <filesystem>
#include <fstream>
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

    // 6) P31-02: ThemeDesignerGuiWorkspace(Theme Explorer/복제 마법사/Spacing/Controls/Template/DPI/A11y/실제 디스크 저장 및 재로드).
    {
        namespace fs = std::filesystem;
        (void)registerStage3OfficialThemes(mgr);
        (void)registerStage4OfficialThemes(mgr);
        const auto explorer = ThemeDesignerGuiWorkspace::listAvailableThemes(mgr);
        expect(explorer.size() >= 50u, "Theme Explorer lists all 50+ registered themes");

        ThemeDesignerGuiWorkspace gui_ws;
        expect(static_cast<bool>(gui_ws.cloneFromExplorer(mgr, "fluent2.dark", "custom.studio.dark", "Custom Studio Dark")),
               "Theme Explorer clone wizard created active session");
        auto* s = gui_ws.session();
        expect(s != nullptr, "Active ThemeDesignerSession available");
        if (s) {
            expect(static_cast<bool>(s->setColorSlot(ThemeColorSlot::accent, RenderColor{56, 189, 248, 255})),
                   "Edited accent color slot");
            ThemeSpacing sp = s->currentProfile().spacing;
            sp.unit = 6.0;
            sp.item_gap = 10.0;
            expect(static_cast<bool>(s->setSpacing(sp)), "Edited spacing tokens");
            expect(static_cast<bool>(s->setControlsGcss("Button { background: theme(primary); color: theme(on_primary); }\nButton:hover { background: theme(accent); }\n")),
                   "Edited controls.gcss");
            expect(static_cast<bool>(s->setTemplatesGxml("<ControlTemplate target=\"Button\"><Panel id=\"PART_Border\"><ContentPresenter content=\"{TemplateBinding Label}\"/></Panel></ControlTemplate>")),
                   "Edited templates.gxml");

            gui_ws.setPreviewDpiScale(1.5);
            gui_ws.setPreviewEffectQuality(EffectQuality::low);
            auto dl = gui_ws.renderThemeDesignerGui(mgr, LayoutSize{960.0, 600.0});
            expect(dl && !dl->commands().empty(), "Rendered ThemeDesignerGuiWorkspace DisplayList (Explorer + Live Preview + Inspector)");

            // 실제 디스크 디렉터리에 GCSS/GXML 5종 저장 후 ThemeResourceLoader::loadFromDirectory() 재로드 일치 검증.
            const fs::path out_dir = fs::temp_directory_path() / "gui_p31_02_theme_designer_export";
            std::error_code ec;
            fs::remove_all(out_dir, ec);
            expect(static_cast<bool>(s->saveToDirectory(out_dir.string(), "1.0.0", "MIT", "MIT License")),
                   "Saved GCSS/GXML theme package to disk directory");
            auto disk_reloaded = ThemeResourceLoader::loadFromDirectory(out_dir.string(), mgr);
            expect(static_cast<bool>(disk_reloaded) && disk_reloaded->profile == s->currentProfile(),
                   "Reloaded GCSS/GXML disk package matches ThemeDesignerSession 46-token profile 100%");

            // 실제 .guit v2 파일 디스크 저장 후 재로드 일치 검증.
            const fs::path guit_path = out_dir / "custom_studio_dark.guit";
            expect(static_cast<bool>(s->saveBinaryAotToFile(guit_path.string())),
                   "Saved .guit v2 binary AOT file to disk");
            std::ifstream ifs(guit_path, std::ios::binary);
            std::vector<std::uint8_t> guit_bytes((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
            auto guit_reloaded = loadThemeFromBinaryAot(guit_bytes);
            expect(static_cast<bool>(guit_reloaded) && *guit_reloaded == s->currentProfile(),
                   "Reloaded .guit v2 disk file matches ThemeDesignerSession profile 100%");

            // GURC v1 리소스 번들 빌드 및 UnifiedAotRuntimeFactory 재로드 일치 검증.
            auto gurc_bytes = s->buildResourceBundleGurc("1.0.0", "MIT");
            expect(static_cast<bool>(gurc_bytes), "Built GURC v1 theme bundle from ThemeDesignerSession");
            if (gurc_bytes) {
                auto from_gurc = UnifiedAotRuntimeFactory::loadThemeFromAnyAot(*gurc_bytes, mgr);
                expect(static_cast<bool>(from_gurc) && *from_gurc == s->currentProfile(),
                       "Reloaded GURC v1 bundle matches ThemeDesignerSession profile 100%");
            }

            // 7) P31-03: Theme Designer 양방향 동기화 — 사용자 주석(/* ... */) 보존 및 유효->오류->수정 복원.
            const std::string commented_tokens =
                "/* Company Brand Palette Header */\n"
                ":root {\n"
                "  /* Background & Surface */\n"
                "  --color-background: #141824;\n"
                "  --color-surface: #1E2436;\n"
                "  --color-accent: #38BDF8;\n"
                "  --color-text-primary: #F8FAFC;\n"
                "}\n";
            expect(static_cast<bool>(s->applyTokensGcss(commented_tokens, mgr)),
                   "Applied commented tokens.gcss to ThemeDesignerSession");
            // 시각적 슬롯 편집 후에도 사용자 주석 100% 보존 & 변경된 값 인플레이스 반영.
            expect(static_cast<bool>(s->setColorSlot(ThemeColorSlot::accent, RenderColor{244, 63, 94, 255})),
                   "Visual accent edit after commented GCSS");
            const std::string exported_with_comments = s->exportTokensGcss();
            expect(exported_with_comments.find("/* Company Brand Palette Header */") != std::string::npos &&
                   exported_with_comments.find("/* Background & Surface */") != std::string::npos &&
                   exported_with_comments.find("--color-accent: #F43F5E;") != std::string::npos,
                   "Theme Designer preserved /* ... */ comments while updating edited token in-place");

            // 오류 입력 시 마지막 정상 상태·리비전·주석 100% 보존 -> 수정 후 복원.
            const std::uint64_t t_rev = s->revision();
            expect(!s->applyTokensGcss("/* Broken */ :root { --color-accent: #ZZZZZZ; }", mgr),
                   "Invalid tokens.gcss rejected");
            expect(!s->setControlsGcss("Button { background: "), "Invalid controls.gcss rejected");
            expect(!s->setTemplatesGxml("<ControlTemplate><Broken></ControlTemplate>"), "Invalid templates.gxml rejected");
            expect(s->revision() == t_rev &&
                   s->exportTokensGcss().find("/* Company Brand Palette Header */") != std::string::npos,
                   "Last-good theme revision and user comments preserved after invalid edits");

            const std::string fixed_tokens =
                "/* Company Brand Palette Header (Fixed) */\n"
                ":root {\n"
                "  --color-background: #101420;\n"
                "  --color-accent: #22C55E;\n"
                "}\n";
            expect(static_cast<bool>(s->applyTokensGcss(fixed_tokens, mgr)) &&
                   s->currentProfile().colors.accent == RenderColor{34, 197, 94, 255} &&
                   s->exportTokensGcss().find("/* Company Brand Palette Header (Fixed) */") != std::string::npos,
                   "Fixed tokens.gcss recovered cleanly with comments preserved");

            fs::remove_all(out_dir, ec);
        }
    }

    if (g_failures == 0) {
        std::cout << "core_theme_designer_contracts PASS (clone, visual edit, undo/redo, 2-way GCSS sync, error preservation, package+AOT export, gui_workspace_disk_reload=true, comment_preservation=true)\n";
        return 0;
    }
    std::cerr << "core_theme_designer_contracts FAILED (" << g_failures << " failures)\n";
    return 1;
}

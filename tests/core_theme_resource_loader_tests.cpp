// P29-01: 테마 아키텍처 GCSS/GXML 단일 원본 전환(최소 안전 테마, 문서/디렉터리 리소스 로더, 안전 폴백, ThemeManager 호환) 검증 테스트.

#include <graphics-ui/core/official_themes.hpp>
#include <graphics-ui/core/theme_resource_loader.hpp>

#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

using namespace graphics_ui::core;

namespace {

int g_failures = 0;

void expect(bool cond, const char* msg) {
    if (!cond) {
        std::cerr << "FAIL: " << msg << "\n";
        ++g_failures;
    }
}

} // namespace

int main() {
    auto mgr_res = ThemeManager::create();
    if (!mgr_res) return 1;
    auto& mgr = **mgr_res;
    expect(static_cast<bool>(registerAllOfficialThemes(mgr)), "Official themes registered");

    // 1) 최소 안전 테마 WCAG AAA 대비 검증.
    const auto safe_dark = makeMinimalSafeFallbackTheme(true);
    const auto safe_light = makeMinimalSafeFallbackTheme(false);
    expect(computeContrastRatio(safe_dark.colors.text_primary, safe_dark.colors.background) >= 7.0,
           "Minimal safe dark theme satisfies WCAG AAA contrast");
    expect(computeContrastRatio(safe_light.colors.text_primary, safe_light.colors.background) >= 7.0,
           "Minimal safe light theme satisfies WCAG AAA contrast");

    // 2) 기존 공식 테마(fluent2.dark) -> GCSS 단일 원본 내보내기 -> loadFromDocument 재로드 검증.
    const auto fluent_orig = mgr.getTheme("fluent2.dark");
    expect(static_cast<bool>(fluent_orig), "Loaded fluent2.dark baseline");
    if (fluent_orig) {
        ThemeResourceDocument doc{};
        doc.manifest.id = "custom.fluent2.gcss";
        doc.manifest.version = "1.0.0";
        doc.manifest.min_graphics_ui_version = "1.0.0";
        doc.manifest.license = "MIT";
        doc.manifest.parent_theme_id = "graphics.modern.dark";
        doc.manifest.resource_files = {"tokens.gcss", "controls.gcss", "templates.gxml"};
        doc.display_name = "Fluent 2 GCSS Source";
        doc.design_language = "Fluent2";
        doc.variant = ThemeVariant::dark;
        doc.tokens_gcss = exportThemeProfileToTokensGcss(*fluent_orig);
        doc.controls_gcss = "Button:hover { background: #3b82f6; color: #ffffff; }";
        doc.templates_gxml = "<ControlTemplate target=\"Button\"><Panel id=\"btn_tpl\"/></ControlTemplate>";
        doc.manifest.total_bytes = doc.tokens_gcss.size() + doc.controls_gcss.size() + doc.templates_gxml.size();

        auto loaded = ThemeResourceLoader::loadFromDocument(doc, mgr);
        expect(static_cast<bool>(loaded), "Loaded GCSS/GXML theme from document");
        if (loaded) {
            expect(loaded->loaded_from_gcss_gxml && !loaded->used_safe_fallback, "Marked as GCSS/GXML loaded");
            expect(loaded->profile.colors.background == fluent_orig->colors.background &&
                   loaded->profile.colors.primary == fluent_orig->colors.primary &&
                   loaded->profile.colors.text_primary == fluent_orig->colors.text_primary,
                   "GCSS exported/reloaded core colors match baseline");
            expect(loaded->compiled_rules.user_controls.contains("Button") &&
                   loaded->compiled_rules.rules.size() == 1u,
                   "ControlTemplate GXML and controls.gcss compiled together");
            expect(static_cast<bool>(ThemeResourceLoader::registerIntoManager(mgr, *loaded)),
                   "Registered GCSS/GXML theme into ThemeManager");
            expect(static_cast<bool>(mgr.setTheme("custom.fluent2.gcss")) &&
                   mgr.activeTheme().id == "custom.fluent2.gcss",
                   "ThemeManager::setTheme works seamlessly with GCSS/GXML theme");
        }
    }

    // 3) 실제 파일시스템 디렉터리에서 GCSS/GXML 테마 로드 검증.
    namespace fs = std::filesystem;
    const fs::path theme_dir = fs::temp_directory_path() / "graphics_ui_p29_01_theme";
    std::error_code ec;
    fs::remove_all(theme_dir, ec);
    fs::create_directories(theme_dir, ec);
    {
        std::ofstream(theme_dir / "manifest.json")
            << R"({"id":"disk.aurora.dark","version":"1.0.0","min_graphics_ui_version":"1.0.0","license":"MIT","display_name":"Aurora Dark","design_language":"Aurora","variant":"dark"})";
        std::ofstream(theme_dir / "tokens.gcss")
            << ":root { --color-background: #0f172a; --color-surface: #1e293b; --color-primary: #38bdf8; --color-text-primary: #f8fafc; }\n";
        std::ofstream(theme_dir / "controls.gcss")
            << "Button { color: #f8fafc; background: #0284c7; border-radius: 6px; }\n";
        std::ofstream(theme_dir / "templates.gxml")
            << "<ControlTemplate target=\"Button\"><Panel id=\"aurora_btn\"/></ControlTemplate>\n";
        std::ofstream(theme_dir / "LICENSE") << "MIT License\n";
    }
    auto disk_loaded = ThemeResourceLoader::loadFromDirectory(theme_dir.string(), mgr);
    fs::remove_all(theme_dir, ec);
    expect(static_cast<bool>(disk_loaded), "Loaded GCSS/GXML theme from real filesystem directory");
    if (disk_loaded) {
        expect(disk_loaded->profile.id == "disk.aurora.dark" &&
               disk_loaded->profile.colors.background == RenderColor{0x0f, 0x17, 0x2a, 255} &&
               disk_loaded->compiled_rules.rules.size() == 1u,
               "Disk theme tokens and controls parsed accurately");
    }

    // 4) 손상된 GCSS/GXML 거부 및 최소 안전 테마 폴백 검증.
    ThemeResourceDocument broken{};
    broken.manifest.id = "broken.theme";
    broken.manifest.version = "1.0.0";
    broken.manifest.min_graphics_ui_version = "1.0.0";
    broken.manifest.license = "MIT";
    broken.display_name = "Broken";
    broken.tokens_gcss = ":root { --color-background: #101010; }";
    broken.templates_gxml = "<ControlTemplate target=\"Button\"><Unclosed>";
    expect(!ThemeResourceLoader::loadFromDocument(broken, mgr), "Broken GXML theme strictly rejected");
    const auto fb = ThemeResourceLoader::loadOrFallback(broken, mgr, true);
    expect(fb.used_safe_fallback && !fb.loaded_from_gcss_gxml && fb.profile.id == "graphics.safe.dark",
           "loadOrFallback safely falls back to minimal safe dark theme");

    // 5) P29-02: 정적 공식 테마 50종 + 동적 2종 = 52종 전체의 46개 Design Token GCSS 무손실 라운드트립 동등성 검증!
    {
        auto clean_mgr_u = ThemeManager::create();
        expect(static_cast<bool>(clean_mgr_u), "Clean ThemeManager created");
        if (clean_mgr_u) {
            auto& cmgr = **clean_mgr_u;
            expect(static_cast<bool>(registerAllOfficialThemes(cmgr)), "All 50 static themes registered");
            std::vector<ThemeProfile> all_profiles;
            for (const auto& tid : cmgr.registeredThemeIds()) {
                auto tp = cmgr.getTheme(tid);
                if (tp) all_profiles.push_back(*tp);
            }
            all_profiles.push_back(makeMaterial3DynamicTheme(RenderColor{22, 163, 74, 255}, false));
            all_profiles.push_back(makeMaterial3DynamicTheme(RenderColor{22, 163, 74, 255}, true));
            expect(all_profiles.size() == 52u, "Collected all 52 canonical themes (50 static + 2 dynamic)");

            std::size_t exact_matches = 0;
            for (const auto& orig : all_profiles) {
                ThemeResourceDocument doc{};
                doc.manifest.id = "rt." + orig.id;
                doc.manifest.version = "1.0.0";
                doc.manifest.min_graphics_ui_version = "1.0.0";
                doc.manifest.license = "MIT";
                doc.manifest.resource_files = {"tokens.gcss"};
                doc.display_name = orig.display_name;
                doc.design_language = orig.design_language;
                doc.variant = orig.variant;
                doc.tokens_gcss = exportThemeProfileToTokensGcss(orig);
                doc.manifest.total_bytes = doc.tokens_gcss.size();

                auto reloaded = ThemeResourceLoader::loadFromDocument(doc, cmgr);
                if (!reloaded) {
                    std::cerr << "FAIL: GCSS roundtrip failed to load theme " << orig.id << "\n";
                    ++g_failures;
                    continue;
                }
                const auto& r = reloaded->profile;
                const bool same =
                    (r.colors == orig.colors) &&
                    (r.typography == orig.typography) &&
                    (r.spacing == orig.spacing) &&
                    (r.shape == orig.shape) &&
                    (r.surface_material == orig.surface_material) &&
                    (r.motion == orig.motion);
                if (!same) {
                    std::cerr << "FAIL: GCSS 46-token roundtrip mismatch for theme " << orig.id << "\n";
                    ++g_failures;
                } else {
                    ++exact_matches;
                }
            }
            expect(exact_matches == 52u, "All 52 canonical themes passed 100% lossless 46-token GCSS roundtrip");
        }
    }

    // 6) P29-03: 컨트롤별·상태별(:hover/:pressed/:focus-visible/:disabled/:checked) GCSS 규칙 검증.
    {
        auto ctrl_pkg = parseGxmlGcssRuntime("<Panel/>", defaultCommonControlsGcss());
        expect(static_cast<bool>(ctrl_pkg), "defaultCommonControlsGcss() parsed cleanly");
        if (ctrl_pkg) {
            const auto fluent = mgr.getTheme("fluent2.dark").value();
            GcssStyleEngine se;
            se.setTheme(fluent);
            se.setPackage(*ctrl_pkg);

            GcssMatchContext n_ctx; n_ctx.target.tag = "Button";
            GcssMatchContext h_ctx = n_ctx; h_ctx.target.pseudos = {GcssPseudoState::hover};
            GcssMatchContext p_ctx = n_ctx; p_ctx.target.pseudos = {GcssPseudoState::active};
            GcssMatchContext f_ctx = n_ctx; f_ctx.target.pseudos = {GcssPseudoState::focus_visible};
            GcssMatchContext d_ctx = n_ctx; d_ctx.target.pseudos = {GcssPseudoState::disabled};

            auto sn = se.resolveNode("btn_n", n_ctx);
            auto sh = se.resolveNode("btn_h", h_ctx);
            auto sp = se.resolveNode("btn_p", p_ctx);
            auto sf = se.resolveNode("btn_f", f_ctx);
            auto sd = se.resolveNode("btn_d", d_ctx);
            expect(sn && sh && sp && sf && sd, "All 5 Button state GCSS styles resolved");
            if (sn && sh && sp && sf && sd) {
                expect(sn->background != sh->background && sh->color != sp->color &&
                       sf->extended.border_width == 2.0 && sd->opacity < 0.6,
                       "Button normal/hover/pressed/focus-visible/disabled produce distinct GCSS styles");
            }
        }
    }

    if (g_failures == 0) {
        std::cout << "core_theme_resource_loader_contracts PASS (safe_fallback_wcag=true, doc_loader=true, disk_loader=true, manager_compat=true, roundtrip_52_of_52=true)\n";
        return 0;
    }
    std::cerr << "core_theme_resource_loader_contracts FAILED (" << g_failures << " failures)\n";
    return 1;
}

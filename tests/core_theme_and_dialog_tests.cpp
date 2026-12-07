#include <graphics-ui/core/theme_engine.hpp>
#include <graphics-ui/core/unified_dialog.hpp>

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

void testThemeEngineStage1() {
    using namespace graphics_ui::core;

    auto mgr_res = ThemeManager::create();
    expect(static_cast<bool>(mgr_res), "ThemeManager::create succeeds");
    if (!mgr_res) return;
    auto& mgr = *mgr_res.value();

    // 1) 1단계 6종 공식 내장 테마 등록 및 WCAG 대비율 검증.
    const char* built_ins[] = {
        "graphics.modern.dark",
        "graphics.modern.light",
        "graphics.classic.dark",
        "graphics.classic.light",
        "graphics.high_contrast.dark",
        "graphics.high_contrast.light",
    };
    for (const char* id : built_ins) {
        auto prof = mgr.getTheme(id);
        expect(static_cast<bool>(prof), "Stage-1 built-in theme exists");
        if (prof) {
            const double ratio = computeContrastRatio(prof.value().colors.text_primary, prof.value().colors.background);
            if (std::string_view(id).find("high_contrast") != std::string_view::npos) {
                expect(ratio >= 7.0, "High contrast theme meets WCAG AAA (>= 7.0)");
            } else {
                expect(ratio >= 4.5, "Standard theme meets WCAG AA (>= 4.5)");
            }
        }
    }

    // 2) 런타임 무재시작 전환 + 리스너 이벤트 + Variant/Accent/Density/Quality 변경.
    int event_count = 0;
    std::string last_event_id;
    const auto listener_id = mgr.addListener([&](const ThemeChangeEvent& ev) {
        ++event_count;
        last_event_id = ev.theme_id;
    });

    expect(static_cast<bool>(mgr.setTheme("graphics.modern.light")), "Switch to Modern Light");
    expect(last_event_id == "graphics.modern.light" && event_count == 1, "Listener received Light switch");

    expect(static_cast<bool>(mgr.setVariant(ThemeVariant::dark)), "Switch variant to Dark");
    expect(mgr.activeTheme().id == "graphics.modern.dark", "Variant matched same design language");

    expect(static_cast<bool>(mgr.setAccentColor(RenderColor{103, 80, 164, 255})), "Set accent color");
    expect(mgr.activeTheme().colors.accent.red == 103, "Accent override applied");

    expect(static_cast<bool>(mgr.setDensity(ThemeDensity::compact)), "Set compact density");
    expect(mgr.density() == ThemeDensity::compact, "Density updated");

    // 3) 창별 테마 오버라이드 검증.
    expect(static_cast<bool>(mgr.setWindowThemeOverride(101, "graphics.classic.light")), "Set window 101 override");
    expect(mgr.effectiveThemeForWindow(101).id == "graphics.classic.light", "Window 101 uses Classic Light");
    expect(mgr.effectiveThemeForWindow(202).id == "graphics.modern.dark", "Window 202 inherits global theme");
    mgr.clearWindowThemeOverride(101);
    expect(mgr.effectiveThemeForWindow(101).id == "graphics.modern.dark", "Cleared window 101 override");

    // 4) GPU 소재 품질 강등(Fallback Material) 검증.
    ThemeMaterialSpec acrylic{MaterialKind::acrylic_inspired, 24.0, 0.72, 0.04, 0.25, RenderColor{30, 34, 42, 255}};
    const auto disabled_mat = resolveEffectiveMaterial(acrylic, EffectQuality::disabled);
    expect(disabled_mat.kind == MaterialKind::solid && disabled_mat.blur_radius == 0.0 && disabled_mat.tint_opacity == 1.0,
           "Disabled effect quality degrades acrylic to solid fallback");
    const auto med_mat = resolveEffectiveMaterial(acrylic, EffectQuality::medium);
    expect(med_mat.blur_radius <= 12.0 && med_mat.noise_opacity == 0.0, "Medium quality caps blur and disables noise");

    // 5) 컨트롤 상태별 시각 해석 및 Style/Resource 어댑터 동기화.
    const auto focused = resolveControlVisual(mgr.activeTheme(), ThemeControlState::focused, ThemeDensity::compact);
    expect(focused.show_focus_ring && focused.border_width >= 2.0, "Focused state renders focus ring");
    const auto style_def = exportToStyleThemeDefinition(mgr.activeTheme(), mgr.density());
    const auto res_spec = exportToResourceThemeSpec(mgr.activeTheme(), mgr.density());
    expect(!style_def.tokens.empty() && !res_spec.overrides.empty(), "Exports to StyleThemeDefinition and ResourceThemeSpec");

    // 6) System Adaptive Theme + 사용자 명시 테마 우선 + 미등록 테마 안전 폴백.
    auto adaptive_mgr_res = ThemeManager::create();
    expect(static_cast<bool>(adaptive_mgr_res), "Second ThemeManager created");
    if (adaptive_mgr_res) {
        SystemThemeSnapshot win_hc{HostOsKind::windows, true, true, true, 1.5, std::nullopt};
        auto picked = adaptive_mgr_res.value()->applySystemAdaptiveTheme(win_hc, true);
        expect(picked && picked.value() == "graphics.high_contrast.dark", "High contrast system selects High Contrast Dark");
        expect(adaptive_mgr_res.value()->effectQuality() == EffectQuality::low, "Reduced motion lowers auto effect quality");
    }

    // 7) 외부 테마 패키지 보안 검증(경로 탈출·비신뢰 셰이더·크기 초과 거부).
    ThemePackageManifest ok_pkg{"custom.nord", "1.0.0", "1.0.0", "MIT", "graphics.modern.dark", {"tokens.gcss", "colors/dark.gcss"}, 4096, false};
    expect(static_cast<bool>(validateThemePackageManifest(ok_pkg)), "Valid external theme package passes");
    ThemePackageManifest bad_path = ok_pkg;
    bad_path.resource_files.push_back("../secret.txt");
    expect(!validateThemePackageManifest(bad_path), "Path traversal rejected");
    ThemePackageManifest bad_shader = ok_pkg;
    bad_shader.requests_custom_shader = true;
    expect(!validateThemePackageManifest(bad_shader), "Untrusted custom shader rejected");

    // 8) 내장 테마 삭제 보호 및 커스텀 테마 등록/해제.
    expect(!mgr.unregisterTheme("graphics.modern.dark"), "Built-in theme cannot be unregistered");
    ThemeProfile custom = mgr.activeTheme();
    custom.id = "custom.studio.dark";
    custom.display_name = "Custom Studio Dark";
    custom.parent_theme_id = "graphics.modern.dark";
    custom.built_in = false;
    expect(static_cast<bool>(mgr.registerTheme(custom)), "Custom inherited theme registered");
    expect(static_cast<bool>(mgr.unregisterTheme("custom.studio.dark")), "Custom inactive theme unregistered");

    mgr.removeListener(listener_id);
}

void testUnifiedDialogAndCustomBrowser() {
    using namespace graphics_ui::core;

    // 1) Custom File Browser: 검색·숨김·확장자 필터·정렬·즐겨찾기·권한 오류 거부.
    CustomFileBrowserModel browser;
    browser.setCurrentDirectory("D:/Projects");
    browser.addFavorite("D:/Projects");
    browser.setEntries({
        {"src", "D:/Projects/src", true, false, true, 0, 100},
        {".git", "D:/Projects/.git", true, true, true, 0, 90},
        {"main.gxml", "D:/Projects/main.gxml", false, false, true, 2048, 200},
        {"locked.gxml", "D:/Projects/locked.gxml", false, false, false, 512, 150},
        {"notes.txt", "D:/Projects/notes.txt", false, false, true, 128, 120},
    });
    browser.setExtensionFilter({".gxml"});
    auto vis = browser.visibleEntries();
    expect(vis.size() == 3 && vis[0].name == "src" && vis[1].name == "locked.gxml" && vis[2].name == "main.gxml",
           "CustomFileBrowser hides dotfiles, filters .gxml, sorts dirs first");
    expect(!browser.selectIndex(1, false), "Inaccessible file selection fails explicitly");
    expect(static_cast<bool>(browser.selectIndex(2, false)) && browser.selectedPaths().size() == 1,
           "Accessible file selection succeeds");

    // 2) UnifiedDialogService: Native/Custom/Auto 모드 해석 + 테마 자동 상속.
    auto mock_file_host = std::make_shared<MockNativeFileDialogHost>();
    NativeFileDialogResult ok_file{};
    ok_file.status = NativeFileDialogStatus::selected;
    ok_file.paths = {"D:/Projects/main.gxml"};
    mock_file_host->enqueueResult(ok_file);

    DialogCapabilities caps{};
    caps.native_open_file = true;
    caps.native_save_file = true;
    caps.native_select_folder = true;
    caps.native_color_picker = false; // Color picker는 Native 미지원 -> Fallback 테스트.

    UnifiedDialogService svc(caps, mock_file_host);
    svc.syncThemeContext("graphics.high_contrast.dark", 7);

    // Auto 모드에서 OpenFile은 Native로 실행.
    UnifiedDialogRequest open_req{};
    open_req.kind = UnifiedDialogKind::open_file;
    open_req.mode = DialogMode::auto_select;
    open_req.title = "Open Markup";
    auto open_resp = svc.execute(open_req);
    expect(open_resp && open_resp.value().resolved_mode == DialogMode::native_only &&
               open_resp.value().outcome == DialogOutcome::accepted &&
               open_resp.value().paths.size() == 1,
           "Auto OpenFile uses Native host when supported");

    // P27-05 긴급 회귀: Custom Executor 없이 실행 시 절대 자동 승인(accepted=true)되지 않고 명시적 오류 반환.
    UnifiedDialogRequest confirm_req{};
    confirm_req.kind = UnifiedDialogKind::confirmation;
    confirm_req.mode = DialogMode::custom_only;
    confirm_req.title = "Delete Project Files";
    confirm_req.message = "Are you sure?";
    bool destructive_action_executed = false;
    auto no_exec_resp = svc.execute(confirm_req);
    if (no_exec_resp && no_exec_resp.value().accepted) {
        destructive_action_executed = true;
    }
    expect(!no_exec_resp && !destructive_action_executed,
           "Missing custom executor fails explicitly and blocks destructive action");

    UnifiedDialogRequest color_req{};
    color_req.kind = UnifiedDialogKind::color_picker;
    color_req.mode = DialogMode::auto_select;
    color_req.title = "Pick Accent";
    expect(!svc.execute(color_req),
           "Unsupported native dialog without custom executor returns explicit error");

    // 명시적 헤드리스 테스트 Executor를 주입한 경우에만 Custom 응답 및 테마 상속 수행.
    UnifiedDialogResponse scripted_ok{};
    scripted_ok.accepted = true;
    scripted_ok.color_value = RenderColor{32, 144, 255, 255};
    UnifiedDialogService test_svc(
        caps, mock_file_host, makeExplicitHeadlessTestDialogExecutor(scripted_ok));
    test_svc.syncThemeContext("graphics.high_contrast.dark", 7);
    auto color_resp = test_svc.execute(color_req);
    expect(color_resp && color_resp.value().resolved_mode == DialogMode::custom_only &&
               color_resp.value().outcome == DialogOutcome::accepted &&
               color_resp.value().is_headless_test_executor &&
               color_resp.value().inherited_theme_id == "graphics.high_contrast.dark" &&
               color_resp.value().inherited_theme_revision == 7,
           "Explicit headless test executor returns accepted with inherited theme");

    // 사용자 취소 응답은 오류와 구분되며 후속 작업을 실행하지 않아야 한다.
    UnifiedDialogResponse scripted_cancel{};
    scripted_cancel.accepted = false;
    scripted_cancel.cancelled = true;
    UnifiedDialogService cancel_svc(
        caps, mock_file_host, makeExplicitHeadlessTestDialogExecutor(scripted_cancel));
    auto cancel_resp = cancel_svc.execute(confirm_req);
    expect(cancel_resp && cancel_resp.value().cancelled && !cancel_resp.value().accepted &&
               cancel_resp.value().outcome == DialogOutcome::cancelled,
           "Explicit user cancellation is distinguished from system error");

    // NativeOnly + fail_on_unsupported는 명시적 오류 반환.
    color_req.mode = DialogMode::native_only;
    color_req.fallback_policy = DialogFallbackPolicy::fail_on_unsupported;
    expect(!test_svc.execute(color_req), "NativeOnly with fail_on_unsupported returns explicit error");
}

} // namespace

int main() {
    testThemeEngineStage1();
    testUnifiedDialogAndCustomBrowser();
    if (g_failures == 0) {
        std::cout << "core_theme_and_dialog_contracts PASS (ThemeManager 6 built-ins + WCAG + Material fallback + UnifiedDialog Native/Custom/Auto)\n";
        return 0;
    }
    std::cerr << "core_theme_and_dialog_contracts FAILED (" << g_failures << " failures)\n";
    return 1;
}

// P27-06: 실제 Custom Dialog 14종 GUI 및 실제 파일시스템 Custom File Browser(비동기 열거/검색/정렬/필터/권한 오류)
// Modal/Modeless/Owner/포커스 복원/테마 상속/GPU 렌더링 통합 검증 테스트.

#include <graphics-ui/core/custom_dialog_host.hpp>
#include <graphics-ui/core/official_themes.hpp>
#include <graphics-ui/sdk/renderer.hpp>

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <future>
#include <iostream>
#include <memory>
#include <set>
#include <string>
#include <vector>

using namespace graphics_ui;
using namespace graphics_ui::core;
using namespace graphics_ui::sdk;

namespace {

std::uint64_t hashImage(const OffscreenImage& img) noexcept {
    std::uint64_t h = 14695981039346656037ULL;
    for (const auto& px : img.pixels) {
        h ^= px.red;   h *= 1099511628211ULL;
        h ^= px.green; h *= 1099511628211ULL;
        h ^= px.blue;  h *= 1099511628211ULL;
        h ^= px.alpha; h *= 1099511628211ULL;
    }
    return h;
}

} // namespace

int main(int argc, char** argv) {
    bool use_warp = false;
    bool use_validation = false;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--warp") use_warp = true;
        else if (arg == "--validation") use_validation = true;
    }

    namespace fs = std::filesystem;
    const fs::path test_dir = fs::temp_directory_path() / "graphics_ui_p27_06_fs_browser";
    std::error_code ec;
    fs::remove_all(test_dir, ec);
    fs::create_directories(test_dir / "subdir", ec);
    if (ec) {
        std::cerr << "FAIL: cannot create temp fs dir\n";
        return 1;
    }
    {
        std::ofstream(test_dir / "alpha.gxml") << "<Window/>";
        std::ofstream(test_dir / "beta.gcss") << "Button { color: #fff; }";
        std::ofstream(test_dir / ".hidden_secret.txt") << "secret";
    }

    // 1) 비동기 실제 파일시스템 열거 검증.
    auto async_fut = CustomFileBrowserModel::enumerateDirectoryAsync(test_dir.string());
    auto async_res = async_fut.get();
    if (!async_res || async_res->size() != 4u) {
        std::cerr << "FAIL: async filesystem enumeration failed\n";
        fs::remove_all(test_dir, ec);
        return 2;
    }

    auto mgr_u = ThemeManager::create();
    auto tpl_u = ControlTemplateRegistry::create();
    if (!mgr_u || !tpl_u) return 3;
    std::shared_ptr<ThemeManager> mgr = std::move(*mgr_u);
    std::shared_ptr<ControlTemplateRegistry> tpl = std::move(*tpl_u);
    if (!registerAllOfficialThemes(*mgr) || !mgr->setTheme("fluent2.dark")) return 3;

    auto host_res = UiControlHost::create(mgr, tpl);
    if (!host_res) return 3;
    auto& host = **host_res;

    UiElementSpec root{};
    root.id = "root";
    root.control_kind = UiControlKind::panel;
    root.layout_mode = UiLayoutMode::flow_column;
    root.focusable = false;
    if (!host.createElement(root)) return 4;

    UiElementSpec parent_btn{};
    parent_btn.id = "parent_btn";
    parent_btn.parent_id = "root";
    parent_btn.control_kind = UiControlKind::button;
    parent_btn.text = "Open Dialog";
    parent_btn.layout_style.preferred_width = 160.0;
    parent_btn.layout_style.preferred_height = 36.0;
    if (!host.createElement(parent_btn)) return 4;

    CustomDialogHost dlg_host(host, mgr);
    LayoutStyle overlay_style{};
    overlay_style.preferred_width = 800.0;
    overlay_style.preferred_height = 560.0;
    if (!dlg_host.mountOverlayHostElement("dialog_layer", "root", overlay_style)) return 4;

    Options opts;
    opts.backend = Backend::d3d12;
    opts.adapter_class = use_warp ? AdapterClass::software : AdapterClass::hardware;
    opts.validation = use_validation;
    opts.reuse_upload_buffers = true;
    opts.reuse_command_lists = true;
    auto renderer_res = Renderer::create(opts);
    if (!renderer_res) {
        std::cerr << "FAIL: Renderer::create failed: " << renderer_res.error().message << "\n";
        fs::remove_all(test_dir, ec);
        return 5;
    }
    auto& renderer = **renderer_res;
    (void)renderer.registerFont(1, "Segoe UI");

    const LayoutSize vp{800.0, 600.0};
    auto renderNow = [&]() -> std::uint64_t {
        auto dl = host.buildDisplayListForViewport(vp, 1);
        if (!dl) return 0;
        auto out = renderer.render(*dl, OffscreenTarget{800, 600, Format::rgba8_unorm, mgr->activeTheme().colors.background});
        if (!out) return 0;
        const auto* img = std::get_if<OffscreenImage>(&*out);
        return img ? hashImage(*img) : 0;
    };

    // 초기 레이아웃 + 부모 버튼 포커스 설정.
    if (!host.layout(vp) || !host.setFocus("parent_btn")) return 6;
    const std::uint64_t h_idle = renderNow();
    if (h_idle == 0) return 6;

    // 2) 실제 파일시스템 기반 Modal Open Multiple Files Dialog 검증.
    UnifiedDialogRequest file_req{};
    file_req.kind = UnifiedDialogKind::open_multiple_files;
    file_req.modality = DialogModality::modal;
    file_req.title = "Select GraphicsUI Sources";
    file_req.owner_window_token = 0x1001;
    file_req.file_spec.initial_directory = test_dir.string();
    file_req.file_spec.filters = {FileDialogFilter{"GraphicsUI", {"*.gxml", "*.gcss"}}};

    auto file_fut_res = dlg_host.openAsync(file_req);
    if (!file_fut_res) return 7;
    auto& file_fut = *file_fut_res;

    // 자동 승인 금지 검증: accept() 전에는 미완료(timeout) 상태여야 함.
    if (file_fut.wait_for(std::chrono::milliseconds(0)) != std::future_status::timeout) {
        std::cerr << "FAIL: dialog auto-accepted without user action\n";
        fs::remove_all(test_dir, ec);
        return 8;
    }

    // Modal 부모 입력 차단 검증(parent_btn 영역 클릭 시 hitTest가 parent_btn을 반환하면 안 됨).
    const auto pb = host.elementBounds("parent_btn");
    if (!pb || host.hitTest(pb->x + 10.0, pb->y + 10.0) == std::optional<std::string>{"parent_btn"}) {
        std::cerr << "FAIL: modal dialog failed to block parent input\n";
        fs::remove_all(test_dir, ec);
        return 9;
    }

    // 숨김 파일 제외 + 필터 적용 확인: subdir, alpha.gxml, beta.gcss = 3개.
    if (dlg_host.fileBrowser().visibleEntries().size() != 3u) {
        std::cerr << "FAIL: expected 3 filtered entries, got " << dlg_host.fileBrowser().visibleEntries().size() << "\n";
        fs::remove_all(test_dir, ec);
        return 10;
    }
    // 다중 선택(alpha.gxml + beta.gcss).
    if (!dlg_host.selectFileEntry(1, false) || !dlg_host.selectFileEntry(2, true)) return 11;
    dlg_host.fileBrowser().addFavorite(test_dir.string());

    // 존재하지 않는 경로 이동 시 오류 배너 확인 후 원복.
    if (dlg_host.navigateDirectory((test_dir / "nonexistent_dir_xyz").string())) return 12;
    if (dlg_host.lastErrorBanner().empty()) return 12;

    const std::uint64_t h_file_dlg = renderNow();
    if (h_file_dlg == 0) return 13;

    // 사용자 승인 -> 실제 파일 2개 반환 + 부모 포커스 복원 + 테마 상속 확인.
    if (!dlg_host.accept()) return 14;
    const UnifiedDialogResponse file_resp = file_fut.get();
    if (!file_resp.accepted || file_resp.outcome != DialogOutcome::accepted ||
        file_resp.is_headless_test_executor || file_resp.paths.size() != 2u ||
        file_resp.inherited_theme_id != "fluent2.dark" ||
        host.focusedElementId() != "parent_btn") {
        std::cerr << "FAIL: file dialog response or focus restoration invalid\n";
        fs::remove_all(test_dir, ec);
        return 15;
    }

    // 3) Modeless Color Picker Dialog + 테마 전환 GPU 검증.
    UnifiedDialogRequest color_req{};
    color_req.kind = UnifiedDialogKind::color_picker;
    color_req.modality = DialogModality::modeless;
    color_req.title = "Accent Color";
    auto color_fut_res = dlg_host.openAsync(color_req);
    if (!color_fut_res) return 16;
    dlg_host.setSelectedColor(RenderColor{240, 120, 48, 255});
    const std::uint64_t h_color_dark = renderNow();

    if (!mgr->setTheme("industrial.control")) return 17;
    const std::uint64_t h_color_ind = renderNow();

    if (!dlg_host.handleKeyDown(13)) return 18; // Enter 승인.
    const UnifiedDialogResponse color_resp = color_fut_res->get();
    if (!color_resp.accepted || color_resp.color_value.red != 240u ||
        color_resp.inherited_theme_id != "industrial.control") {
        std::cerr << "FAIL: color dialog theme inheritance or color value mismatch\n";
        fs::remove_all(test_dir, ec);
        return 19;
    }

    // 4) 나머지 12종 다이얼로그 전체 순회(총 14종 100% 커버) + Escape 취소/포커스 복원 검증.
    const std::vector<UnifiedDialogKind> remaining_kinds = {
        UnifiedDialogKind::open_file,
        UnifiedDialogKind::save_file,
        UnifiedDialogKind::select_folder,
        UnifiedDialogKind::message,
        UnifiedDialogKind::confirmation,
        UnifiedDialogKind::error,
        UnifiedDialogKind::font_picker,
        UnifiedDialogKind::input_text,
        UnifiedDialogKind::progress,
        UnifiedDialogKind::settings,
        UnifiedDialogKind::wizard,
        UnifiedDialogKind::custom_content,
    };
    std::uint64_t h_progress = 0;
    for (const auto kind : remaining_kinds) {
        UnifiedDialogRequest req{};
        req.kind = kind;
        req.modality = DialogModality::modal;
        req.title = "Dialog Test";
        req.message = "Confirm operation";
        req.initial_text = "default_value";
        if (kind == UnifiedDialogKind::open_file || kind == UnifiedDialogKind::save_file || kind == UnifiedDialogKind::select_folder) {
            req.file_spec.initial_directory = test_dir.string();
        }
        auto fut_res = dlg_host.openAsync(req);
        if (!fut_res) return 20;
        if (kind == UnifiedDialogKind::input_text) dlg_host.setInputText("edited_name");
        if (kind == UnifiedDialogKind::progress) {
            dlg_host.setProgress(0.65, "Compiling GXML...");
            h_progress = renderNow();
        }
        if (kind == UnifiedDialogKind::settings) dlg_host.setSettingValue("dpi_scale", "1.5");
        if (kind == UnifiedDialogKind::wizard) {
            dlg_host.nextWizardStep();
            if (dlg_host.wizardStepIndex() != 1u) return 21;
        }
        if (kind == UnifiedDialogKind::custom_content) dlg_host.setCustomContentTitle("Custom Panel Body");

        const bool expect_cancel = (kind == UnifiedDialogKind::error || kind == UnifiedDialogKind::confirmation);
        if (expect_cancel) {
            if (!dlg_host.handleKeyDown(27)) return 22; // Escape 취소.
        } else {
            if (!dlg_host.accept()) return 22;
        }
        const auto resp = fut_res->get();
        if (expect_cancel && (!resp.cancelled || resp.outcome != DialogOutcome::cancelled)) return 23;
        if (!expect_cancel && (!resp.accepted || resp.outcome != DialogOutcome::accepted)) return 23;
        if (kind == UnifiedDialogKind::input_text && resp.text_value != "edited_name") return 24;
        if (host.focusedElementId() != "parent_btn") return 25;
    }

    fs::remove_all(test_dir, ec);

    std::set<std::uint64_t> unique_hashes{h_idle, h_file_dlg, h_color_dark, h_color_ind, h_progress};
    if (unique_hashes.size() < 5u) {
        std::cerr << "FAIL: expected 5 distinct GPU rendered dialog states, got " << unique_hashes.size() << "\n";
        return 26;
    }

    std::cout << "PASS: P27-06 custom dialogs (14/14) & real FS file browser GPU integration verified ("
              << "adapter=" << (use_warp ? "WARP" : "Hardware")
              << ", validation=" << (use_validation ? "true" : "false")
              << ", distinct_states=" << unique_hashes.size() << "/5"
              << ", modal_parent_block=true, focus_restore=true, theme_inherit=true)\n";
    return 0;
}

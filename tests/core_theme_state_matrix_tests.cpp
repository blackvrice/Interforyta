// P32-04: 전 공식 테마(57종) × 8종 컨트롤 상태(Normal/Hover/Pressed/Focused/Disabled/Selected/Checked/Error)
// Screenshot Regression(결정적 DisplayList 지문) 및 실제 입력 테스트 매트릭스다.

#include <graphics-ui/core/control_templates.hpp>
#include <graphics-ui/core/gxml_advanced.hpp>
#include <graphics-ui/core/official_themes.hpp>
#include <graphics-ui/core/theme_resource_loader.hpp>
#include <graphics-ui/core/ui_control_runtime.hpp>

#include <cstdint>
#include <filesystem>
#include <iostream>
#include <set>
#include <string>
#include <variant>
#include <vector>

using namespace graphics_ui::core;

namespace {

std::uint64_t hashDisplayList(const DisplayList& dl) noexcept {
    std::uint64_t h = 14695981039346656037ULL;
    auto mix = [&](std::uint64_t v) {
        h ^= v;
        h *= 1099511628211ULL;
    };
    mix(static_cast<std::uint64_t>(dl.commands().size()));
    for (const auto& cmd : dl.commands()) {
        mix(static_cast<std::uint64_t>(cmd.index()));
        if (const auto* fr = std::get_if<FillRect>(&cmd)) {
            mix(static_cast<std::uint64_t>(fr->color.red) |
                (static_cast<std::uint64_t>(fr->color.green) << 8) |
                (static_cast<std::uint64_t>(fr->color.blue) << 16) |
                (static_cast<std::uint64_t>(fr->color.alpha) << 24));
            mix(static_cast<std::uint64_t>(fr->bounds.x * 16.0));
            mix(static_cast<std::uint64_t>(fr->bounds.y * 16.0));
            mix(static_cast<std::uint64_t>(fr->bounds.width * 16.0));
            mix(static_cast<std::uint64_t>(fr->bounds.height * 16.0));
        } else if (const auto* dt = std::get_if<DrawText>(&cmd)) {
            mix(static_cast<std::uint64_t>(dt->color.red) |
                (static_cast<std::uint64_t>(dt->color.green) << 8) |
                (static_cast<std::uint64_t>(dt->color.blue) << 16));
            mix(static_cast<std::uint64_t>(dt->utf8.size()));
            for (unsigned char ch : dt->utf8) mix(ch);
        } else if (const auto* lg = std::get_if<LinearGradient>(&cmd)) {
            mix(static_cast<std::uint64_t>(lg->start.red) |
                (static_cast<std::uint64_t>(lg->start.green) << 8) |
                (static_cast<std::uint64_t>(lg->start.blue) << 16) |
                (static_cast<std::uint64_t>(lg->start.alpha) << 24));
            mix(static_cast<std::uint64_t>(lg->end.red) |
                (static_cast<std::uint64_t>(lg->end.green) << 8) |
                (static_cast<std::uint64_t>(lg->end.blue) << 16) |
                (static_cast<std::uint64_t>(lg->end.alpha) << 24));
            mix(static_cast<std::uint64_t>(lg->bounds.width * 16.0));
            mix(static_cast<std::uint64_t>(lg->bounds.height * 16.0));
        } else if (const auto* ds = std::get_if<DropShadow>(&cmd)) {
            mix(static_cast<std::uint64_t>(ds->color.alpha));
            mix(static_cast<std::uint64_t>(ds->radius * 16.0));
        }
    }
    return h;
}

std::filesystem::path findOfficialThemesDir() {
    std::filesystem::path cur = std::filesystem::current_path();
    for (int i = 0; i < 6; ++i) {
        auto cand = cur / "themes" / "official";
        if (std::filesystem::is_directory(cand)) return cand;
        if (!cur.has_parent_path()) break;
        cur = cur.parent_path();
    }
    return {};
}

} // namespace

int main() {
    auto tm_res = ThemeManager::create();
    auto tpl_res = ControlTemplateRegistry::create();
    if (!tm_res || !tpl_res) return 1;
    std::shared_ptr<ThemeManager> tm = std::move(*tm_res);
    std::shared_ptr<ControlTemplateRegistry> tpl = std::move(*tpl_res);

    if (!registerAllOfficialThemes(*tm)) return 2;
    const auto themes_dir = findOfficialThemesDir();
    if (!themes_dir.empty()) {
        // 디스크 공식 GCSS 테마 전체(57종)를 추가 로드·등록.
        auto bulk = ThemeResourceLoader::loadAndRegisterAllFromDirectory(themes_dir.string(), *tm);
        if (!bulk) {
            std::cerr << "FAIL: loadAndRegisterAllFromDirectory failed\n";
            return 3;
        }
    }

    const auto theme_ids = tm->registeredThemeIds();
    if (theme_ids.size() < 50) {
        std::cerr << "FAIL: expected >= 50 official themes, got " << theme_ids.size() << "\n";
        return 4;
    }

    // Error 상태용 GCSS 규칙 패키지.
    auto error_style_pkg = parseGxmlGcssRuntime(
        "<Panel/>",
        "TextBox.error { background: #450a0a; border-color: #ef4444; color: #fecaca; }");
    if (!error_style_pkg) return 5;

    std::size_t total_cells = 0;
    std::size_t failed_cells = 0;

    for (const auto& tid : theme_ids) {
        if (!tm->setTheme(tid)) {
            std::cerr << "FAIL: setTheme failed for " << tid << "\n";
            ++failed_cells;
            continue;
        }

        auto host_res = UiControlHost::create(tm, tpl);
        if (!host_res) return 6;
        auto& host = **host_res;

        UiElementSpec root{};
        root.id = "mRoot"; root.kind = TemplateControlKind::card_panel;
        root.control_kind = UiControlKind::panel; root.focusable = false;
        root.layout_mode = UiLayoutMode::flow_column;
        root.layout_style.preferred_width = 480.0; root.layout_style.preferred_height = 320.0;
        root.layout_style.padding = {12.0, 12.0, 12.0, 12.0}; root.layout_style.gap = 8.0;

        UiElementSpec btn{};
        btn.id = "mBtn"; btn.parent_id = "mRoot"; btn.kind = TemplateControlKind::button;
        btn.control_kind = UiControlKind::button; btn.text = "Submit";
        btn.layout_style.preferred_width = 160.0; btn.layout_style.preferred_height = 36.0;

        UiElementSpec chk{};
        chk.id = "mChk"; chk.parent_id = "mRoot"; chk.kind = TemplateControlKind::check_box;
        chk.control_kind = UiControlKind::check_box; chk.text = "Accept";
        chk.layout_style.preferred_width = 160.0; chk.layout_style.preferred_height = 28.0;

        UiElementSpec txt{};
        txt.id = "mTxt"; txt.parent_id = "mRoot"; txt.kind = TemplateControlKind::text_box;
        txt.control_kind = UiControlKind::text_box; txt.text = "Input";
        txt.layout_style.preferred_width = 240.0; txt.layout_style.preferred_height = 32.0;

        UiElementSpec lst{};
        lst.id = "mLst"; lst.parent_id = "mRoot"; lst.kind = TemplateControlKind::card_panel;
        lst.control_kind = UiControlKind::list_box; lst.items = {"Alpha", "Beta", "Gamma"};
        lst.selected_index = 0;
        lst.layout_style.preferred_width = 240.0; lst.layout_style.preferred_height = 72.0;

        if (!host.createElement(root) || !host.createElement(btn) || !host.createElement(chk) ||
            !host.createElement(txt) || !host.createElement(lst)) {
            ++failed_cells;
            continue;
        }

        int btn_clicks = 0;
        host.onEvent("mBtn", UiEventKind::click, [&](const UiEvent&) { ++btn_clicks; });

        auto captureHash = [&]() -> std::uint64_t {
            auto dl = host.buildDisplayListForViewport({480.0, 320.0}, 1);
            if (!dl || dl->commands().empty()) return 0;
            return hashDisplayList(*dl);
        };

        // 1) Normal + 결정성(동일 상태 2회 캡처 완전 일치).
        const auto h_normal_1 = captureHash();
        const auto h_normal_2 = captureHash();
        ++total_cells;
        if (h_normal_1 == 0 || h_normal_1 != h_normal_2 || host.semanticSnapshot().nodes.size() < 5) {
            std::cerr << "FAIL [Normal] theme=" << tid << "\n";
            ++failed_cells;
        }

        const auto bb = host.elementBounds("mBtn");
        const auto cb = host.elementBounds("mChk");
        if (!bb || !cb) { ++failed_cells; continue; }

        // 2) Hover.
        if (!host.dispatchPointerMove(bb->x + bb->width * 0.5, bb->y + bb->height * 0.5)) ++failed_cells;
        const auto h_hover = captureHash();
        ++total_cells;
        if (h_hover == 0 || host.visualStateOf("mBtn") != ThemeControlState::hover || h_hover == h_normal_1) {
            std::cerr << "FAIL [Hover] theme=" << tid << "\n";
            ++failed_cells;
        }

        // 3) Pressed.
        if (!host.dispatchPointerDown(bb->x + bb->width * 0.5, bb->y + bb->height * 0.5)) ++failed_cells;
        const auto h_pressed = captureHash();
        ++total_cells;
        if (h_pressed == 0 || host.visualStateOf("mBtn") != ThemeControlState::pressed || h_pressed == h_hover) {
            std::cerr << "FAIL [Pressed] theme=" << tid << "\n";
            ++failed_cells;
        }
        (void)host.dispatchPointerUp(bb->x + bb->width * 0.5, bb->y + bb->height * 0.5);
        if (btn_clicks != 1) ++failed_cells;

        // 4) Focused.
        if (!host.setFocus("mTxt")) ++failed_cells;
        const auto h_focused = captureHash();
        ++total_cells;
        if (h_focused == 0 || host.focusedElementId() != "mTxt" || host.visualStateOf("mTxt") != ThemeControlState::focused) {
            std::cerr << "FAIL [Focused] theme=" << tid << "\n";
            ++failed_cells;
        }

        // 5) Disabled (입력 차단 포함).
        if (!host.setProperty("mBtn", "enabled", false)) ++failed_cells;
        (void)host.dispatchPointerMove(bb->x + bb->width * 0.5, bb->y + bb->height * 0.5);
        (void)host.dispatchPointerDown(bb->x + bb->width * 0.5, bb->y + bb->height * 0.5);
        (void)host.dispatchPointerUp(bb->x + bb->width * 0.5, bb->y + bb->height * 0.5);
        const auto h_disabled = captureHash();
        ++total_cells;
        if (h_disabled == 0 || host.visualStateOf("mBtn") != ThemeControlState::disabled || btn_clicks != 1) {
            std::cerr << "FAIL [Disabled] theme=" << tid << "\n";
            ++failed_cells;
        }

        // 6) Selected.
        if (!host.setProperty("mLst", "selected_index", static_cast<std::int64_t>(2))) ++failed_cells;
        const auto h_selected = captureHash();
        auto sel_prop = host.getProperty("mLst", "selected_index");
        ++total_cells;
        if (h_selected == 0 || !sel_prop || std::get<std::int64_t>(*sel_prop) != 2) {
            std::cerr << "FAIL [Selected] theme=" << tid << "\n";
            ++failed_cells;
        }

        // 7) Checked (실제 포인터 클릭 토글).
        if (!host.dispatchPointerMove(cb->x + cb->width * 0.5, cb->y + cb->height * 0.5) ||
            !host.dispatchPointerDown(cb->x + cb->width * 0.5, cb->y + cb->height * 0.5) ||
            !host.dispatchPointerUp(cb->x + cb->width * 0.5, cb->y + cb->height * 0.5)) {
            ++failed_cells;
        }
        const auto h_checked = captureHash();
        auto chk_prop = host.getProperty("mChk", "checked");
        ++total_cells;
        if (h_checked == 0 || !chk_prop || !std::get<bool>(*chk_prop) || h_checked == h_selected) {
            std::cerr << "FAIL [Checked] theme=" << tid << "\n";
            ++failed_cells;
        }

        // 8) Error (GCSS .error 상태 스타일 적용).
        host.setActiveStylePackage(*error_style_pkg);
        if (!host.setProperty("mTxt", "class", std::string("error"))) ++failed_cells;
        const auto h_error = captureHash();
        ++total_cells;
        if (h_error == 0 || h_error == h_checked) {
            std::cerr << "FAIL [Error] theme=" << tid << "\n";
            ++failed_cells;
        }
    }

    if (failed_cells != 0 || total_cells != theme_ids.size() * 8) {
        std::cerr << "FAIL: theme x state matrix failed_cells=" << failed_cells
                  << " total_cells=" << total_cells << "\n";
        return 7;
    }

    std::cout << "core_theme_state_matrix_contracts PASS "
              << "(themes=" << theme_ids.size()
              << ", states=8, matrix_cells=" << total_cells
              << ", failed=0, deterministic_regression=true)\n";
    return 0;
}

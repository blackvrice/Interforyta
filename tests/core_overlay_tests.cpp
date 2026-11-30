#include <graphics-ui/core/overlay.hpp>

#include <array>
#include <iostream>
#include <limits>
#include <vector>

using namespace graphics_ui::core;

namespace {

int g_failures = 0;

void check(bool condition, const char* expr, int line) {
    if (!condition) {
        std::cerr << "FAIL line " << line << ": " << expr << '\n';
        ++g_failures;
    }
}

#define CHECK(...) check(static_cast<bool>(__VA_ARGS__), #__VA_ARGS__, __LINE__)

ComponentHandle makeTestHandle() {
    auto tree = ComponentTree::create();
    const std::array<ComponentSpec, 1> specs{{{std::nullopt, 1, 1}}};
    (void)(*tree)->commit(specs);
    return (*tree)->snapshot()->components.front().handle;
}

void testOverlayBoundsFlipAndClamp() {
    const LayoutSize vp{400.0, 300.0};

    // 하단 공간 충분 -> 앵커 아래 배치
    const auto below = computeOverlayBounds(OverlayPlacement{LayoutRect{50, 20, 80, 28}, LayoutSize{160, 100}, vp, false});
    CHECK(below.has_value());
    CHECK(*below == LayoutRect{50, 48, 160, 100});

    // 하단 공간 부족 -> 앵커 위로 반전
    const auto flipped_up = computeOverlayBounds(OverlayPlacement{LayoutRect{50, 250, 80, 28}, LayoutSize{160, 100}, vp, false});
    CHECK(flipped_up.has_value());
    CHECK(*flipped_up == LayoutRect{50, 150, 160, 100});

    // 서브메뉴 우측 공간 부족 -> 좌측으로 반전
    const auto flipped_left = computeOverlayBounds(OverlayPlacement{LayoutRect{300, 40, 90, 28}, LayoutSize{160, 80}, vp, true});
    CHECK(flipped_left.has_value());
    CHECK(*flipped_left == LayoutRect{140, 40, 160, 80});

    // 뷰포트보다 큰 크기 -> 뷰포트 크기로 클램프
    const auto clamped = computeOverlayBounds(OverlayPlacement{LayoutRect{380, 280, 10, 10}, LayoutSize{500, 400}, vp, false});
    CHECK(clamped.has_value());
    CHECK(*clamped == LayoutRect{0, 0, 400, 300});

    // 잘못된 NaN/음수 거부
    CHECK(computeOverlayBounds(OverlayPlacement{
              LayoutRect{0, 0, 10, 10},
              LayoutSize{std::numeric_limits<double>::quiet_NaN(), 10},
              vp,
              false}) == std::unexpected(ErrorCode::invalid_argument));
}

void testMenuBarSubmenuKeyboardAndFocusRestore() {
    const LayoutSize vp{640.0, 480.0};
    const ComponentHandle editor_focus = makeTestHandle();

    auto mgr = OverlayManager::create();
    CHECK(mgr.has_value());

    MenuItem sub_export_pdf{201, "PDF", MenuItemKind::action, true, false, std::nullopt, {}};
    MenuItem sub_export_png{202, "PNG", MenuItemKind::action, true, false, std::nullopt, {}};
    MenuItem file_new{101, "New", MenuItemKind::action, true, false, KeyChord{keyCode(LogicalKey::n), KeyModifiers::control}, {}};
    MenuItem file_sep{0, "", MenuItemKind::separator, true, false, std::nullopt, {}};
    MenuItem file_disabled{102, "Disabled", MenuItemKind::action, false, false, KeyChord{keyCode(LogicalKey::x), KeyModifiers::control}, {}};
    MenuItem file_export{103, "Export", MenuItemKind::submenu, true, false, std::nullopt, {sub_export_pdf, sub_export_png}};
    MenuItem file_save{104, "Save", MenuItemKind::action, true, false, KeyChord{keyCode(LogicalKey::s), KeyModifiers::control}, {}};

    MenuItem edit_undo{301, "Undo", MenuItemKind::action, true, false, KeyChord{keyCode(LogicalKey::z), KeyModifiers::control}, {}};

    const std::array<MenuBarItem, 2> bar{{
        {1, "File", {file_new, file_sep, file_disabled, file_export, file_save}, true},
        {2, "Edit", {edit_undo}, true},
    }};
    CHECK((*mgr)->setMenuBar(bar).has_value());

    // 닫힌 상태에서 단축키 동작 검증 (활성 항목은 매칭, 비활성 항목은 무시)
    CHECK((*mgr)->matchShortcut(KeyChord{keyCode(LogicalKey::s), KeyModifiers::control}) == std::uint32_t{104});
    CHECK(!(*mgr)->matchShortcut(KeyChord{keyCode(LogicalKey::x), KeyModifiers::control}).has_value());
    const auto shortcut_res = (*mgr)->handleKey(KeyAction::down, KeyChord{keyCode(LogicalKey::s), KeyModifiers::control}, vp);
    CHECK(shortcut_res.has_value() && shortcut_res->consumed && shortcut_res->activated_command_id == std::uint32_t{104});

    // File 메뉴 열기
    const auto menu_id = (*mgr)->openMenuBarMenu(0, vp, editor_focus);
    CHECK(menu_id.has_value());
    CHECK((*mgr)->depth() == 1 && (*mgr)->savedFocus() == editor_focus);
    CHECK((*mgr)->layers().front().highlighted_index == std::size_t{0});

    // Down: separator(1)와 disabled(2)를 건너뛰고 Export(3)로 이동
    CHECK((*mgr)->handleKey(KeyAction::down, KeyChord{keyCode(LogicalKey::down), KeyModifiers::none}, vp).has_value());
    CHECK((*mgr)->layers().front().highlighted_index == std::size_t{3});

    // Right: Export 서브메뉴 열기
    CHECK((*mgr)->handleKey(KeyAction::down, KeyChord{keyCode(LogicalKey::right), KeyModifiers::none}, vp).has_value());
    CHECK((*mgr)->depth() == 2);
    CHECK((*mgr)->layers().back().kind == OverlayKind::submenu);
    CHECK((*mgr)->layers().back().highlighted_index == std::size_t{0});

    // Esc: 최상위 서브메뉴만 닫고 부모 메뉴 유지
    const auto esc1 = (*mgr)->handleKey(KeyAction::down, KeyChord{keyCode(LogicalKey::escape), KeyModifiers::none}, vp);
    CHECK(esc1.has_value() && esc1->consumed && !esc1->stack_closed && !esc1->restore_focus.has_value());
    CHECK((*mgr)->depth() == 1);

    // 다시 서브메뉴 열고 Down -> PNG(202) -> Enter로 활성화 및 포커스 복원
    CHECK((*mgr)->handleKey(KeyAction::down, KeyChord{keyCode(LogicalKey::right), KeyModifiers::none}, vp).has_value());
    CHECK((*mgr)->handleKey(KeyAction::down, KeyChord{keyCode(LogicalKey::down), KeyModifiers::none}, vp).has_value());
    const auto act = (*mgr)->handleKey(KeyAction::down, KeyChord{keyCode(LogicalKey::enter), KeyModifiers::none}, vp);
    CHECK(act.has_value());
    CHECK(act->consumed && act->stack_closed);
    CHECK(act->activated_command_id == std::uint32_t{202});
    CHECK(act->restore_focus == editor_focus);
    CHECK(!(*mgr)->hasOpenOverlays());

    // MenuBar 좌/우 전환 시 saved_focus 보존 검증
    CHECK((*mgr)->openMenuBarMenu(0, vp, editor_focus).has_value());
    CHECK((*mgr)->handleKey(KeyAction::down, KeyChord{keyCode(LogicalKey::right), KeyModifiers::none}, vp).has_value());
    CHECK((*mgr)->depth() == 1 && (*mgr)->layers().front().item_count == 1); // Edit 메뉴로 전환됨
    const auto esc_all = (*mgr)->handleKey(KeyAction::down, KeyChord{keyCode(LogicalKey::escape), KeyModifiers::none}, vp);
    CHECK(esc_all.has_value() && esc_all->stack_closed && esc_all->restore_focus == editor_focus);
}

void testContextMenuOutsideClickModalAndDisplayList() {
    const LayoutSize vp{320.0, 200.0};
    const ComponentHandle focus_handle = makeTestHandle();
    auto mgr = OverlayManager::create();
    CHECK(mgr.has_value());

    MenuItem sub_a{501, "NestedA", MenuItemKind::action, true, false, std::nullopt, {}};
    MenuItem item_copy{401, "Copy", MenuItemKind::action, true, false, std::nullopt, {}};
    MenuItem item_disabled{402, "Paste", MenuItemKind::action, false, false, std::nullopt, {}};
    MenuItem item_more{403, "More", MenuItemKind::submenu, true, false, std::nullopt, {sub_a}};

    const std::array<MenuItem, 3> ctx_items{item_copy, item_disabled, item_more};
    const auto ctx_id = (*mgr)->openContextMenu(LayoutPoint{260, 170}, vp, ctx_items, focus_handle);
    CHECK(ctx_id.has_value());
    const auto root_bounds = (*mgr)->layers().front().bounds;
    // 뷰포트 내부로 반전/클램프되었는지 검증
    CHECK(root_bounds.x >= 0.0 && root_bounds.x + root_bounds.width <= vp.width);
    CHECK(root_bounds.y >= 0.0 && root_bounds.y + root_bounds.height <= vp.height);

    // 비활성 항목(index 1) 클릭 -> 소비되지만 메뉴는 닫히지 않음
    const LayoutPoint disabled_pt{root_bounds.x + 12.0, root_bounds.y + 4.0 + 28.0 + 10.0};
    const auto dis_click = (*mgr)->handlePointer(PointerAction::down, disabled_pt, vp);
    CHECK(dis_click.has_value() && dis_click->consumed && !dis_click->stack_closed && !dis_click->activated_command_id.has_value());
    CHECK((*mgr)->depth() == 1);

    // 서브메뉴 항목(index 2) 위로 포인터 이동 -> 서브메뉴 자동 열림 + 최상위(topmost) 배치
    const LayoutPoint more_pt{root_bounds.x + 12.0, root_bounds.y + 4.0 + 56.0 + 10.0};
    const auto hover_res = (*mgr)->handlePointer(PointerAction::move, more_pt, vp);
    CHECK(hover_res.has_value() && hover_res->consumed);
    CHECK((*mgr)->depth() == 2);
    const auto sub_bounds = (*mgr)->layers().back().bounds;
    CHECK(sub_bounds.x >= 0.0 && sub_bounds.x + sub_bounds.width <= vp.width);
    CHECK(sub_bounds.y >= 0.0 && sub_bounds.y + sub_bounds.height <= vp.height);

    // DisplayList 생성 및 MockRenderer 리플레이: 부모 -> 서브메뉴(topmost) 순서 + 클립 검증
    const auto cmds = (*mgr)->buildDisplayList(vp);
    CHECK(cmds.has_value() && !cmds->empty());
    MockRenderer renderer;
    CHECK(renderer.replay(*cmds).has_value());
    const auto& draws = renderer.recording()->draws();
    CHECK(draws.size() >= 6);
    // 마지막 DrawText는 최상위 서브메뉴의 "NestedA"여야 함
    bool found_nested_last = false;
    for (auto it = draws.rbegin(); it != draws.rend(); ++it) {
        if (const auto* dt = std::get_if<DrawText>(&it->command)) {
            found_nested_last = (dt->utf8 == "NestedA");
            break;
        }
    }
    CHECK(found_nested_last);

    // 바깥 클릭 -> 전체 스택 닫기 및 포커스 복원
    const auto outside = (*mgr)->handlePointer(PointerAction::down, LayoutPoint{1.0, 1.0}, vp);
    CHECK(outside.has_value() && outside->consumed && outside->stack_closed && outside->restore_focus == focus_handle);
    CHECK(!(*mgr)->hasOpenOverlays());
    CHECK((*mgr)->closeOverlay(*ctx_id) == std::unexpected(ErrorCode::stale_handle));

    // Modal 팝업(dismiss_on_outside_click = false): 바깥 클릭 시 소비하지만 닫히지 않음
    const auto modal_id = (*mgr)->openPopup(
        OverlayKind::modal,
        OverlayPlacement{LayoutRect{100, 50, 0, 0}, LayoutSize{120, 80}, vp, false},
        false,
        focus_handle);
    CHECK(modal_id.has_value());
    const auto modal_out = (*mgr)->handlePointer(PointerAction::down, LayoutPoint{5.0, 5.0}, vp);
    CHECK(modal_out.has_value() && modal_out->consumed && !modal_out->stack_closed);
    CHECK((*mgr)->depth() == 1);
    const auto closed = (*mgr)->closeOverlay(*modal_id);
    CHECK(closed.has_value() && closed->stack_closed && closed->restore_focus == focus_handle);
}

} // namespace

int main() {
    testOverlayBoundsFlipAndClamp();
    testMenuBarSubmenuKeyboardAndFocusRestore();
    testContextMenuOutsideClickModalAndDisplayList();

    if (g_failures != 0) {
        std::cerr << "Total failures: " << g_failures << '\n';
        return 1;
    }
    std::cout << "core_overlay_contracts: PASS\n";
    return 0;
}

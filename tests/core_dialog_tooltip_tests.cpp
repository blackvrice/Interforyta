#include <graphics-ui/core/dialog_tooltip.hpp>

#include <array>
#include <cstdlib>
#include <iostream>
#include <string>

namespace {

using namespace graphics_ui::core;

int g_failures = 0;

void check(bool condition, const char* expr, int line) {
    if (!condition) {
        std::cerr << "FAIL [line " << line << "]: " << expr << '\n';
        ++g_failures;
    }
}

#define CHECK(...) check(static_cast<bool>(__VA_ARGS__), #__VA_ARGS__, __LINE__)

void testNestedModalDialogsEscFocusAndCallbackLifetime() {
    auto tree = ComponentTree::create();
    CHECK(tree.has_value());
    const std::array<ComponentSpec, 1> specs{{{std::nullopt, 1, 1, true}}};
    CHECK((*tree)->commit(specs) == 1);
    const auto snap = (*tree)->snapshot();
    CHECK(snap.has_value());
    const ComponentHandle host_focus = snap->components.front().handle;

    auto mgr_created = DialogManager::create();
    CHECK(mgr_created.has_value());
    auto& mgr = *mgr_created.value();

    // 잘못된 스펙 거부
    CHECK(!mgr.openDialog(DialogSpec{"bad", DialogModality::modal, {0, 100}}).has_value());
    CHECK(!mgr.openDialog(DialogSpec{std::string("\xFF"), DialogModality::modal, {100, 100}}).has_value());

    DialogResultKind d1_res = DialogResultKind::closed_by_host;
    std::string d1_payload;
    auto d1 = mgr.openDialog(
        DialogSpec{"Settings", DialogModality::modal, {400, 300}, true, false, host_focus},
        [&](DialogId, DialogResultKind kind, std::string_view payload) {
            d1_res = kind;
            d1_payload.assign(payload);
        });
    CHECK(d1.has_value());
    CHECK(mgr.hasActiveModal());
    CHECK(mgr.isInputBlockedFor(std::nullopt));
    CHECK(!mgr.isInputBlockedFor(*d1));

    // 중첩 모달 d2 오픈
    bool d2_cancelled = false;
    auto d2 = mgr.openDialog(
        DialogSpec{"Confirm", DialogModality::modal, {260, 140}, true, false, host_focus},
        [&](DialogId, DialogResultKind kind, std::string_view) {
            d2_cancelled = (kind == DialogResultKind::cancelled);
        });
    CHECK(d2.has_value());
    CHECK(mgr.depth() == 2);
    CHECK(mgr.isInputBlockedFor(*d1));
    CHECK(!mgr.isInputBlockedFor(*d2));

    // 바깥 포인터 클릭은 모달에 의해 차단/소비됨
    const LayoutRect viewport{0, 0, 1000, 700};
    auto ptr = mgr.handlePointer(PointerAction::down, {5, 5}, viewport);
    CHECK(ptr.has_value() && ptr->consumed && ptr->blocked_by_modal && !ptr->closed.has_value());

    // Esc로 최상위 d2만 닫힘 (d1이 남아 있으므로 restored_focus는 아직 nullopt)
    auto esc = mgr.handleKey(KeyAction::down, KeyChord{keyCode(LogicalKey::escape), KeyModifiers::none});
    CHECK(esc.has_value() && esc->consumed && esc->closed.has_value());
    CHECK(esc->closed->id == *d2 && esc->closed->result == DialogResultKind::cancelled);
    CHECK(!esc->closed->restored_focus.has_value());
    CHECK(d2_cancelled);
    CHECK(mgr.depth() == 1 && mgr.topmostDialog() == *d1);

    // d1을 accepted로 닫으면 원래 host_focus 복원
    auto c1 = mgr.closeDialog(*d1, DialogResultKind::accepted, "saved");
    CHECK(c1.has_value() && c1->restored_focus == std::optional<ComponentHandle>{host_focus});
    CHECK(d1_res == DialogResultKind::accepted && d1_payload == "saved");
    CHECK(mgr.depth() == 0 && !mgr.hasActiveModal());

    // 이미 닫힌 다이얼로그 재닫기 -> stale_handle
    auto stale = mgr.closeDialog(*d1, DialogResultKind::cancelled);
    CHECK(!stale.has_value() && stale.error() == ErrorCode::stale_handle);

    // 콜백 내부 재진입 openDialog 안전성
    std::optional<DialogId> nested_opened;
    auto d3 = mgr.openDialog(
        DialogSpec{"Parent", DialogModality::modeless, {300, 200}, true, true, std::nullopt},
        [&](DialogId, DialogResultKind, std::string_view) {
            auto opened = mgr.openDialog(DialogSpec{"FollowUp", DialogModality::modal, {200, 120}});
            if (opened) {
                nested_opened = *opened;
            }
        });
    CHECK(d3.has_value());
    CHECK(mgr.closeDialog(*d3, DialogResultKind::accepted).has_value());
    CHECK(nested_opened.has_value() && mgr.depth() == 1 && mgr.topmostDialog() == nested_opened);
}

void testTimeDrivenTooltipAndPlacement() {
    auto created = TooltipController::create();
    CHECK(created.has_value());
    auto& tip = *created.value();
    CHECK(!tip.isInteractive());
    CHECK(tip.state() == TooltipState::hidden);

    // 부정 입력 거부
    CHECK(!tip.hoverEnter(TooltipSpec{0, "bad", {10, 10, 20, 20}}, 0).has_value());
    CHECK(!tip.hoverEnter(TooltipSpec{1, "", {10, 10, 20, 20}}, 0).has_value());

    const LayoutRect viewport{0, 0, 400, 200};
    // 하단 경계 근처 앵커 -> 위쪽으로 자동 반전 + 우측 경계 클램프
    CHECK(tip.hoverEnter(
        TooltipSpec{42, "Save (Ctrl+S)", {340, 175, 50, 20}, {140, 28}, 500, 100, 6.0},
        1000).has_value());
    CHECK(tip.state() == TooltipState::pending_show);
    auto before_delay = tip.layout(viewport);
    CHECK(before_delay.has_value() && !before_delay->has_value());

    tip.advanceTime(1499);
    CHECK(tip.state() == TooltipState::pending_show);

    tip.advanceTime(1500);
    CHECK(tip.state() == TooltipState::visible);
    auto shown = tip.layout(viewport);
    CHECK(shown.has_value() && shown->has_value());
    CHECK((*shown)->owner_id == 42);
    CHECK((*shown)->flipped_above);
    CHECK(!(*shown)->interactive);
    CHECK((*shown)->bounds.x + (*shown)->bounds.width <= viewport.x + viewport.width + 1e-6);
    CHECK((*shown)->bounds.y >= viewport.y - 1e-6);

    // hide delay 검증
    tip.hoverLeave(1600);
    CHECK(tip.state() == TooltipState::pending_hide);
    tip.advanceTime(1699);
    CHECK(tip.state() == TooltipState::pending_hide);
    tip.advanceTime(1700);
    CHECK(tip.state() == TooltipState::hidden);
    auto after_hide = tip.layout(viewport);
    CHECK(after_hide.has_value() && !after_hide->has_value());
}

} // namespace

int main() {
    testNestedModalDialogsEscFocusAndCallbackLifetime();
    testTimeDrivenTooltipAndPlacement();
    if (g_failures > 0) {
        std::cerr << g_failures << " dialog/tooltip contract checks failed\n";
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}

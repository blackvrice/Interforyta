#include <graphics-ui/core/drag_drop.hpp>

#include <array>
#include <iostream>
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

DragPayload makePayload(std::string mime, std::string_view text) {
    DragPayload p;
    p.mime_type = std::move(mime);
    p.bytes.reserve(text.size());
    for (char c : text) p.bytes.push_back(static_cast<std::byte>(c));
    return p;
}

void testPointerDragMoveCopyRejectAndVisualReplay() {
    auto tree = ComponentTree::create();
    CHECK(tree.has_value());
    const std::array<ComponentSpec, 4> specs{{
        {std::nullopt, 1, 1, true}, // 0: root
        {0, 2, 10, true},           // 1: source panel
        {0, 2, 20, true},           // 2: target A (accepts text/plain)
        {0, 2, 30, true},           // 3: target B (accepts application/x-node only)
    }};
    CHECK((*tree)->commit(specs) == 1);
    const auto snap = (*tree)->snapshot();
    CHECK(snap.has_value() && snap->components.size() == 4);
    const auto src = snap->components[1].handle;
    const auto target_a = snap->components[2].handle;
    const auto target_b = snap->components[3].handle;

    auto dnd = DragDropManager::create(**tree);
    CHECK(dnd.has_value());
    CHECK((*dnd)->registerTarget({target_a, LayoutRect{100, 0, 100, 100}, {"text/plain"}, DragOperation::copy | DragOperation::move, 1, {}}).has_value());
    CHECK((*dnd)->registerTarget({target_b, LayoutRect{200, 0, 100, 100}, {"application/x-node"}, DragOperation::move, 2, {}}).has_value());

    // 잘못된 MIME / 빈 연산 거부
    CHECK((*dnd)->beginDrag(src, makePayload("", "x"), DragOperation::move, {10, 10}) == std::unexpected(ErrorCode::invalid_argument));
    CHECK((*dnd)->beginDrag(src, makePayload("text/plain", "x"), DragOperation::none, {10, 10}) == std::unexpected(ErrorCode::invalid_argument));

    // 1) Cross-panel move & payload type reject
    const auto sid = (*dnd)->beginDrag(src, makePayload("text/plain", "hello"), DragOperation::copy | DragOperation::move, {10, 10}, "hello");
    CHECK(sid.has_value() && (*dnd)->isDragging());
    // 중복 드래그 시작 거부
    CHECK((*dnd)->beginDrag(src, makePayload("text/plain", "dup"), DragOperation::move, {10, 10}) == std::unexpected(ErrorCode::busy));

    // target_b는 MIME 불일치 -> 거부(active_target 없음, operation == none)
    const auto over_b = (*dnd)->updatePointer(*sid, LayoutPoint{250, 50});
    CHECK(over_b.has_value() && !over_b->target.has_value() && over_b->operation == DragOperation::none);

    // target_a 위로 이동 -> move 협상
    const auto over_a = (*dnd)->updatePointer(*sid, LayoutPoint{150, 50});
    CHECK(over_a.has_value() && over_a->target == target_a && over_a->operation == DragOperation::move);

    // Ctrl 누른 상태 -> copy 협상
    const auto over_a_copy = (*dnd)->updatePointer(*sid, LayoutPoint{150, 50}, KeyModifiers::control);
    CHECK(over_a_copy.has_value() && over_a_copy->target == target_a && over_a_copy->operation == DragOperation::copy);

    // 시각 프리뷰 + 타깃 강조 MockRenderer 리플레이 검증
    const auto cmds = (*dnd)->buildDisplayList(LayoutSize{400, 300});
    CHECK(cmds.has_value() && !cmds->empty());
    MockRenderer renderer;
    CHECK(renderer.replay(*cmds).has_value());
    CHECK(renderer.recording()->draws().size() >= 3);

    // 드롭 커밋
    const auto committed = (*dnd)->drop(*sid);
    CHECK(committed.has_value());
    CHECK(committed->outcome == DragSessionOutcome::committed);
    CHECK(committed->source == src && committed->target == target_a && committed->operation == DragOperation::copy);
    CHECK(committed->payload.has_value() && committed->payload->mime_type == "text/plain");
    CHECK(!(*dnd)->isDragging());

    // 종료된 세션 ID 재사용 거부
    CHECK((*dnd)->drop(*sid) == std::unexpected(ErrorCode::stale_handle));
}

void testStaleSourceAndTargetUnmount() {
    auto tree = ComponentTree::create();
    CHECK(tree.has_value());
    const std::array<ComponentSpec, 3> specs{{
        {std::nullopt, 1, 1, true},
        {0, 2, 10, true}, // source
        {0, 2, 20, true}, // target
    }};
    CHECK((*tree)->commit(specs) == 1);
    const auto snap1 = (*tree)->snapshot();
    const auto src = snap1->components[1].handle;
    const auto tgt = snap1->components[2].handle;

    auto dnd = DragDropManager::create(**tree);
    CHECK(dnd.has_value());
    CHECK((*dnd)->registerTarget({tgt, LayoutRect{100, 0, 100, 100}, {"text/plain"}, DragOperation::move, 0, {}}).has_value());

    // 1) 타깃이 드래그 중 언마운트됨 -> 드롭 거부(cancelled_rejected)
    const auto sid1 = (*dnd)->beginDrag(src, makePayload("text/plain", "a"), DragOperation::move, {10, 10});
    CHECK(sid1.has_value());
    CHECK((*dnd)->updatePointer(*sid1, LayoutPoint{150, 50})->target == tgt);
    const std::array<ComponentSpec, 2> drop_tgt{{{std::nullopt, 1, 1, true}, {0, 2, 10, true}}};
    CHECK((*tree)->commit(drop_tgt) == 2);
    const auto res_unmounted_tgt = (*dnd)->drop(*sid1);
    CHECK(res_unmounted_tgt.has_value() && res_unmounted_tgt->outcome == DragSessionOutcome::cancelled_rejected);
    // 비생존 타깃 재등록 시 stale_handle 거부
    CHECK((*dnd)->registerTarget({tgt, LayoutRect{0, 0, 10, 10}, {"text/plain"}, DragOperation::move, 0, {}}) ==
          std::unexpected(ErrorCode::stale_handle));

    // 2) 소스가 드래그 중 언마운트됨 -> 자동 취소(cancelled_source_unmounted)
    const auto sid2 = (*dnd)->beginDrag(src, makePayload("text/plain", "b"), DragOperation::move, {10, 10});
    CHECK(sid2.has_value());
    const std::array<ComponentSpec, 1> drop_src{{{std::nullopt, 1, 1, true}}};
    CHECK((*tree)->commit(drop_src) == 3);
    const auto res_unmounted_src = (*dnd)->updatePointer(*sid2, LayoutPoint{50, 50});
    CHECK(res_unmounted_src.has_value() && res_unmounted_src->outcome == DragSessionOutcome::cancelled_source_unmounted);
    CHECK(!(*dnd)->isDragging());
}

void testKeyboardAlternativeDrag() {
    auto tree = ComponentTree::create();
    CHECK(tree.has_value());
    const std::array<ComponentSpec, 4> specs{{
        {std::nullopt, 1, 1, true},
        {0, 2, 10, true}, // source
        {0, 2, 20, true}, // target 1
        {0, 2, 30, true}, // target 2
    }};
    CHECK((*tree)->commit(specs) == 1);
    const auto snap = (*tree)->snapshot();
    const auto src = snap->components[1].handle;
    const auto t1 = snap->components[2].handle;
    const auto t2 = snap->components[3].handle;

    auto dnd = DragDropManager::create(**tree);
    CHECK(dnd.has_value());
    CHECK((*dnd)->registerTarget({t1, LayoutRect{0, 0, 80, 40}, {"text/plain"}, DragOperation::copy | DragOperation::move, 0, {}}).has_value());
    CHECK((*dnd)->registerTarget({t2, LayoutRect{100, 0, 80, 40}, {"text/plain"}, DragOperation::copy | DragOperation::move, 0, {}}).has_value());

    const auto sid = (*dnd)->beginKeyboardDrag(src, makePayload("text/plain", "item"), DragOperation::copy | DragOperation::move, "item");
    CHECK(sid.has_value());
    CHECK((*dnd)->visualState().active_target == t1);
    CHECK((*dnd)->visualState().effective_operation == DragOperation::move);

    // Tab -> t2로 순환, C -> copy 전환, Enter -> 커밋
    const auto step1 = (*dnd)->handleKey(*sid, KeyAction::down, KeyChord{keyCode(LogicalKey::tab), KeyModifiers::none});
    CHECK(step1.has_value() && step1->target == t2);
    const auto step2 = (*dnd)->handleKey(*sid, KeyAction::down, KeyChord{keyCode(LogicalKey::c), KeyModifiers::none});
    CHECK(step2.has_value() && step2->operation == DragOperation::copy);
    const auto commit = (*dnd)->handleKey(*sid, KeyAction::down, KeyChord{keyCode(LogicalKey::enter), KeyModifiers::none});
    CHECK(commit.has_value() && commit->outcome == DragSessionOutcome::committed &&
          commit->target == t2 && commit->operation == DragOperation::copy);

    // Esc 취소 검증
    const auto sid2 = (*dnd)->beginKeyboardDrag(src, makePayload("text/plain", "item2"), DragOperation::move, "item2");
    CHECK(sid2.has_value());
    const auto cancelled = (*dnd)->handleKey(*sid2, KeyAction::down, KeyChord{keyCode(LogicalKey::escape), KeyModifiers::none});
    CHECK(cancelled.has_value() && cancelled->outcome == DragSessionOutcome::cancelled_by_user && !(*dnd)->isDragging());
}

} // namespace

int main() {
    testPointerDragMoveCopyRejectAndVisualReplay();
    testStaleSourceAndTargetUnmount();
    testKeyboardAlternativeDrag();

    if (g_failures != 0) {
        std::cerr << "Total failures: " << g_failures << '\n';
        return 1;
    }
    std::cout << "core_drag_drop_contracts: PASS\n";
    return 0;
}

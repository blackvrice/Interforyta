#include <graphics-ui/core/semantic_tree.hpp>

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

void testSemanticGalleryNavigationModalTrapAndActions() {
    auto created = SemanticTree::create();
    CHECK(created.has_value());
    auto& tree = *created.value();

    // 부정 입력 거부
    CHECK(!tree.upsertNode({0, std::nullopt, std::nullopt, SemanticRole::window, "bad"}).has_value());
    auto missing_parent = tree.upsertNode({2, 999, std::nullopt, SemanticRole::button, "orphan"});
    CHECK(!missing_parent.has_value() && missing_parent.error() == ErrorCode::stale_handle);
    CHECK(!tree.upsertNode({1, std::nullopt, std::nullopt, SemanticRole::window, std::string("\xFF")}).has_value());

    // P12 확장 컨트롤 갤러리 트리 구축
    CHECK(tree.upsertNode({1, std::nullopt, std::nullopt, SemanticRole::window, "GraphicsUI Gallery", "", "", {0, 0, 1280, 720}}).has_value());
    // 자기 순환 거부
    CHECK(!tree.upsertNode({1, 1, std::nullopt, SemanticRole::window, "cycle"}).has_value());

    int save_invoked = 0;
    CHECK(tree.upsertNode({10, 1, std::nullopt, SemanticRole::toolbar, "Main Toolbar", "", "", {0, 0, 1280, 36}}).has_value());
    CHECK(tree.upsertNode(
        {11, 10, std::nullopt, SemanticRole::button, "Save", "", "Ctrl+S", {4, 4, 64, 28},
         SemanticState::enabled, SemanticAction::focus | SemanticAction::invoke},
        [&](SemanticNodeId, SemanticAction action) -> Result<void> {
            if (action == SemanticAction::invoke) {
                ++save_invoked;
            }
            return {};
        }).has_value());
    CHECK(tree.upsertNode(
        {12, 10, std::nullopt, SemanticRole::button, "DisabledBtn", "", "", {72, 4, 64, 28},
         SemanticState::none, SemanticAction::focus | SemanticAction::invoke}).has_value());
    CHECK(tree.upsertNode(
        {20, 1, std::nullopt, SemanticRole::tab_list, "Documents", "", "", {0, 36, 1280, 28}}).has_value());
    CHECK(tree.upsertNode(
        {21, 20, std::nullopt, SemanticRole::tab, "main.cpp", "", "", {0, 36, 120, 28},
         SemanticState::enabled | SemanticState::selected, SemanticAction::focus | SemanticAction::select | SemanticAction::close}).has_value());
    CHECK(tree.upsertNode(
        {30, 1, std::nullopt, SemanticRole::property_grid, "Inspector", "", "", {960, 64, 320, 600},
         SemanticState::enabled, SemanticAction::focus}).has_value());
    CHECK(tree.upsertNode(
        {40, 1, std::nullopt, SemanticRole::node_graph, "Shader Graph", "", "", {0, 64, 960, 600},
         SemanticState::enabled, SemanticAction::focus}).has_value());
    CHECK(tree.upsertNode(
        {50, 1, std::nullopt, SemanticRole::status_bar, "Status", "Ready", "", {0, 696, 1280, 24}}).has_value());

    // 조상 순환 참조 거부 (1 -> 10 -> 1)
    CHECK(!tree.upsertNode({1, 10, std::nullopt, SemanticRole::window, "cycle"}).has_value());

    // 포커스 순환: 비활성 노드(12)와 non-focusable(1,10,20,50) 건너뜀 -> 11 -> 21 -> 30 -> 40 -> 11
    auto f1 = tree.navigateFocus(true);
    CHECK(f1.has_value() && *f1 == std::optional<SemanticNodeId>{11});
    auto f2 = tree.navigateFocus(true);
    CHECK(f2.has_value() && *f2 == std::optional<SemanticNodeId>{21});
    auto f3 = tree.navigateFocus(false);
    CHECK(f3.has_value() && *f3 == std::optional<SemanticNodeId>{11});

    // 액션 수행 및 비활성/미지원 액션 거부
    CHECK(tree.performAction(11, SemanticAction::invoke).has_value());
    CHECK(save_invoked == 1);
    CHECK(!tree.performAction(11, SemanticAction::close).has_value());
    CHECK(!tree.performAction(12, SemanticAction::invoke).has_value());

    // 모달 다이얼로그 추가 -> 모달 서브트리로 포커스 트랩
    CHECK(tree.upsertNode(
        {100, 1, std::nullopt, SemanticRole::dialog, "Confirm Save", "", "", {440, 260, 400, 200},
         SemanticState::enabled | SemanticState::modal, SemanticAction::close}).has_value());
    CHECK(tree.upsertNode(
        {101, 100, std::nullopt, SemanticRole::button, "OK", "", "", {460, 400, 80, 32},
         SemanticState::enabled, SemanticAction::focus | SemanticAction::invoke}).has_value());
    CHECK(tree.upsertNode(
        {102, 100, std::nullopt, SemanticRole::button, "Cancel", "", "", {560, 400, 80, 32},
         SemanticState::enabled, SemanticAction::focus | SemanticAction::invoke}).has_value());

    // 모달 오픈으로 인해 모달 외부(11) 포커스 자동 해제 및 외부 포커스/액션 거부
    CHECK(!tree.focusedNode().has_value());
    CHECK(!tree.setFocus(11).has_value());
    CHECK(!tree.performAction(11, SemanticAction::invoke).has_value());

    // 모달 내부에서만 순환 (101 -> 102 -> 101)
    auto m1 = tree.navigateFocus(true);
    CHECK(m1.has_value() && *m1 == std::optional<SemanticNodeId>{101});
    auto m2 = tree.navigateFocus(true);
    CHECK(m2.has_value() && *m2 == std::optional<SemanticNodeId>{102});
    auto m3 = tree.navigateFocus(true);
    CHECK(m3.has_value() && *m3 == std::optional<SemanticNodeId>{101});

    // 결정적 스냅샷 텍스트 확인
    const std::string snap_text = tree.formatSnapshotText();
    CHECK(snap_text.find("dialog#100 \"Confirm Save\" [modal]") != std::string::npos);
    CHECK(snap_text.find("button#101 \"OK\" [focused]") != std::string::npos);

    // 모달 제거 시 자손(101, 102) 원자 삭제 및 외부 포커스 복구 허용
    CHECK(tree.removeNode(100).has_value());
    CHECK(!tree.find(101).has_value() && !tree.find(102).has_value());
    CHECK(!tree.focusedNode().has_value());
    CHECK(tree.setFocus(11).has_value());
    CHECK(tree.focusedNode() == std::optional<SemanticNodeId>{11});
}

} // namespace

int main() {
    testSemanticGalleryNavigationModalTrapAndActions();
    if (g_failures > 0) {
        std::cerr << g_failures << " semantic tree contract checks failed\n";
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}

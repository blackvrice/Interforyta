#include <graphics-ui/core/splitter_tabs.hpp>

#include <array>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <vector>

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

bool near(double a, double b, double eps = 1e-3) {
    return std::abs(a - b) <= eps;
}

void testSplitterValidationAndArrange() {
    // 잘못된 생성 인자 거부
    CHECK(!SplitterModel::create(SplitterOrientation::horizontal, {}).has_value());

    const std::array<SplitterPaneSpec, 1> zero_id{{{0, 1.0, 20.0, std::nullopt, false, false}}};
    CHECK(!SplitterModel::create(SplitterOrientation::horizontal, zero_id).has_value());

    const std::array<SplitterPaneSpec, 2> dup_id{{
        {1, 1.0, 20.0, std::nullopt, false, false},
        {1, 1.0, 20.0, std::nullopt, false, false},
    }};
    CHECK(!SplitterModel::create(SplitterOrientation::horizontal, dup_id).has_value());

    const std::array<SplitterPaneSpec, 1> bad_bounds{{{1, 1.0, 100.0, 50.0, false, false}}};
    CHECK(!SplitterModel::create(SplitterOrientation::horizontal, bad_bounds).has_value());

    const std::array<SplitterPaneSpec, 1> bad_collapsed{{{1, 1.0, 20.0, std::nullopt, false, true}}};
    CHECK(!SplitterModel::create(SplitterOrientation::horizontal, bad_collapsed).has_value());

    // 가로 3-pane min/max 제약 분배
    const std::array<SplitterPaneSpec, 3> panes{{
        {10, 1.0, 100.0, 180.0, true, false},
        {20, 3.0, 100.0, std::nullopt, false, false},
        {30, 1.0, 150.0, std::nullopt, true, false},
    }};
    auto created = SplitterModel::create(SplitterOrientation::horizontal, panes, 6.0);
    CHECK(created.has_value());
    auto& splitter = *created.value();
    CHECK(splitter.orientation() == SplitterOrientation::horizontal);
    CHECK(splitter.paneCount() == 3);

    // viewport width = 1012, handles = 2 * 6 = 12, available = 1000
    // raw weights 1:3:1 -> 200:600:200, pane0 max=180 -> clamped to 180, remaining 820 split 3:1 -> 615:205
    const LayoutRect viewport{10.0, 20.0, 1012.0, 600.0};
    auto frame = splitter.arrange(viewport);
    CHECK(frame.has_value());
    CHECK(frame->panes.size() == 3);
    CHECK(frame->handles.size() == 2);
    CHECK(near(frame->panes[0].x, 10.0));
    CHECK(near(frame->panes[0].width, 180.0));
    CHECK(near(frame->handles[0].x, 190.0));
    CHECK(near(frame->handles[0].width, 6.0));
    CHECK(near(frame->panes[1].x, 196.0));
    CHECK(near(frame->panes[1].width, 615.0));
    CHECK(near(frame->handles[1].x, 811.0));
    CHECK(near(frame->panes[2].x, 817.0));
    CHECK(near(frame->panes[2].width, 205.0));

    // 접기/펼치기 및 비접힘 패널 거부
    const auto rev0 = splitter.revision();
    auto bad_collapse = splitter.setCollapsed(20, true);
    CHECK(!bad_collapse.has_value() && bad_collapse.error() == ErrorCode::invalid_argument);
    auto unknown_collapse = splitter.setCollapsed(999, true);
    CHECK(!unknown_collapse.has_value() && unknown_collapse.error() == ErrorCode::stale_handle);
    CHECK(splitter.revision() == rev0);

    CHECK(splitter.setCollapsed(10, true).has_value());
    CHECK(splitter.revision() == rev0 + 1);
    auto collapsed_frame = splitter.arrange(viewport);
    CHECK(collapsed_frame.has_value());
    CHECK(near(collapsed_frame->panes[0].width, 0.0));
    CHECK(near(collapsed_frame->panes[1].width, 750.0));
    CHECK(near(collapsed_frame->panes[2].width, 250.0));

    // 접힌 패널 인접 핸들 드래그 거부
    CHECK(!splitter.dragHandle(0, 20.0, viewport).has_value());

    // 펼친 뒤 드래그 & min/max clamping
    CHECK(splitter.setCollapsed(10, false).has_value());
    CHECK(splitter.dragHandle(0, -1000.0, viewport).has_value());
    auto after_drag = splitter.arrange(viewport);
    CHECK(after_drag.has_value());
    CHECK(near(after_drag->panes[0].width, 100.0));

    // 키보드 리사이즈
    auto key_res = splitter.handleKey(
        0, KeyAction::down, KeyChord{keyCode(LogicalKey::right), KeyModifiers::none}, viewport, 25.0);
    CHECK(key_res.has_value() && *key_res);
    auto after_key = splitter.arrange(viewport);
    CHECK(after_key.has_value());
    CHECK(near(after_key->panes[0].width, 125.0));

    auto ignored_key = splitter.handleKey(
        0, KeyAction::down, KeyChord{keyCode(LogicalKey::up), KeyModifiers::none}, viewport, 25.0);
    CHECK(ignored_key.has_value() && !*ignored_key);

    // 세로 방향 + 저장/복원 왕복 및 손상 거부
    const std::array<SplitterPaneSpec, 2> vpanes{{
        {1, 1.0, 50.0, std::nullopt, false, false},
        {2, 3.0, 50.0, std::nullopt, false, false},
    }};
    auto vcreated = SplitterModel::create(SplitterOrientation::vertical, vpanes, 4.0);
    CHECK(vcreated.has_value());
    auto& vsplit = *vcreated.value();
    const LayoutRect vrect{0.0, 0.0, 300.0, 404.0};
    auto vframe = vsplit.arrange(vrect);
    CHECK(vframe.has_value());
    CHECK(near(vframe->panes[0].height, 100.0));
    CHECK(near(vframe->panes[1].height, 300.0));
    auto vkey = vsplit.handleKey(
        0, KeyAction::down, KeyChord{keyCode(LogicalKey::down), KeyModifiers::none}, vrect, 20.0);
    CHECK(vkey.has_value() && *vkey);
    auto vframe2 = vsplit.arrange(vrect);
    CHECK(vframe2.has_value() && near(vframe2->panes[0].height, 120.0));

    auto saved = vsplit.save();
    CHECK(saved.has_value());
    const auto saved_rev = splitter.revision();
    CHECK(splitter.restore(*saved).has_value());
    CHECK(splitter.revision() == saved_rev + 1);
    CHECK(splitter.orientation() == SplitterOrientation::vertical);
    auto restored_frame = splitter.arrange(vrect);
    CHECK(restored_frame.has_value() && near(restored_frame->panes[0].height, 120.0));

    // 손상된 스냅샷 거부 시 기존 상태 보존
    auto corrupted = *saved;
    corrupted[0] = static_cast<std::byte>('X');
    const auto before_bad_rev = splitter.revision();
    CHECK(!splitter.restore(corrupted).has_value());
    CHECK(splitter.revision() == before_bad_rev);

    auto truncated = std::span<const std::byte>(saved->data(), saved->size() - 3);
    CHECK(!splitter.restore(truncated).has_value());
    CHECK(splitter.revision() == before_bad_rev);
}

void testTabControlModel() {
    auto created = TabControlModel::create();
    CHECK(created.has_value());
    auto& tabs = *created.value();
    CHECK(tabs.tabCount() == 0);
    CHECK(!tabs.activeTab().has_value());

    // 부정 입력 거부
    CHECK(!tabs.addTab(TabItem{0, "bad", true, false, false}).has_value());
    CHECK(!tabs.addTab(TabItem{1, std::string("\xFF\xFE"), true, false, false}).has_value());

    // 일반 탭과 pinned 탭 추가 (pinned는 항상 앞에 배치)
    CHECK(tabs.addTab(TabItem{10, "main.cpp", true, false, false}, true).has_value());
    CHECK(tabs.addTab(TabItem{20, "layout.hpp", true, false, false}, false).has_value());
    CHECK(tabs.addTab(TabItem{30, "README.md", false, false, true}, false).has_value());
    CHECK(!tabs.addTab(TabItem{10, "dup", true, false, false}).has_value());

    CHECK(tabs.tabCount() == 3);
    CHECK(tabs.activeTab() == std::optional<TabId>{10});
    auto list = tabs.tabs();
    CHECK(list[0].id == 30 && list[0].pinned);
    CHECK(list[1].id == 10 && !list[1].pinned);
    CHECK(list[2].id == 20 && !list[2].pinned);

    // unpinned 탭을 pinned 영역(0)으로 재정렬 시 unpinned 시작(1)으로 clamp
    CHECK(tabs.reorderTab(20, 0).has_value());
    list = tabs.tabs();
    CHECK(list[0].id == 30);
    CHECK(list[1].id == 20);
    CHECK(list[2].id == 10);

    // pinned 전환 및 dirty 표시
    CHECK(tabs.setPinned(10, true).has_value());
    CHECK(tabs.setDirty(20, true).has_value());
    list = tabs.tabs();
    CHECK(list[0].id == 30 && list[0].pinned);
    CHECK(list[1].id == 10 && list[1].pinned);
    CHECK(list[2].id == 20 && !list[2].pinned && list[2].dirty);

    // 닫기 거부: closable == false
    const auto rev_before_refuse = tabs.revision();
    auto r1 = tabs.requestCloseTab(30);
    CHECK(r1.has_value() && r1->outcome == TabCloseOutcome::refused_not_closable);
    CHECK(tabs.tabCount() == 3 && tabs.revision() == rev_before_refuse);

    // 닫기 거부: dirty guard가 false 반환
    auto r2 = tabs.requestCloseTab(20, [](const TabItem& item) { return !item.dirty; });
    CHECK(r2.has_value() && r2->outcome == TabCloseOutcome::refused_by_guard);
    CHECK(tabs.tabCount() == 3 && tabs.revision() == rev_before_refuse);

    // 키보드 탐색 (Ctrl+Tab, Ctrl+Shift+Tab, Ctrl+W)
    CHECK(tabs.selectTab(30).has_value());
    auto k1 = tabs.handleKey(KeyAction::down, KeyChord{keyCode(LogicalKey::tab), KeyModifiers::control});
    CHECK(k1.has_value() && k1->handled && k1->active_tab == std::optional<TabId>{10});

    auto k2 = tabs.handleKey(
        KeyAction::down,
        KeyChord{keyCode(LogicalKey::tab), KeyModifiers::control | KeyModifiers::shift});
    CHECK(k2.has_value() && k2->handled && k2->active_tab == std::optional<TabId>{30});

    auto kw = tabs.handleKey(KeyAction::down, KeyChord{keyCode(LogicalKey::w), KeyModifiers::control});
    CHECK(kw.has_value() && kw->handled && kw->close_requested_tab == std::optional<TabId>{30});

    // 활성 탭 닫기 시 이웃 탭으로 자동 전환
    CHECK(tabs.selectTab(10).has_value());
    auto r3 = tabs.requestCloseTab(10);
    CHECK(r3.has_value() && r3->outcome == TabCloseOutcome::closed);
    CHECK(r3->active_tab == std::optional<TabId>{20});
    CHECK(tabs.activeTab() == std::optional<TabId>{20});

    // 저장/복원 왕복 및 손상 거부
    auto saved = tabs.save();
    CHECK(saved.has_value());

    auto other_created = TabControlModel::create();
    CHECK(other_created.has_value());
    auto& other = *other_created.value();
    CHECK(other.restore(*saved).has_value());
    CHECK(other.tabs() == tabs.tabs());
    CHECK(other.activeTab() == tabs.activeTab());

    // 손상 바이트 거부 시 상태 불변
    auto bad = *saved;
    bad.push_back(static_cast<std::byte>(0x99));
    const auto other_rev = other.revision();
    CHECK(!other.restore(bad).has_value());
    CHECK(other.revision() == other_rev);
    CHECK(other.tabs() == tabs.tabs());
}

} // namespace

int main() {
    testSplitterValidationAndArrange();
    testTabControlModel();
    if (g_failures > 0) {
        std::cerr << g_failures << " splitter/tabs contract checks failed\n";
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}

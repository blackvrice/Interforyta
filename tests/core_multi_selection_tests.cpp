#include <graphics-ui/core/multi_selection.hpp>

#include <algorithm>
#include <array>
#include <cstdint>
#include <iostream>
#include <numeric>
#include <set>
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

std::uint64_t nextRand(std::uint64_t& state) noexcept {
    auto x = (state += 0x9e3779b97f4a7c15ull);
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ull;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebull;
    return x ^ (x >> 31);
}

void testScale100kReorderFilterAndDelete() {
    constexpr std::size_t kRows = 100000;
    std::vector<ListItemKey> all_keys(kRows);
    std::iota(all_keys.begin(), all_keys.end(), ListItemKey{1});

    auto model = MultiSelectionModel::create(MultiSelectionOptions{HiddenSelectionPolicy::preserve_hidden, 50});
    CHECK(model.has_value());
    CHECK((*model)->syncProjection(all_keys, all_keys).has_value());

    // 1) 100k 행에서 [10000..60000] 범위 선택 (50,001행)
    CHECK((*model)->selectSingle(10000).has_value());
    CHECK((*model)->selectRangeTo(60000, false).has_value());
    CHECK((*model)->selectedCount() == 50001);
    CHECK((*model)->visibleSelectedCount() == 50001);
    CHECK((*model)->anchor() == ListItemKey{10000});
    CHECK((*model)->focused() == ListItemKey{60000});

    // 2) 전체 역순 재정렬 후에도 선택 집합 보존 및 가시 순서 역전 검증
    std::vector<ListItemKey> reversed(all_keys.rbegin(), all_keys.rend());
    CHECK((*model)->syncProjection(all_keys, reversed).has_value());
    CHECK((*model)->selectedCount() == 50001);
    const auto vis_sel = (*model)->selectedVisibleKeys();
    CHECK(vis_sel.has_value() && vis_sel->size() == 50001);
    if (vis_sel && !vis_sel->empty()) {
        CHECK(vis_sel->front() == ListItemKey{60000});
        CHECK(vis_sel->back() == ListItemKey{10000});
    }

    // 3) 짝수 키만 필터링 (숨겨진 홀수 선택 25,000행 보존)
    std::vector<ListItemKey> evens;
    evens.reserve(kRows / 2);
    for (const auto k : reversed) {
        if ((k & 1u) == 0) evens.push_back(k);
    }
    CHECK((*model)->syncProjection(all_keys, evens).has_value());
    CHECK((*model)->selectedCount() == 50001);
    CHECK((*model)->visibleSelectedCount() == 25001); // 10000..60000 중 짝수 25,001개

    // 4) 50,001..100,000 삭제 -> 삭제된 키(50,001..60,000 = 10,000개) 즉시 제거, 포커스(60,000)는 인접 생존 항목으로 복구
    std::vector<ListItemKey> shrunk(all_keys.begin(), all_keys.begin() + 50000);
    CHECK((*model)->syncProjection(shrunk, shrunk).has_value());
    CHECK((*model)->selectedCount() == 40001); // 10000..50000
    CHECK((*model)->visibleSelectedCount() == 40001);
    CHECK((*model)->focused().has_value() && *(*model)->focused() <= 50000);
}

void testHiddenPolicyBatchAtomicAndKeyboard() {
    const std::array<ListItemKey, 6> all{10, 20, 30, 40, 50, 60};
    const std::array<ListItemKey, 3> filtered{10, 30, 50};

    // deselect_hidden 정책 검증
    auto deselect = MultiSelectionModel::create(MultiSelectionOptions{HiddenSelectionPolicy::deselect_hidden, 2});
    CHECK(deselect.has_value());
    CHECK((*deselect)->syncProjection(all, all).has_value());
    CHECK((*deselect)->selectSingle(20).has_value());
    CHECK((*deselect)->toggle(30).has_value());
    CHECK((*deselect)->selectedCount() == 2);
    CHECK((*deselect)->syncProjection(all, filtered).has_value());
    CHECK((*deselect)->selectedCount() == 1 && (*deselect)->isSelected(30) && !(*deselect)->isSelected(20));

    // 원자적 배치 + stale_handle 거부 + 잘못된 키 롤백 검증
    const auto rev = (*deselect)->revision();
    CHECK((*deselect)->applyBatch(rev + 1, std::array{SelectionDelta{SelectionDeltaOp::add, 10}}) ==
          std::unexpected(ErrorCode::stale_handle));
    const std::array<SelectionDelta, 2> bad_batch{{
        {SelectionDeltaOp::add, 10},
        {SelectionDeltaOp::add, 999}, // 존재하지 않는 키
    }};
    CHECK((*deselect)->applyBatch(rev, bad_batch) == std::unexpected(ErrorCode::invalid_argument));
    CHECK((*deselect)->revision() == rev && !(*deselect)->isSelected(10));

    const std::array<SelectionDelta, 2> good_batch{{
        {SelectionDeltaOp::add, 10},
        {SelectionDeltaOp::toggle, 30},
    }};
    const auto next_rev = (*deselect)->applyBatch(rev, good_batch);
    CHECK(next_rev.has_value() && *next_rev == rev + 1);
    CHECK((*deselect)->isSelected(10) && !(*deselect)->isSelected(30));

    // 키보드 탐색·다중 선택 + TableView reveal 연동
    auto kb = MultiSelectionModel::create(MultiSelectionOptions{HiddenSelectionPolicy::preserve_hidden, 2});
    CHECK(kb.has_value());
    CHECK((*kb)->syncProjection(all, all).has_value());

    // Down -> 10 선택
    auto r1 = (*kb)->handleKey(KeyAction::down, KeyChord{keyCode(LogicalKey::down), KeyModifiers::none});
    CHECK(r1 && r1->handled && r1->reveal_key == ListItemKey{10} && (*kb)->isSelected(10));
    // Shift+Down -> 10, 20 선택
    auto r2 = (*kb)->handleKey(KeyAction::down, KeyChord{keyCode(LogicalKey::down), KeyModifiers::shift});
    CHECK(r2 && r2->reveal_key == ListItemKey{20} && (*kb)->selectedCount() == 2);
    // Ctrl+Down -> 포커스만 30으로 이동 (선택 유지)
    auto r3 = (*kb)->handleKey(KeyAction::down, KeyChord{keyCode(LogicalKey::down), KeyModifiers::control});
    CHECK(r3 && !r3->selection_changed && r3->focus_changed && (*kb)->focused() == ListItemKey{30} && !(*kb)->isSelected(30));
    // Ctrl+Space -> 30 토글 추가 (10, 20, 30)
    auto r4 = (*kb)->handleKey(KeyAction::down, KeyChord{keyCode(LogicalKey::space), KeyModifiers::control});
    CHECK(r4 && r4->selection_changed && (*kb)->selectedCount() == 3 && (*kb)->isSelected(30));
    // Ctrl+A -> 전체 가시 6개 선택
    auto r5 = (*kb)->handleKey(KeyAction::down, KeyChord{keyCode(LogicalKey::a), KeyModifiers::control});
    CHECK(r5 && (*kb)->selectedCount() == 6);
    // Esc -> 선택 해제
    auto r6 = (*kb)->handleKey(KeyAction::down, KeyChord{keyCode(LogicalKey::escape), KeyModifiers::none});
    CHECK(r6 && (*kb)->selectedCount() == 0);
}

void testRandomizedOracle() {
    std::uint64_t rng = 0x12061213ull;
    std::vector<ListItemKey> all_keys;
    for (ListItemKey k = 1; k <= 80; ++k) all_keys.push_back(k);
    std::vector<ListItemKey> vis_keys = all_keys;

    auto model = MultiSelectionModel::create(MultiSelectionOptions{HiddenSelectionPolicy::preserve_hidden, 10});
    CHECK(model.has_value());
    CHECK((*model)->syncProjection(all_keys, vis_keys).has_value());

    std::set<ListItemKey> oracle_sel;
    std::optional<ListItemKey> oracle_anchor;
    std::optional<ListItemKey> oracle_focus;

    for (int step = 0; step < 500; ++step) {
        const auto act = nextRand(rng) % 100;
        if (act < 25 && !vis_keys.empty()) {
            const auto k = vis_keys[nextRand(rng) % vis_keys.size()];
            CHECK((*model)->selectSingle(k).has_value());
            oracle_sel.clear();
            oracle_sel.insert(k);
            oracle_anchor = k;
            oracle_focus = k;
        } else if (act < 50 && !vis_keys.empty()) {
            const auto k = vis_keys[nextRand(rng) % vis_keys.size()];
            CHECK((*model)->toggle(k).has_value());
            if (oracle_sel.contains(k)) oracle_sel.erase(k);
            else oracle_sel.insert(k);
            oracle_anchor = k;
            oracle_focus = k;
        } else if (act < 75 && !vis_keys.empty()) {
            const std::size_t target_idx = nextRand(rng) % vis_keys.size();
            const auto target = vis_keys[target_idx];
            const bool additive = (nextRand(rng) & 1u) != 0;
            CHECK((*model)->selectRangeTo(target, additive).has_value());

            std::size_t anchor_idx = target_idx;
            ListItemKey eff_anchor = target;
            if (oracle_anchor) {
                auto it = std::find(vis_keys.begin(), vis_keys.end(), *oracle_anchor);
                if (it != vis_keys.end()) {
                    anchor_idx = static_cast<std::size_t>(it - vis_keys.begin());
                    eff_anchor = *oracle_anchor;
                }
            } else if (oracle_focus) {
                auto it = std::find(vis_keys.begin(), vis_keys.end(), *oracle_focus);
                if (it != vis_keys.end()) {
                    anchor_idx = static_cast<std::size_t>(it - vis_keys.begin());
                    eff_anchor = *oracle_focus;
                }
            }
            if (!additive) {
                for (const auto vk : vis_keys) oracle_sel.erase(vk);
            }
            const std::size_t lo = std::min(anchor_idx, target_idx);
            const std::size_t hi = std::max(anchor_idx, target_idx);
            for (std::size_t i = lo; i <= hi; ++i) oracle_sel.insert(vis_keys[i]);
            oracle_anchor = eff_anchor;
            oracle_focus = target;
        } else if (act < 85) {
            // 무작위 정렬 + 필터 변경
            vis_keys.clear();
            for (const auto k : all_keys) {
                if ((nextRand(rng) % 10) < 7) vis_keys.push_back(k);
            }
            for (std::size_t i = vis_keys.size(); i > 1; --i) {
                std::swap(vis_keys[i - 1], vis_keys[nextRand(rng) % i]);
            }
            CHECK((*model)->syncProjection(all_keys, vis_keys).has_value());
        } else if (act < 95 && all_keys.size() > 10) {
            // 1개 항목 삭제
            const std::size_t drop_idx = nextRand(rng) % all_keys.size();
            const auto dropped = all_keys[drop_idx];
            all_keys.erase(all_keys.begin() + static_cast<std::ptrdiff_t>(drop_idx));
            std::erase(vis_keys, dropped);
            oracle_sel.erase(dropped);
            if (oracle_anchor == dropped) oracle_anchor.reset();
            if (oracle_focus == dropped) {
                oracle_focus = (*model)->focused(); // syncProjection의 결정적 인접 복구 이후 동기화
            }
            CHECK((*model)->syncProjection(all_keys, vis_keys).has_value());
            oracle_focus = (*model)->focused();
        } else {
            (void)(*model)->clearSelection();
            oracle_sel.clear();
            oracle_anchor.reset();
        }

        // 매 스텝 oracle 비교
        CHECK((*model)->selectedCount() == oracle_sel.size());
        CHECK((*model)->anchor() == oracle_anchor);
        std::vector<ListItemKey> expected_vis;
        for (const auto vk : vis_keys) {
            if (oracle_sel.contains(vk)) expected_vis.push_back(vk);
            CHECK((*model)->isSelected(vk) == oracle_sel.contains(vk));
        }
        const auto got_vis = (*model)->selectedVisibleKeys();
        CHECK(got_vis.has_value() && *got_vis == expected_vis);
    }
}

} // namespace

int main() {
    testScale100kReorderFilterAndDelete();
    testHiddenPolicyBatchAtomicAndKeyboard();
    testRandomizedOracle();

    if (g_failures != 0) {
        std::cerr << "Total failures: " << g_failures << '\n';
        return 1;
    }
    std::cout << "core_multi_selection_contracts: PASS\n";
    return 0;
}

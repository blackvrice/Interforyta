#include <graphics-ui/core/component_tree.hpp>
#include <graphics-ui/core/layout.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <random>
#include <string>
#include <string_view>
#include <vector>

namespace {

using namespace graphics_ui::core;

struct SyntheticScene {
    std::unique_ptr<ComponentTree> tree;
    std::vector<ComponentSpec> specs;
    ComponentSnapshot snap;
    std::vector<LayoutNode> nodes;
    std::vector<ComponentHandle> panel_handles;
    std::vector<std::size_t> panel_indices;
    std::vector<ComponentHandle> leaf_handles;
    std::vector<std::size_t> leaf_indices;
    std::vector<double> leaf_widths;
    std::vector<double> leaf_heights;
    std::vector<std::uint64_t> leaf_revs;
};

std::unique_ptr<SyntheticScene> buildLargeTree(std::size_t panels, std::size_t leaves_per_panel, bool use_grid_for_even) {
    auto sc = std::make_unique<SyntheticScene>();
    sc->tree = *ComponentTree::create();
    const std::size_t total = 1 + panels * (1 + leaves_per_panel);
    sc->specs.reserve(total);
    sc->specs.push_back(ComponentSpec{std::nullopt, 1, 1, true});

    std::uint64_t key_seq = 2;
    for (std::size_t p = 0; p < panels; ++p) {
        const std::size_t panel_idx = sc->specs.size();
        sc->panel_indices.push_back(panel_idx);
        sc->specs.push_back(ComponentSpec{0, 2, key_seq++, true});
        for (std::size_t l = 0; l < leaves_per_panel; ++l) {
            sc->leaf_indices.push_back(sc->specs.size());
            sc->specs.push_back(ComponentSpec{panel_idx, 3, key_seq++, true});
        }
    }

    (void)sc->tree->commit(sc->specs);
    sc->snap = *sc->tree->snapshot();

    sc->nodes.reserve(total);
    sc->panel_handles.reserve(panels);
    sc->leaf_handles.reserve(panels * leaves_per_panel);
    sc->leaf_widths.reserve(panels * leaves_per_panel);
    sc->leaf_heights.reserve(panels * leaves_per_panel);
    sc->leaf_revs.reserve(panels * leaves_per_panel);

    sc->nodes.push_back(LayoutNode{
        sc->snap.components[0].handle,
        LayoutStyle{LayoutKind::column, {}, {}, {}, {8, 8, 8, 8}, 6.0},
        {},
        {},
    });

    std::size_t leaf_ord = 0;
    for (std::size_t p = 0; p < panels; ++p) {
        const std::size_t p_idx = sc->panel_indices[p];
        const auto panel_h = sc->snap.components[p_idx].handle;
        sc->panel_handles.push_back(panel_h);
        LayoutStyle ps{};
        ps.kind = (use_grid_for_even && (p % 2 == 0)) ? LayoutKind::grid : LayoutKind::row;
        ps.padding = {4, 4, 4, 4};
        ps.gap = 4.0;
        ps.grid_columns = 4;
        sc->nodes.push_back(LayoutNode{panel_h, ps, {}, {}});

        for (std::size_t l = 0; l < leaves_per_panel; ++l) {
            const std::size_t l_idx = sc->leaf_indices[leaf_ord];
            const auto leaf_h = sc->snap.components[l_idx].handle;
            sc->leaf_handles.push_back(leaf_h);
            sc->leaf_widths.push_back(40.0 + static_cast<double>((p * 7 + l * 3) % 60));
            sc->leaf_heights.push_back(20.0 + static_cast<double>((p + l) % 16));
            sc->leaf_revs.push_back(1);

            SyntheticScene* raw_sc = sc.get();
            const std::size_t captured_ord = leaf_ord;
            LayoutNode ln{};
            ln.component = leaf_h;
            ln.style.kind = LayoutKind::leaf;
            ln.style.padding = {2, 2, 2, 2};
            ln.intrinsic_revision = sc->leaf_revs[captured_ord];
            ln.intrinsic = [raw_sc, captured_ord](const LayoutConstraints& offer) -> Result<LayoutSize> {
                double w = raw_sc->leaf_widths[captured_ord];
                double h = raw_sc->leaf_heights[captured_ord];
                if (offer.width.maximum && *offer.width.maximum < w) {
                    // 제약 폭에 따라 높이가 변하는 텍스트 래핑 리프 동작 시뮬레이션.
                    h += 14.0;
                    w = *offer.width.maximum;
                }
                return LayoutSize{w, h};
            };
            sc->nodes.push_back(std::move(ln));
            ++leaf_ord;
        }
    }
    return sc;
}

bool framesEqual(const LayoutFrame& a, const LayoutFrame& b) {
    if (a.treeRevision() != b.treeRevision()) return false;
    return a.boxes().size() == b.boxes().size() &&
           std::equal(a.boxes().begin(), a.boxes().end(), b.boxes().begin());
}

bool assertMatchesReference(
    LayoutCache& cache,
    const ComponentSnapshot& snap,
    std::span<const LayoutNode> nodes,
    LayoutConstraints vp,
    std::span<const ComponentHandle> dirty,
    LayoutIncrementalStats* out_stats = nullptr) {
    const auto ref_m = measureLayout(snap, nodes, vp);
    const auto inc_m = cache.measureIncremental(snap, nodes, vp, dirty, out_stats);
    if (!ref_m || !inc_m) return false;
    const auto ref_f = arrangeLayout(*ref_m);
    const auto inc_f = arrangeLayout(*inc_m);
    if (!ref_f || !inc_f) return false;
    return framesEqual(*ref_f, *inc_f);
}

int runCorrectnessTests() {
    auto sc_ptr = buildLargeTree(16, 16, true); // 1 + 16 + 256 = 273 nodes
    auto& sc = *sc_ptr;
    LayoutCache cache;
    const LayoutConstraints vp{{0, 1280.0}, {0, 720.0}};

    // 1) 초기 호출 -> full_recompute == true & 레퍼런스 완전 일치
    LayoutIncrementalStats st{};
    if (!assertMatchesReference(cache, sc.snap, sc.nodes, vp, {}, &st) || !st.full_recompute) {
        std::cerr << "FAIL: initial full layout mismatch\n";
        return 1;
    }

    // 2) No-op 호출 -> 0 remeasured, 0 intrinsic calls, 100% 일치
    if (!assertMatchesReference(cache, sc.snap, sc.nodes, vp, {}, &st) ||
        st.full_recompute || st.remeasured_nodes != 0 || st.intrinsic_calls != 0) {
        std::cerr << "FAIL: no-op incremental layout expected 0 remeasured\n";
        return 1;
    }

    // 3) 단일 리프 변경 (dirty 힌트 제공) -> 3노드(leaf + panel + root)만 재측정
    sc.leaf_widths[10] = 115.0;
    sc.leaf_revs[10] += 1;
    sc.nodes[sc.leaf_indices[10]].intrinsic_revision = sc.leaf_revs[10];
    const ComponentHandle dirty_one[] = {sc.leaf_handles[10]};
    if (!assertMatchesReference(cache, sc.snap, sc.nodes, vp, dirty_one, &st) ||
        st.full_recompute || st.remeasured_nodes != 3 || st.intrinsic_calls != 1) {
        std::cerr << "FAIL: single leaf dirty hint expected remeasured=3, got " << st.remeasured_nodes << "\n";
        return 1;
    }

    // 4) 단일 리프 변경 (자동 감지, dirty 비움) -> 3노드만 재측정 & 레퍼런스 일치
    sc.leaf_heights[100] = 48.0;
    sc.leaf_revs[100] += 1;
    sc.nodes[sc.leaf_indices[100]].intrinsic_revision = sc.leaf_revs[100];
    if (!assertMatchesReference(cache, sc.snap, sc.nodes, vp, {}, &st) ||
        st.full_recompute || st.remeasured_nodes != 3 || st.intrinsic_calls != 1) {
        std::cerr << "FAIL: auto-detect single leaf expected remeasured=3, got " << st.remeasured_nodes << "\n";
        return 1;
    }

    // 5) 컨테이너 preferred_width 축소 -> offer 변경 자손 전파 (wrapping leaf 높이 변화) 검증
    const std::size_t panel2_idx = sc.panel_indices[2];
    sc.nodes[panel2_idx].style.preferred_width = 140.0;
    const ComponentHandle dirty_panel[] = {sc.panel_handles[2]};
    if (!assertMatchesReference(cache, sc.snap, sc.nodes, vp, dirty_panel, &st) || st.full_recompute) {
        std::cerr << "FAIL: container offer propagation mismatch\n";
        return 1;
    }

    // 6) Viewport 리사이즈 -> 자동 무효화 (full_recompute == true) & 일치
    const LayoutConstraints vp2{{0, 960.0}, {0, 600.0}};
    if (!assertMatchesReference(cache, sc.snap, sc.nodes, vp2, {}, &st) || !st.full_recompute) {
        std::cerr << "FAIL: viewport resize invalidation mismatch\n";
        return 1;
    }

    // 7) 트리 가시성 변경 (tree.revision 변경) -> 자동 무효화 & 일치
    sc.specs[sc.panel_indices[3]].visible = false;
    if (!sc.tree->commit(sc.specs)) return 1;
    sc.snap = *sc.tree->snapshot();
    if (!assertMatchesReference(cache, sc.snap, sc.nodes, vp2, {}, &st) || !st.full_recompute) {
        std::cerr << "FAIL: tree visibility invalidation mismatch\n";
        return 1;
    }

    // 8) 오류 주입(invalid style / intrinsic 실패) 시 캐시 롤백 및 후속 정상 복구 검증
    const auto saved_style = sc.nodes[sc.leaf_indices[5]].style;
    sc.nodes[sc.leaf_indices[5]].style.padding.left = -10.0;
    const ComponentHandle dirty_bad[] = {sc.leaf_handles[5]};
    const auto bad_res = cache.measureIncremental(sc.snap, sc.nodes, vp2, dirty_bad, &st);
    if (bad_res.has_value()) {
        std::cerr << "FAIL: expected invalid style rejection\n";
        return 1;
    }
    sc.nodes[sc.leaf_indices[5]].style = saved_style;
    if (!assertMatchesReference(cache, sc.snap, sc.nodes, vp2, {}, &st) || st.full_recompute) {
        std::cerr << "FAIL: cache state corrupted after rollback\n";
        return 1;
    }

    // 9) 대형 트리 (64 panels x 64 leaves = 4,161 nodes) 50회 무작위 편집 오라클 검증
    auto big_ptr = buildLargeTree(64, 64, true);
    auto& big = *big_ptr;
    LayoutCache big_cache;
    if (!assertMatchesReference(big_cache, big.snap, big.nodes, vp, {}, &st)) {
        std::cerr << "FAIL: big tree initial mismatch\n";
        return 1;
    }
    std::mt19937 rng(20261201);
    std::uniform_int_distribution<std::size_t> leaf_dist(0, big.leaf_handles.size() - 1);
    for (int step = 0; step < 50; ++step) {
        const std::size_t target = leaf_dist(rng);
        big.leaf_widths[target] = 30.0 + static_cast<double>((step * 17) % 120);
        big.leaf_heights[target] = 18.0 + static_cast<double>((step * 11) % 40);
        big.leaf_revs[target] += 1;
        big.nodes[big.leaf_indices[target]].intrinsic_revision = big.leaf_revs[target];
        const ComponentHandle d[] = {big.leaf_handles[target]};
        const bool use_hint = (step % 2 == 0);
        if (!assertMatchesReference(
                big_cache, big.snap, big.nodes, vp,
                use_hint ? std::span<const ComponentHandle>(d) : std::span<const ComponentHandle>{},
                &st)) {
            std::cerr << "FAIL: big tree oracle mismatch at step " << step << "\n";
            return 1;
        }
        if (st.full_recompute || st.remeasured_nodes != 3) {
            std::cerr << "FAIL: big tree expected incremental remeasured=3, got " << st.remeasured_nodes << "\n";
            return 1;
        }
    }

    std::cout << "core_incremental_layout_contracts PASS (big_tree_nodes=" << big.nodes.size() << ", oracle_steps=50)\n";
    return 0;
}

double percentileMs(std::vector<double> vals, double ratio) {
    if (vals.empty()) return 0.0;
    std::ranges::sort(vals);
    const std::size_t idx = std::min(vals.size() - 1, static_cast<std::size_t>(std::ceil(ratio * vals.size())) - 1);
    return vals[idx];
}

int runBenchmark(std::size_t panels, std::size_t leaves_per_panel, int warmup, int repeats, std::string_view label) {
    using Clock = std::chrono::steady_clock;
    auto sc_ptr = buildLargeTree(panels, leaves_per_panel, true);
    auto& sc = *sc_ptr;
    const LayoutConstraints vp{{0, 1280.0}, {0, 720.0}};

    LayoutCache inc_hint_cache;
    LayoutCache inc_auto_cache;

    // 캐시 프라이밍
    (void)inc_hint_cache.measureIncremental(sc.snap, sc.nodes, vp);
    (void)inc_auto_cache.measureIncremental(sc.snap, sc.nodes, vp);

    std::vector<double> full_ms, hint_ms, auto_ms, noop_ms;
    std::size_t parity_pass = 0;
    std::size_t last_remeasured = 0;

    for (int i = 0; i < warmup + repeats; ++i) {
        const std::size_t target = static_cast<std::size_t>(i * 37) % sc.leaf_handles.size();
        sc.leaf_widths[target] = 45.0 + static_cast<double>((i * 13) % 90);
        sc.leaf_heights[target] = 22.0 + static_cast<double>((i * 7) % 30);
        sc.leaf_revs[target] += 1;
        sc.nodes[sc.leaf_indices[target]].intrinsic_revision = sc.leaf_revs[target];
        const ComponentHandle dirty[] = {sc.leaf_handles[target]};

        const auto t0 = Clock::now();
        const auto m_full = measureLayout(sc.snap, sc.nodes, vp);
        const auto t1 = Clock::now();

        LayoutIncrementalStats st_hint{};
        const auto t2 = Clock::now();
        const auto m_hint = inc_hint_cache.measureIncremental(sc.snap, sc.nodes, vp, dirty, &st_hint);
        const auto t3 = Clock::now();

        LayoutIncrementalStats st_auto{};
        const auto t4 = Clock::now();
        const auto m_auto = inc_auto_cache.measureIncremental(sc.snap, sc.nodes, vp, {}, &st_auto);
        const auto t5 = Clock::now();

        LayoutIncrementalStats st_noop{};
        const auto t6 = Clock::now();
        // 변경 직후 동일 입력으로 재호출하여 순수 No-op 비용을 측정한다.
        const auto m_noop = inc_auto_cache.measureIncremental(sc.snap, sc.nodes, vp, {}, &st_noop);
        const auto t7 = Clock::now();

        if (!m_full || !m_hint || !m_auto || !m_noop || st_noop.remeasured_nodes != 0) return 1;
        // 정확성 오라클 비교 (warmed 구간)
        if (i >= warmup) {
            const auto f_full = arrangeLayout(*m_full);
            const auto f_hint = arrangeLayout(*m_hint);
            const auto f_auto = arrangeLayout(*m_auto);
            if (!f_full || !f_hint || !f_auto || !framesEqual(*f_full, *f_hint) || !framesEqual(*f_full, *f_auto)) {
                std::cerr << "FAIL: benchmark oracle mismatch at iter " << i << "\n";
                return 1;
            }
            ++parity_pass;
            last_remeasured = st_hint.remeasured_nodes;
            full_ms.push_back(std::chrono::duration<double, std::milli>(t1 - t0).count());
            hint_ms.push_back(std::chrono::duration<double, std::milli>(t3 - t2).count());
            auto_ms.push_back(std::chrono::duration<double, std::milli>(t5 - t4).count());
            noop_ms.push_back(std::chrono::duration<double, std::milli>(t7 - t6).count());
        }
    }

    const double full_p50 = percentileMs(full_ms, 0.50);
    const double hint_p50 = percentileMs(hint_ms, 0.50);
    const double auto_p50 = percentileMs(auto_ms, 0.50);
    const double noop_p50 = percentileMs(noop_ms, 0.50);
    std::cout << std::fixed << std::setprecision(4)
              << "LAYOUT_BENCH PASS scene=" << label
              << " nodes=" << sc.nodes.size()
              << " parity=" << parity_pass << "/" << repeats
              << " remeasured=" << last_remeasured
              << " full_p50_ms=" << full_p50
              << " full_p95_ms=" << percentileMs(full_ms, 0.95)
              << " hint_p50_ms=" << hint_p50
              << " hint_p95_ms=" << percentileMs(hint_ms, 0.95)
              << " auto_p50_ms=" << auto_p50
              << " auto_p95_ms=" << percentileMs(auto_ms, 0.95)
              << " noop_p50_ms=" << noop_p50
              << " speedup_hint=" << (full_p50 / std::max(0.0001, hint_p50))
              << " speedup_auto=" << (full_p50 / std::max(0.0001, auto_p50))
              << " speedup_noop=" << (full_p50 / std::max(0.0001, noop_p50)) << "\n";
    return 0;
}

} // namespace

int main(int argc, char** argv) {
    bool bench = false;
    for (int i = 1; i < argc; ++i) {
        if (std::string_view(argv[i]) == "--benchmark") bench = true;
    }
    if (bench) {
        if (runBenchmark(16, 32, 5, 30, "ide_designer_529") != 0) return 1;
        if (runBenchmark(64, 64, 5, 30, "large_tree_4161") != 0) return 1;
        if (runBenchmark(100, 100, 3, 20, "xlarge_tree_10101") != 0) return 1;
        return 0;
    }
    return runCorrectnessTests();
}

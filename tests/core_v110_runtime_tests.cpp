// Interforyta v1.1.0 Runtime Optimization Verification & Micro-Benchmark
// Tests: FrameArena (with/without Axiontela), DirtyTracker (9 dirty flags + layout skip),
// ObservableDataContext (selective notification + cycle guard), VirtualCanvasModel (1M rows).

#include <interforyta/interforyta.hpp>
#include <interforyta/core/virtual_canvas.hpp>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <iostream>
#include <memory_resource>
#include <optional>
#include <vector>

using namespace interforyta::core;

namespace {

int g_failures = 0;

void expect(bool cond, const char* msg) {
    if (!cond) {
        std::cerr << "[FAIL] " << msg << "\n";
        ++g_failures;
    }
}

double percentileUs(std::vector<double>& samples, double p) {
    if (samples.empty()) return 0.0;
    std::sort(samples.begin(), samples.end());
    const auto idx = static_cast<std::size_t>((p / 100.0) * static_cast<double>(samples.size() - 1));
    return samples[idx];
}

void testFrameArena() {
    FrameArena arena(32 * 1024);
    {
        std::pmr::vector<std::uint64_t> scratch(&arena.resource());
        scratch.reserve(1024);
        for (std::uint64_t i = 0; i < 1024; ++i) scratch.push_back(i * 3);
        expect(scratch[500] == 1500, "FrameArena pmr::vector data integrity");
    }
    const auto s1 = arena.stats();
    expect(s1.allocations >= 1, "FrameArena recorded allocations");
    expect(s1.capacity_bytes >= 32 * 1024, "FrameArena allocated initial block");
#if defined(INTERFORYTA_HAS_AXIONTELA)
    expect(s1.using_axiontela, "FrameArena must report using_axiontela=true when enabled");
#else
    expect(!s1.using_axiontela, "FrameArena must report using_axiontela=false in standalone Core");
#endif

    const auto cap_before = s1.capacity_bytes;
    for (int frame = 0; frame < 50; ++frame) {
        arena.reset();
        std::pmr::vector<double> layout_scratch(&arena.resource());
        layout_scratch.resize(2048, static_cast<double>(frame));
        expect(layout_scratch[1024] == static_cast<double>(frame), "FrameArena reused block value");
    }
    const auto s2 = arena.stats();
    expect(s2.resets == 50, "FrameArena reset count");
    expect(s2.capacity_bytes == cap_before, "FrameArena steady-state zero extra block growth");
}

void testDirtyTracker() {
    // 10,000-node tree: root(0), 100 groups(1..100), 99 leaves per group(101..10000)
    constexpr std::size_t kNodes = 10001;
    std::vector<std::optional<std::size_t>> parents(kNodes, std::nullopt);
    for (std::size_t g = 1; g <= 100; ++g) {
        parents[g] = 0;
        for (std::size_t i = 0; i < 99; ++i) {
            parents[100 + (g - 1) * 99 + i + 1] = g;
        }
    }

    DirtyTracker tracker;
    tracker.resize(kNodes);
    expect(!tracker.needsLayout() && !tracker.needsRender(), "Clean tracker needs neither layout nor render");

    // 1) Color-only style change must NOT trigger layout recalculation!
    tracker.markDirtyWithAncestors(500, DirtyFlag::style | DirtyFlag::render, parents);
    expect(!tracker.needsLayout(), "Color/style-only change must NOT invalidate layout");
    expect(tracker.needsRender(), "Color/style-only change must require render");
    expect(tracker.dirtyNodeCount() == 1, "Color-only change touches only 1 node");

    tracker.clear();
    expect(tracker.dirtyNodeCount() == 0 && !tracker.needsRender(), "Cleared tracker is empty");

    // 2) Text change must propagate Measure|Arrange to ancestors (leaf -> group -> root = 3 nodes total)
    tracker.markDirtyWithAncestors(500, DirtyFlag::text, parents);
    expect(tracker.needsLayout(), "Text change must invalidate layout");
    expect(tracker.needsRender(), "Text change must invalidate render");
    expect(tracker.dirtyNodeCount() == 3, "Text change propagates to leaf + group + root (3 nodes)");
    expect(hasAnyFlag(tracker.flagsOf(0), DirtyFlag::measure | DirtyFlag::arrange), "Root marked measure|arrange");

    std::vector<std::size_t> layout_nodes;
    tracker.collectDirtyNodes(DirtyFlag::measure, layout_nodes);
    expect(layout_nodes.size() == 3, "collectDirtyNodes returns exact 3 layout-dirty nodes");
}

void testBindingSelectiveAndCycleGuard() {
    ObservableDataContext ctx;
    int a_calls = 0;
    int b_calls = 0;
    (void)ctx.subscribe("alpha", [&](std::string_view, const StateValue&) {
        ++a_calls;
        // Re-entrant self-write must be safely blocked by in_flight_ guard.
        (void)ctx.setField("alpha", StateValue{std::int64_t{999}});
    });
    (void)ctx.subscribe("beta", [&](std::string_view, const StateValue&) {
        ++b_calls;
    });

    expect(ctx.setField("alpha", StateValue{std::int64_t{42}}), "Initial setField succeeds");
    expect(a_calls == 1, "Alpha notified exactly once despite re-entrant write");
    expect(b_calls == 0, "Unrelated binding beta must not be evaluated");
    expect(!ctx.setField("alpha", StateValue{std::int64_t{42}}), "Same-value write is no-op");
    expect(a_calls == 1, "Same-value write triggers 0 notifications");
}

void testVirtualizationOneMillionItems() {
    constexpr std::size_t kOneMillion = 1'000'000;
    auto res = VirtualCanvasModel::create(256.0);
    expect(res.has_value(), "VirtualCanvasModel::create succeeds");
    if (!res) return;

    auto& vc = **res;
    expect(vc.setRowCount(kOneMillion, 24.0).has_value(), "setRowCount(1,000,000) succeeds");
    expect(vc.setRowHeight(500'000, 48.0).has_value(), "setRowHeight(500,000, 48.0) succeeds");

    const LayoutRect region{0.0, 0.0, 800.0, 600.0};
    const LayoutSize content{800.0, vc.totalRowHeight()};
    auto frame0 = vc.realizeRows(region, 4);
    expect(frame0.has_value(), "realizeRows initial succeeds");
    if (frame0) {
        expect(!frame0->rows.empty(), "Visible row range non-empty");
        expect(frame0->rows.size() <= 40, "Only visible + overscan rows materialized out of 1,000,000");
    }

    // Scroll to middle (row ~500,000) and benchmark visible range lookup.
    std::vector<double> samples;
    samples.reserve(100);
    for (int i = 0; i < 100; ++i) {
        const auto t0 = std::chrono::steady_clock::now();
        (void)vc.scrollTo(region, LayoutPoint{0.0, (500'000.0 + static_cast<double>(i) * 10.0) * 24.0}, content);
        const auto f = vc.realizeRows(region, 4);
        const auto t1 = std::chrono::steady_clock::now();
        expect(f.has_value() && f->rows.size() <= 40, "Mid-scroll visible window bounded");
        samples.push_back(std::chrono::duration<double, std::micro>(t1 - t0).count());
    }
    std::cout << "BENCH_V110_VIRTUAL_1M_P50_US=" << percentileUs(samples, 50.0)
              << " P95_US=" << percentileUs(samples, 95.0)
              << " P99_US=" << percentileUs(samples, 99.0) << "\n";
}

void benchmarkFrameArenaVsHeap() {
    constexpr int kIters = 200;
    constexpr std::size_t kElems = 4096;

    std::vector<double> heap_us, arena_us;
    heap_us.reserve(kIters);
    arena_us.reserve(kIters);

    FrameArena arena(128 * 1024);
    // Warmup
    {
        std::pmr::vector<std::uint64_t> v(&arena.resource());
        v.resize(kElems, 1);
        arena.reset();
    }

    for (int i = 0; i < kIters; ++i) {
        {
            const auto t0 = std::chrono::steady_clock::now();
            std::vector<std::uint64_t> v1(kElems, static_cast<std::uint64_t>(i));
            std::vector<std::uint64_t> v2(kElems, static_cast<std::uint64_t>(i + 1));
            volatile std::uint64_t sink = v1[kElems - 1] + v2[kElems - 1];
            (void)sink;
            const auto t1 = std::chrono::steady_clock::now();
            heap_us.push_back(std::chrono::duration<double, std::micro>(t1 - t0).count());
        }
        {
            const auto t0 = std::chrono::steady_clock::now();
            arena.reset();
            std::pmr::vector<std::uint64_t> v1(&arena.resource());
            std::pmr::vector<std::uint64_t> v2(&arena.resource());
            v1.assign(kElems, static_cast<std::uint64_t>(i));
            v2.assign(kElems, static_cast<std::uint64_t>(i + 1));
            volatile std::uint64_t sink = v1[kElems - 1] + v2[kElems - 1];
            (void)sink;
            const auto t1 = std::chrono::steady_clock::now();
            arena_us.push_back(std::chrono::duration<double, std::micro>(t1 - t0).count());
        }
    }

    std::cout << "BENCH_V110_ARENA_AXIONTELA=" << (arena.stats().using_axiontela ? 1 : 0)
              << " HEAP_P50_US=" << percentileUs(heap_us, 50.0)
              << " ARENA_P50_US=" << percentileUs(arena_us, 50.0) << "\n";
}

} // namespace

int main() {
    testFrameArena();
    testDirtyTracker();
    testBindingSelectiveAndCycleGuard();
    testVirtualizationOneMillionItems();
    benchmarkFrameArenaVsHeap();
    if (g_failures != 0) {
        std::cerr << "core_v110_runtime_tests FAILED (" << g_failures << " failures)\n";
        return 1;
    }
    std::cout << "CORE_V110_RUNTIME_TESTS_PASS\n";
    return 0;
}

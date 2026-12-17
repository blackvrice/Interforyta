// Interforyta v1.2.0 Parallel UI Frame Pipeline & Dirty Region Tests + Worker Scalability Benchmark.

#include <interforyta/interforyta.hpp>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <iostream>
#include <string>
#include <thread>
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

UiFrameSnapshot buildSnapshot(std::uint64_t rev, std::size_t count) {
    UiFrameSnapshot snap;
    snap.frame_revision = rev;
    snap.viewport_width = 1920.0;
    snap.viewport_height = 1080.0;
    snap.dpi_scale = 1.0;
    snap.nodes.reserve(count);
    for (std::size_t i = 0; i < count; ++i) {
        UiSnapshotNode n;
        n.node_id = i + 1;
        n.bounds = LayoutRect{
            static_cast<double>((i % 100) * 18),
            static_cast<double>((i / 100) * 24),
            16.0,
            20.0
        };
        n.fill = RenderColor{
            static_cast<std::uint8_t>(i & 0xFF),
            static_cast<std::uint8_t>((i * 3) & 0xFF),
            static_cast<std::uint8_t>((i * 7) & 0xFF),
            255
        };
        if ((i % 4) == 0) {
            n.border_width = 1.0;
            n.border_color = RenderColor{200, 200, 200, 255};
        }
        if ((i % 5) == 0) {
            n.text = "Item-" + std::to_string(i);
        }
        if ((i % 16) == 0) {
            n.clip_rect = n.bounds;
        }
        n.visible = (i % 17) != 0;
        snap.nodes.push_back(std::move(n));
    }
    return snap;
}

void testOwnerThreadAndStaleRevision() {
    auto p = UiFramePipeline::create(FramePipelineConfig{2, 64, 32});
    expect(p.has_value(), "UiFramePipeline::create succeeds");
    if (!p) return;

    auto snap1 = buildSnapshot(1, 32); // below threshold -> auto sequential fallback
    auto r1 = (*p)->prepareFrame(snap1);
    expect(r1.has_value(), "Small UI sequential fallback succeeds");
    if (r1) {
        expect(!r1->timings.used_parallel, "Small UI (< threshold) automatically falls back to sequential");
    }

    // Stale revision rejection
    auto stale = (*p)->prepareFrame(snap1);
    expect(!stale.has_value() && stale.error() == ErrorCode::invalid_argument,
           "Stale frame_revision must be rejected");

    // Wrong thread rejection
    bool wrong_thread_rejected = false;
    std::thread worker([&] {
        auto snap2 = buildSnapshot(2, 32);
        auto res = (*p)->prepareFrame(snap2);
        wrong_thread_rejected = (!res.has_value() && res.error() == ErrorCode::wrong_thread);
    });
    worker.join();
    expect(wrong_thread_rejected, "Off-thread prepareFrame must return ErrorCode::wrong_thread");
}

void testDeterministicParallelEquivalenceAndScaling() {
    constexpr std::size_t kNodes = 10'000;
    auto base_snap = buildSnapshot(1, kNodes);

    auto seq_pipe = UiFramePipeline::create(FramePipelineConfig{0, 256, 256});
    expect(seq_pipe.has_value(), "Sequential pipeline create");
    auto seq_res = (*seq_pipe)->prepareFrame(base_snap);
    expect(seq_res.has_value(), "Sequential prepareFrame succeeds");
    if (!seq_res) return;

    std::cout << "BENCH_V120_10K_NODES workers=0(seq) total_us=" << seq_res->timings.total_us
              << " cmds=" << seq_res->commands.size()
              << " axiontela=" << (seq_res->timings.using_axiontela ? 1 : 0) << "\n";

    for (std::uint32_t w : {1u, 2u, 4u, 8u}) {
        auto pipe = UiFramePipeline::create(FramePipelineConfig{w, 256, 256});
        expect(pipe.has_value(), "Parallel pipeline create");
        if (!pipe) continue;

        // Warmup 1 frame + measure 5 frames
        std::vector<double> totals;
        for (std::uint64_t iter = 1; iter <= 6; ++iter) {
            base_snap.frame_revision = iter;
            auto res = (*pipe)->prepareFrame(base_snap);
            expect(res.has_value(), "Parallel prepareFrame succeeds");
            if (!res) break;
            if (iter == 1) {
                expect(res->timings.used_parallel, "10k nodes must use parallel path");
                expect(res->commands == seq_res->commands,
                       "Parallel DrawCommand output must be bit-identical to sequential output");
            } else {
                totals.push_back(res->timings.total_us);
            }
        }
        std::sort(totals.begin(), totals.end());
        const double p50 = totals.empty() ? 0.0 : totals[totals.size() / 2];
        std::cout << "BENCH_V120_10K_NODES workers=" << w << " p50_us=" << p50
                  << " axiontela=" << ((*pipe)->usingAxiontela() ? 1 : 0) << "\n";
    }
}

void testDirtyRegionTracker() {
    DirtyRegionTracker dr(4, 4.0);
    dr.reset(1920.0, 1080.0);
    dr.addDirtyRect(LayoutRect{10, 10, 50, 50});
    dr.addDirtyRect(LayoutRect{62, 10, 40, 50}); // within merge padding (4px) -> merges!
    expect(!dr.requiresFullRedraw(), "Two nearby rects should not trigger full redraw");
    expect(dr.dirtyRects().size() == 1, "Nearby rects merged into 1 rect");
    expect(dr.dirtyRects()[0].x == 10.0 && dr.dirtyRects()[0].width == 92.0, "Merged rect bounds exact");

    // Exceed max_rects -> safe full redraw fallback
    dr.addDirtyRect(LayoutRect{300, 10, 20, 20});
    dr.addDirtyRect(LayoutRect{600, 10, 20, 20});
    dr.addDirtyRect(LayoutRect{900, 10, 20, 20});
    dr.addDirtyRect(LayoutRect{1200, 10, 20, 20});
    expect(dr.requiresFullRedraw() && dr.fullRedrawReason() == FullRedrawReason::rect_budget_exceeded,
           "Exceeding rect budget falls back safely to full redraw");

    // Explicit DPI change fallback
    dr.reset(1920.0, 1080.0);
    dr.markFullRedraw(FullRedrawReason::dpi_change);
    expect(dr.requiresFullRedraw() && dr.fullRedrawReason() == FullRedrawReason::dpi_change,
           "DPI change triggers full redraw fallback");
}

} // namespace

int main() {
    testOwnerThreadAndStaleRevision();
    testDeterministicParallelEquivalenceAndScaling();
    testDirtyRegionTracker();
    if (g_failures != 0) {
        std::cerr << "core_v120_parallel_pipeline_tests FAILED (" << g_failures << " failures)\n";
        return 1;
    }
    std::cout << "CORE_V120_PARALLEL_PIPELINE_TESTS_PASS\n";
    return 0;
}

#include <graphics-ui/core/code_editor.hpp>
#include <graphics-ui/core/multi_selection.hpp>
#include <graphics-ui/core/virtual_canvas.hpp>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <psapi.h>
#endif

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
using Clock = std::chrono::steady_clock;

std::uint64_t queryWorkingSetBytes() {
#ifdef _WIN32
    PROCESS_MEMORY_COUNTERS pmc{};
    if (GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc))) {
        return static_cast<std::uint64_t>(pmc.WorkingSetSize);
    }
#endif
    return 0;
}

double percentileUs(std::vector<double> vals, double ratio) {
    if (vals.empty()) return 0.0;
    std::ranges::sort(vals);
    const std::size_t idx = std::min(vals.size() - 1, static_cast<std::size_t>(std::ceil(ratio * vals.size())) - 1);
    return vals[idx];
}

std::string buildSyntheticDocument(std::size_t target_bytes) {
    // 64바이트 고정 패턴 행(개행 포함)으로 정확하고 결정적인 UTF-8 대용량 문서를 생성한다.
    const std::string line = "int value_0001 = compute_frame_metric(idx, 1280, 720); // ok...\n";
    std::string out;
    out.reserve(target_bytes + line.size());
    while (out.size() < target_bytes) {
        out.append(line);
    }
    return out;
}

int runDocWorkload(std::size_t target_mib, int ops, bool print_bench) {
    const std::size_t target_bytes = target_mib * 1024ULL * 1024ULL;
    std::string content = buildSyntheticDocument(target_bytes);
    const std::size_t initial_bytes = content.size();

    const auto t_load0 = Clock::now();
    auto ed_res = CodeEditorModel::create(content);
    const auto t_load1 = Clock::now();
    if (!ed_res) {
        std::cerr << "FAIL: CodeEditorModel::create failed for " << target_mib << "MiB\n";
        return 1;
    }
    auto& ed = **ed_res;
    // 원본 문자열 메모리 즉시 해제하여 순수 문서 엔진 메모리만 관측한다.
    content.clear();
    content.shrink_to_fit();

    const std::size_t total_lines = ed.document().lineCount();
    const LayoutRect vp{0.0, 0.0, 1280.0, 600.0}; // line_height=20 -> 30 visible lines + overscan

    std::mt19937_64 rng(20261202ULL + target_mib);
    std::uniform_int_distribution<std::size_t> pos_dist(0, initial_bytes / 64 - 1);

    std::vector<double> edit_us, scroll_layout_us, cmd_us;
    edit_us.reserve(static_cast<std::size_t>(ops));
    scroll_layout_us.reserve(static_cast<std::size_t>(ops));
    cmd_us.reserve(static_cast<std::size_t>(ops));

    std::size_t max_realized_lines = 0;
    const std::string_view patch = "/*edit*/";

    for (int i = 0; i < ops; ++i) {
        const std::size_t byte_off = pos_dist(rng) * 64ULL;
        const auto te0 = Clock::now();
        if (!ed.setSelection(byte_off, byte_off)) return 1;
        if (!ed.insertText(patch)) return 1;
        const auto te1 = Clock::now();

        // Undo/Redo 정확성 검증 (바이트 길이 불변성)
        const std::size_t after_ins_bytes = ed.document().byteLength();
        if (after_ins_bytes != initial_bytes + patch.size()) return 1;
        const auto u = ed.undo();
        if (!u || !*u || ed.document().byteLength() != initial_bytes) return 1;

        const double scroll_y = static_cast<double>(pos_dist(rng)) * 20.0;
        const auto ts0 = Clock::now();
        if (!ed.setScrollOffset(vp, {0.0, scroll_y})) return 1;
        const auto frame = ed.layoutViewport(vp);
        const auto ts1 = Clock::now();
        if (!frame) return 1;
        max_realized_lines = std::max(max_realized_lines, frame->lines.size());
        // 100만 행 문서에서도 가시 행+overscan만 유계 실체화되어야 한다.
        if (frame->lines.size() > 64) {
            std::cerr << "FAIL: unbounded realized lines: " << frame->lines.size() << "\n";
            return 1;
        }

        const auto tc0 = Clock::now();
        const auto cmds = ed.buildClippedCommands(vp);
        const auto tc1 = Clock::now();
        if (!cmds || cmds->empty()) return 1;

        edit_us.push_back(std::chrono::duration<double, std::micro>(te1 - te0).count());
        scroll_layout_us.push_back(std::chrono::duration<double, std::micro>(ts1 - ts0).count());
        cmd_us.push_back(std::chrono::duration<double, std::micro>(tc1 - tc0).count());
    }

    const double load_ms = std::chrono::duration<double, std::milli>(t_load1 - t_load0).count();
    const double ws_mib = static_cast<double>(queryWorkingSetBytes()) / (1024.0 * 1024.0);

    if (print_bench) {
        std::cout << std::fixed << std::setprecision(2)
                  << "DOC_BENCH PASS size_mib=" << target_mib
                  << " total_lines=" << total_lines
                  << " max_realized_lines=" << max_realized_lines
                  << " load_ms=" << load_ms
                  << " edit_p50_us=" << percentileUs(edit_us, 0.50)
                  << " edit_p95_us=" << percentileUs(edit_us, 0.95)
                  << " edit_p99_us=" << percentileUs(edit_us, 0.99)
                  << " scroll_layout_p50_us=" << percentileUs(scroll_layout_us, 0.50)
                  << " scroll_layout_p99_us=" << percentileUs(scroll_layout_us, 0.99)
                  << " clipped_cmd_p50_us=" << percentileUs(cmd_us, 0.50)
                  << " ws_mib=" << ws_mib << "\n";
    }
    return 0;
}

int runDataView100kWorkload(int scroll_ops, bool print_bench) {
    constexpr std::size_t kRows = 100000;
    auto canvas_res = VirtualCanvasModel::create(256.0);
    auto sel_res = MultiSelectionModel::create({HiddenSelectionPolicy::preserve_hidden});
    if (!canvas_res || !sel_res) return 1;
    auto& canvas = **canvas_res;
    auto& sel = **sel_res;

    const auto t_init0 = Clock::now();
    if (!canvas.setRowCount(kRows, 24.0)) return 1;
    // 가변 높이 행 부여 (일부 행 36px, 일부 48px)
    for (std::size_t i = 0; i < kRows; i += 7) {
        if (!canvas.setRowHeight(i, (i % 2 == 0) ? 36.0 : 48.0)) return 1;
    }

    std::vector<ListItemKey> all_keys(kRows);
    for (std::size_t i = 0; i < kRows; ++i) all_keys[i] = static_cast<ListItemKey>(i + 1);
    if (!sel.syncProjection(all_keys, all_keys)) return 1;
    const auto t_init1 = Clock::now();

    // 100k 행 중 50,000행 범위 선택 + 역순 재정렬 + 50% 필터링 안정 키 검증
    const auto t_sel0 = Clock::now();
    if (!sel.selectSingle(all_keys[10000])) return 1;
    if (!sel.selectRangeTo(all_keys[59999])) return 1;
    const auto t_sel1 = Clock::now();
    if (sel.selectedCount() != 50000) return 1;

    std::vector<ListItemKey> filtered;
    filtered.reserve(kRows / 2);
    for (std::size_t i = kRows; i-- > 0;) {
        if (i % 2 == 0) filtered.push_back(all_keys[i]);
    }
    const auto t_flt0 = Clock::now();
    if (!sel.syncProjection(all_keys, filtered)) return 1;
    const auto t_flt1 = Clock::now();
    if (sel.selectedCount() != 50000 || sel.visibleSelectedCount() != 25000) {
        std::cerr << "FAIL: 100k selection stability mismatch\n";
        return 1;
    }

    const LayoutRect region{0.0, 0.0, 1000.0, 600.0};
    const LayoutSize content_size{1000.0, canvas.totalRowHeight()};
    std::mt19937_64 rng(2026120299ULL);
    std::uniform_real_distribution<double> y_dist(0.0, std::max(1.0, content_size.height - region.height));

    std::vector<double> scroll_realize_us, hit_us;
    scroll_realize_us.reserve(static_cast<std::size_t>(scroll_ops));
    hit_us.reserve(static_cast<std::size_t>(scroll_ops));
    std::size_t max_realized_rows = 0;

    for (int i = 0; i < scroll_ops; ++i) {
        const double y = y_dist(rng);
        const auto ts0 = Clock::now();
        if (!canvas.scrollTo(region, {0.0, y}, content_size)) return 1;
        const auto rows = canvas.realizeRows(region, 2);
        const auto ts1 = Clock::now();
        if (!rows || rows->rows.empty()) return 1;
        max_realized_rows = std::max(max_realized_rows, rows->rows.size());
        if (rows->rows.size() > 48) {
            std::cerr << "FAIL: unbounded realized rows: " << rows->rows.size() << "\n";
            return 1;
        }

        const auto th0 = Clock::now();
        const auto hit = canvas.hitTestRow(region, {200.0, 300.0});
        const auto th1 = Clock::now();
        if (!hit || !hit->has_value()) return 1;

        scroll_realize_us.push_back(std::chrono::duration<double, std::micro>(ts1 - ts0).count());
        hit_us.push_back(std::chrono::duration<double, std::micro>(th1 - th0).count());
    }

    const double ws_mib = static_cast<double>(queryWorkingSetBytes()) / (1024.0 * 1024.0);
    if (print_bench) {
        std::cout << std::fixed << std::setprecision(2)
                  << "DATAVIEW_BENCH PASS rows=" << kRows
                  << " max_realized_rows=" << max_realized_rows
                  << " init_ms=" << std::chrono::duration<double, std::milli>(t_init1 - t_init0).count()
                  << " range_select_50k_ms=" << std::chrono::duration<double, std::milli>(t_sel1 - t_sel0).count()
                  << " reverse_filter_50k_ms=" << std::chrono::duration<double, std::milli>(t_flt1 - t_flt0).count()
                  << " scroll_realize_p50_us=" << percentileUs(scroll_realize_us, 0.50)
                  << " scroll_realize_p99_us=" << percentileUs(scroll_realize_us, 0.99)
                  << " hit_p50_us=" << percentileUs(hit_us, 0.50)
                  << " hit_p99_us=" << percentileUs(hit_us, 0.99)
                  << " ws_mib=" << ws_mib << "\n";
    }
    return 0;
}

} // namespace

int main(int argc, char** argv) {
    bool benchmark = false;
    for (int i = 1; i < argc; ++i) {
        if (std::string_view(argv[i]) == "--benchmark") benchmark = true;
    }

    if (benchmark) {
        if (runDocWorkload(1, 50, true) != 0) return 1;
        if (runDocWorkload(10, 50, true) != 0) return 1;
        if (runDocWorkload(100, 50, true) != 0) return 1;
        if (runDataView100kWorkload(200, true) != 0) return 1;
        return 0;
    }

    // CTest 빠른 계약 검증 (1 MiB 문서 + 100k 행 가상화/선택 안정성)
    if (runDocWorkload(1, 15, false) != 0) return 1;
    if (runDataView100kWorkload(50, false) != 0) return 1;
    std::cout << "core_large_doc_dataview_contracts PASS (doc=1MiB, dataview_rows=100000)\n";
    return 0;
}

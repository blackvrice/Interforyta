#include <graphics-ui/core/virtual_canvas.hpp>

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <unordered_set>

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

bool near(double a, double b, double eps = 1e-4) {
    return std::abs(a - b) <= eps;
}

void test100kRowsVirtualizationAndHitOracle() {
    auto created = VirtualCanvasModel::create(256.0);
    CHECK(created.has_value());
    auto& vc = *created.value();

    // 부정 입력 거부
    CHECK(!vc.setRowCount(10, 0.0).has_value());
    CHECK(!vc.setRowCount(10, -5.0).has_value());
    CHECK(vc.setRowCount(100000, 24.0).has_value());
    CHECK(vc.rowCount() == 100000);
    CHECK(near(vc.totalRowHeight(), 2400000.0));

    // 가변 높이 적용
    CHECK(vc.setRowHeight(50000, 60.0).has_value());
    CHECK(vc.setRowHeight(50001, 40.0).has_value());
    CHECK(vc.setRowHeight(99999, 48.0).has_value());
    CHECK(!vc.setRowHeight(100000, 24.0).has_value());
    // total = 2,400,000 + 36 + 16 + 24 = 2,400,076
    CHECK(near(vc.totalRowHeight(), 2400076.0));

    const LayoutRect region{20.0, 40.0, 400.0, 480.0}; // 24px 기준 약 20행 가시
    const LayoutSize content{400.0, vc.totalRowHeight()};

    // 상단 경계 clamp (음수 스크롤 -> 0)
    CHECK(vc.scrollTo(region, {-50.0, -100.0}, content).has_value());
    CHECK(near(vc.viewport().scroll_offset.y, 0.0));

    std::size_t materialized_count = 0;
    auto top_frame = vc.realizeRows(region, 3, [&](const RealizedRow&) { ++materialized_count; });
    CHECK(top_frame.has_value());
    CHECK(top_frame->first_visible == 0);
    CHECK(top_frame->last_visible_exclusive == 20);
    CHECK(top_frame->first_realized == 0);
    CHECK(top_frame->last_realized_exclusive == 23);
    CHECK(materialized_count == 23);
    CHECK(top_frame->rows.size() == 23);

    // 중간(행 50,000, world_y = 50000 * 24 = 1,200,000) 스크롤 및 가변 높이 히트 오라클
    CHECK(vc.scrollTo(region, {0.0, 1200000.0}, content).has_value());
    materialized_count = 0;
    auto mid_frame = vc.realizeRows(region, 2, [&](const RealizedRow&) { ++materialized_count; });
    CHECK(mid_frame.has_value());
    CHECK(mid_frame->first_visible == 50000);
    CHECK(mid_frame->first_realized == 49998);
    CHECK(materialized_count == mid_frame->rows.size());
    CHECK(mid_frame->rows.size() <= (mid_frame->last_visible_exclusive - mid_frame->first_visible) + 4);

    // 행 50,000(높이 60) 내부 y=+35, 행 50,001(높이 40) 내부 y=+75 (로컬 +15) 히트 검증
    auto hit50000 = vc.hitTestRow(region, {100.0, region.y + 35.0});
    CHECK(hit50000.has_value() && hit50000->has_value());
    CHECK((*hit50000)->row_index == 50000 && near((*hit50000)->local_y, 35.0));

    auto hit50001 = vc.hitTestRow(region, {100.0, region.y + 75.0});
    CHECK(hit50001.has_value() && hit50001->has_value());
    CHECK((*hit50001)->row_index == 50001 && near((*hit50001)->local_y, 15.0));

    // 클립 영역 밖은 미스
    auto hit_outside = vc.hitTestRow(region, {100.0, region.y - 1.0});
    CHECK(hit_outside.has_value() && !hit_outside->has_value());

    // 하단 경계 clamp (초과 스크롤 -> total_height - view_h)
    CHECK(vc.scrollTo(region, {0.0, 99999999.0}, content).has_value());
    CHECK(near(vc.viewport().scroll_offset.y, vc.totalRowHeight() - region.height));
    auto bottom_hit = vc.hitTestRow(region, {100.0, region.y + region.height - 10.0});
    CHECK(bottom_hit.has_value() && bottom_hit->has_value());
    CHECK((*bottom_hit)->row_index == 99999);
}

void test10kCanvasItemsClippingAndNoHiddenMaterialization() {
    auto created = VirtualCanvasModel::create(256.0);
    CHECK(created.has_value());
    auto& vc = *created.value();

    // 10,000개 2D 아이템 배치 (일부는 visible=false 숨김)
    for (std::size_t r = 0; r < 100; ++r) {
        for (std::size_t c = 0; c < 100; ++c) {
            const CanvasItemId id = static_cast<CanvasItemId>(r * 100 + c + 1);
            const bool visible = (id % 5) != 0;
            CHECK(vc.upsertItem(CanvasItemSpec{
                id,
                LayoutRect{static_cast<double>(c) * 120.0, static_cast<double>(r) * 80.0, 100.0, 60.0},
                static_cast<std::int32_t>(id % 3),
                RenderColor{30, 120, 210, 255},
                visible,
            }).has_value());
        }
    }
    CHECK(vc.itemCount() == 10000);

    const LayoutRect region{50.0, 60.0, 640.0, 480.0};
    const LayoutSize content{12000.0, 8000.0};
    CHECK(vc.scrollTo(region, {6000.0, 4000.0}, content).has_value());

    // zoomAt 고정점 불변 검증
    const LayoutPoint anchor{region.x + 320.0, region.y + 240.0};
    auto w_before = vc.screenToWorld(region, anchor);
    CHECK(w_before.has_value());
    CHECK(vc.zoomAt(region, anchor, 1.5).has_value());
    auto w_after = vc.screenToWorld(region, anchor);
    CHECK(w_after.has_value());
    CHECK(near(w_before->x, w_after->x) && near(w_before->y, w_after->y));

    // 실체화 시 숨김 아이템(id % 5 == 0)은 절대 materialization 되지 않음
    std::unordered_set<CanvasItemId> seen_materialized;
    auto frame = vc.realizeItems(region, 32.0, [&](const RealizedCanvasItem& item) {
        CHECK((item.id % 5) != 0);
        seen_materialized.insert(item.id);
    });
    CHECK(frame.has_value());
    CHECK(!frame->items.empty() && frame->items.size() < 80);
    CHECK(frame->visited_cells > 0 && frame->visited_cells <= 20);
    CHECK(frame->skipped_hidden > 0);
    CHECK(seen_materialized.size() == frame->items.size());

    // 숨김 아이템 위 좌표는 히트되지 않음 (r=50, c=54 -> id = 5055, 5055 % 5 == 0 -> hidden)
    auto hidden_screen = vc.worldToScreen(region, {54.0 * 120.0 + 10.0, 50.0 * 80.0 + 10.0});
    CHECK(hidden_screen.has_value());
    auto hidden_hit = vc.hitTestItem(region, *hidden_screen);
    CHECK(hidden_hit.has_value() && !hidden_hit->has_value());

    // MockRenderer 클리핑 리플레이: 모든 draw의 visible_bounds가 region 내부에 엄격히 포함
    auto cmds = vc.buildClippedCommands(region, 32.0);
    CHECK(cmds.has_value());
    MockRenderer mock;
    CHECK(mock.replay(*cmds, vc.revision()).has_value());
    CHECK(!mock.recording()->draws().empty());
    for (const auto& draw : mock.recording()->draws()) {
        const auto& vb = draw.visible_bounds;
        CHECK(vb.x >= region.x - 1e-6);
        CHECK(vb.y >= region.y - 1e-6);
        CHECK(vb.x + vb.width <= region.x + region.width + 1e-6);
        CHECK(vb.y + vb.height <= region.y + region.height + 1e-6);
    }
}

} // namespace

int main() {
    test100kRowsVirtualizationAndHitOracle();
    test10kCanvasItemsClippingAndNoHiddenMaterialization();
    if (g_failures > 0) {
        std::cerr << g_failures << " virtual canvas contract checks failed\n";
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}

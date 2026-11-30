#include <graphics-ui/core/node_graph.hpp>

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

bool near(double a, double b, double eps = 1e-4) {
    return std::abs(a - b) <= eps;
}

void testPortsEdgesAndDanglingRejection() {
    CHECK(!NodeGraphModel::create(0.0).has_value());
    auto created = NodeGraphModel::create(256.0);
    CHECK(created.has_value());
    auto& g = *created.value();

    // 부정 노드 입력 거부
    CHECK(!g.addNode(GraphNodeSpec{0, "zero", {0, 0, 100, 50}, {}}).has_value());
    CHECK(!g.addNode(GraphNodeSpec{1, std::string("\xFF\xFE"), {0, 0, 100, 50}, {}}).has_value());
    CHECK(!g.addNode(GraphNodeSpec{1, "neg", {0, 0, -10, 50}, {}}).has_value());
    CHECK(!g.addNode(GraphNodeSpec{
        1, "dup_port", {0, 0, 100, 50},
        {{1, GraphPortDirection::input, "float", {0, 20}, 0},
         {1, GraphPortDirection::output, "float", {100, 20}, 0}},
    }).has_value());

    CHECK(g.addNode(GraphNodeSpec{
        1, "Source", {0, 0, 120, 60},
        {{10, GraphPortDirection::output, "float", {120, 30}, 1},
         {11, GraphPortDirection::output, "vec3", {120, 50}, 0}},
    }).has_value());
    CHECK(g.addNode(GraphNodeSpec{
        2, "Sink", {200, 0, 120, 60},
        {{20, GraphPortDirection::input, "float", {0, 30}, 0},
         {21, GraphPortDirection::input, "vec3", {0, 50}, 0},
         {22, GraphPortDirection::output, "float", {120, 30}, 0}},
    }).has_value());
    CHECK(g.addNode(GraphNodeSpec{
        3, "Sink2", {200, 100, 120, 60},
        {{30, GraphPortDirection::input, "float", {0, 30}, 0}},
    }).has_value());
    CHECK(!g.addNode(GraphNodeSpec{1, "dup", {0, 0, 10, 10}, {}}).has_value());

    const auto rev0 = g.revision();
    // Dangling node / dangling port 거부
    auto e_dangling_node = g.addEdge({1, 1, 10, 999, 20});
    CHECK(!e_dangling_node.has_value() && e_dangling_node.error() == ErrorCode::stale_handle);
    auto e_dangling_port = g.addEdge({1, 1, 10, 2, 999});
    CHECK(!e_dangling_port.has_value() && e_dangling_port.error() == ErrorCode::stale_handle);
    // Self-loop 거부
    CHECK(!g.addEdge({1, 2, 22, 2, 20}).has_value());
    // 잘못된 방향(input->output, output->output) 거부
    CHECK(!g.addEdge({1, 2, 20, 1, 10}).has_value());
    CHECK(!g.addEdge({1, 1, 10, 2, 22}).has_value());
    // 포트 타입 불일치 거부
    CHECK(!g.addEdge({1, 1, 10, 2, 21}).has_value());
    CHECK(g.revision() == rev0);

    // 정상 연결 + 중복 엣지 거부 + max_connections(1) 초과 거부
    CHECK(g.addEdge({100, 1, 10, 2, 20}).has_value());
    CHECK(g.edgeCount() == 1);
    CHECK(!g.addEdge({101, 1, 10, 2, 20}).has_value());
    CHECK(!g.addEdge({102, 1, 10, 3, 30}).has_value());

    // 노드 삭제 시 연결 엣지 원자적 정리(dangling edge 0)
    CHECK(g.removeNode(2).has_value());
    CHECK(g.nodeCount() == 2);
    CHECK(g.edgeCount() == 0);
    CHECK(!g.edge(100).has_value());
    // 이제 포트 10의 연결 수가 0이므로 Sink2로 연결 가능
    CHECK(g.addEdge({103, 1, 10, 3, 30}).has_value());
    CHECK(g.edgeCount() == 1);
}

void testViewportHitSelectionAndMove() {
    auto created = NodeGraphModel::create(128.0);
    CHECK(created.has_value());
    auto& g = *created.value();

    CHECK(g.addNode(GraphNodeSpec{
        1, "Bottom", {100, 100, 120, 60},
        {{1, GraphPortDirection::output, "any", {120, 30}, 0}},
    }).has_value());
    CHECK(g.addNode(GraphNodeSpec{
        2, "Top", {140, 120, 120, 60},
        {{1, GraphPortDirection::input, "any", {0, 30}, 0}},
    }).has_value());

    const LayoutRect region{10, 20, 800, 600};

    // 겹친 영역은 최상위 z_order(노드 2) 히트
    auto screen_overlap = g.worldToScreen(region, {150, 130});
    CHECK(screen_overlap.has_value());
    auto hit = g.hitTestNode(region, *screen_overlap);
    CHECK(hit.has_value() && *hit == std::optional<GraphNodeId>{2});

    // zoomAt 고정점 불변 검증
    const LayoutPoint anchor_screen{310, 220};
    auto world_before = g.screenToWorld(region, anchor_screen);
    CHECK(world_before.has_value());
    CHECK(g.zoomAt(region, anchor_screen, 2.0).has_value());
    auto world_after = g.screenToWorld(region, anchor_screen);
    CHECK(world_after.has_value());
    CHECK(near(world_before->x, world_after->x) && near(world_before->y, world_after->y));

    // 포트 히트 테스트 (줌 적용 상태)
    auto port_screen = g.worldToScreen(region, {140, 150});
    CHECK(port_screen.has_value());
    auto phit = g.hitTestPort(region, {port_screen->x + 3.0, port_screen->y - 2.0}, 8.0);
    CHECK(phit.has_value() && phit->has_value() && (*phit)->node_id == 2 && (*phit)->port_id == 1);
    auto pmiss = g.hitTestPort(region, {port_screen->x + 40.0, port_screen->y}, 8.0);
    CHECK(pmiss.has_value() && !pmiss->has_value());

    // 사각형 다중 선택 + 일괄 이동 + 공간 인덱스 갱신
    auto p0 = g.worldToScreen(region, {90, 90});
    auto p1 = g.worldToScreen(region, {270, 190});
    CHECK(p0.has_value() && p1.has_value());
    auto sel_count = g.selectInRect(region, {p0->x, p0->y, p1->x - p0->x, p1->y - p0->y});
    CHECK(sel_count.has_value() && *sel_count == 2);
    CHECK(g.selectedCount() == 2);

    auto moved = g.moveSelectedNodes({300.0, 200.0});
    CHECK(moved.has_value() && *moved == 2);
    // 옛 위치는 미스, 새 위치는 히트
    auto old_screen = g.worldToScreen(region, {150, 130});
    auto new_screen = g.worldToScreen(region, {450, 330});
    CHECK(old_screen.has_value() && new_screen.has_value());
    auto hit_old = g.hitTestNode(region, *old_screen);
    auto hit_new = g.hitTestNode(region, *new_screen);
    CHECK(hit_old.has_value() && !hit_old->has_value());
    CHECK(hit_new.has_value() && *hit_new == std::optional<GraphNodeId>{2});
}

void testLargeScale10kNodes19800EdgesAndPersistence() {
    constexpr std::size_t cols = 100;
    constexpr std::size_t rows = 100;
    constexpr double step_x = 180.0;
    constexpr double step_y = 110.0;
    constexpr double node_w = 132.0;
    constexpr double node_h = 64.0;

    auto created = NodeGraphModel::create(256.0);
    CHECK(created.has_value());
    auto& g = *created.value();

    for (std::size_t r = 0; r < rows; ++r) {
        for (std::size_t c = 0; c < cols; ++c) {
            const GraphNodeId id = static_cast<GraphNodeId>(r * cols + c + 1);
            GraphNodeSpec n;
            n.id = id;
            n.bounds = {static_cast<double>(c) * step_x, static_cast<double>(r) * step_y, node_w, node_h};
            n.ports.push_back(GraphPortSpec{1, GraphPortDirection::input, "flow", {0.0, node_h * 0.5}, 0});
            n.ports.push_back(GraphPortSpec{2, GraphPortDirection::output, "flow", {node_w, node_h * 0.5}, 0});
            CHECK(g.addNode(std::move(n)).has_value());
        }
    }

    GraphEdgeId next_edge = 1;
    for (std::size_t r = 0; r < rows; ++r) {
        for (std::size_t c = 0; c < cols; ++c) {
            const GraphNodeId id = static_cast<GraphNodeId>(r * cols + c + 1);
            if (c + 1 < cols) {
                CHECK(g.addEdge({next_edge++, id, 2, id + 1, 1}).has_value());
            }
            if (r + 1 < rows) {
                CHECK(g.addEdge({next_edge++, id, 2, id + cols, 1}).has_value());
            }
        }
    }

    CHECK(g.nodeCount() == 10000);
    CHECK(g.edgeCount() == 19800);

    // 1280x720 뷰포트 컬링: 전체 10k가 아닌 가시 영역만 반환
    const LayoutRect region{0, 0, 1280, 720};
    CHECK(g.panTo({9000.0, 5500.0}).has_value());
    auto frame = g.visibleFrame(region);
    CHECK(frame.has_value());
    CHECK(!frame->nodes.empty() && frame->nodes.size() < 120);
    CHECK(!frame->edges.empty() && frame->edges.size() < 300);
    CHECK(frame->visited_cells > 0 && frame->visited_cells <= 36);

    // 중앙 노드 (r=50, c=50 -> id = 5051, origin = (9000, 5500)) 히트 테스트
    auto center_screen = g.worldToScreen(region, {9050.0, 5530.0});
    CHECK(center_screen.has_value());
    auto center_hit = g.hitTestNode(region, *center_screen);
    CHECK(center_hit.has_value() && *center_hit == std::optional<GraphNodeId>{5051});
    CHECK(g.selectNode(5051).has_value());
    auto selected_frame = g.visibleFrame(region);
    CHECK(selected_frame.has_value());

    // 저장/복원 왕복 및 손상 거부
    auto bytes = g.save();
    CHECK(bytes.has_value());

    auto restored_created = NodeGraphModel::create();
    CHECK(restored_created.has_value());
    auto& restored = *restored_created.value();
    CHECK(restored.restore(*bytes).has_value());
    CHECK(restored.nodeCount() == 10000);
    CHECK(restored.edgeCount() == 19800);
    CHECK(restored.viewport() == g.viewport());
    CHECK(restored.selectedNodes() == std::vector<GraphNodeId>{5051});
    auto restored_frame = restored.visibleFrame(region);
    CHECK(restored_frame.has_value() && *restored_frame == *selected_frame);

    // 손상/잘림 스냅샷 거부 시 기존 상태 보존
    const auto rev_before = restored.revision();
    auto truncated = std::span<const std::byte>(bytes->data(), bytes->size() - 5);
    CHECK(!restored.restore(truncated).has_value());
    CHECK(restored.revision() == rev_before);
    CHECK(restored.nodeCount() == 10000);
    CHECK(restored.edgeCount() == 19800);
}

} // namespace

int main() {
    testPortsEdgesAndDanglingRejection();
    testViewportHitSelectionAndMove();
    testLargeScale10kNodes19800EdgesAndPersistence();
    if (g_failures > 0) {
        std::cerr << g_failures << " node graph contract checks failed\n";
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}

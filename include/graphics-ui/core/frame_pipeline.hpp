#pragma once

#include <graphics-ui/core/dirty_flags.hpp>
#include <graphics-ui/core/layout.hpp>
#include <graphics-ui/core/render.hpp>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace graphics_ui::core {

// 불변 프레임 스냅샷 노드 (Worker Thread는 읽기 전용으로만 접근).
struct UiSnapshotNode {
    std::uint64_t node_id{};
    LayoutRect bounds{};
    RenderColor fill{0, 0, 0, 0};
    RenderColor border_color{0, 0, 0, 0};
    double border_width{};
    std::string text;
    RenderColor text_color{255, 255, 255, 255};
    FontId font_id{1};
    double font_size{14.0};
    std::optional<LayoutRect> clip_rect;
    bool visible{true};
};

// Owner Thread가 생성해 Worker에 전달하는 읽기 전용 불변 프레임 스냅샷.
struct UiFrameSnapshot {
    std::uint64_t frame_revision{};
    double viewport_width{};
    double viewport_height{};
    double dpi_scale{1.0};
    std::vector<UiSnapshotNode> nodes;
};

enum class FullRedrawReason : std::uint8_t {
    none = 0,
    resize,
    dpi_change,
    scroll,
    overlay_or_transparency,
    device_loss_or_recovery,
    backbuffer_unpreserved,
    rect_budget_exceeded,
};

// 부분 렌더링용 Dirty Region 추적기.
// 겹치거나 인접한 사각형을 병합하고, 안전한 전체 렌더링이 필요한 조건에서는
// full_redraw=true로 자동 폴백한다.
class DirtyRegionTracker {
public:
    explicit DirtyRegionTracker(std::size_t max_rects = 16, double merge_padding = 4.0) noexcept;

    void reset(double viewport_width, double viewport_height) noexcept;
    void addDirtyRect(LayoutRect rect);
    void markFullRedraw(FullRedrawReason reason) noexcept;

    [[nodiscard]] bool requiresFullRedraw() const noexcept { return full_redraw_; }
    [[nodiscard]] FullRedrawReason fullRedrawReason() const noexcept { return reason_; }
    [[nodiscard]] const std::vector<LayoutRect>& dirtyRects() const noexcept { return rects_; }
    [[nodiscard]] LayoutRect boundingRect() const noexcept;

private:
    std::size_t max_rects_{16};
    double merge_padding_{4.0};
    double viewport_w_{0.0};
    double viewport_h_{0.0};
    bool full_redraw_{false};
    FullRedrawReason reason_{FullRedrawReason::none};
    std::vector<LayoutRect> rects_;
};

// 프레임 파이프라인 타이밍 및 실행 프로파일링 지표.
struct FramePipelineTimings {
    double prepare_us{};
    double merge_us{};
    double total_us{};
    std::uint32_t worker_count{};
    bool used_parallel{};
    bool using_axiontela{};
    std::size_t node_count{};
    std::size_t command_count{};
};

struct PreparedFrameResult {
    std::uint64_t frame_revision{};
    std::vector<RenderCommand> commands;
    FramePipelineTimings timings;
};

struct FramePipelineConfig {
    // 0이면 순차 실행, >=1이면 Persistent Worker 풀 사용.
    std::uint32_t worker_count{0};
    // 노드 수가 이 임계값 미만이면 병렬 오버헤드를 피하기 위해 자동 순차 실행.
    std::size_t parallel_threshold{256};
    // 청크당 노드 수.
    std::size_t chunk_size{128};
};

// Owner-Thread-owned UI Frame Pipeline.
// - UI Tree/State 변경은 Owner Thread가 담당하고 Worker는 불변 UiFrameSnapshot만 읽는다.
// - Persistent Worker(Axiontela JobSystem 또는 내장 스레드 풀)를 재사용해 매 프레임 스레드 생성을 피한다.
// - 최종 DrawCommand 병합은 결정적(deterministic) 순서를 유지한다.
class UiFramePipeline {
public:
    [[nodiscard]] static Result<std::unique_ptr<UiFramePipeline>> create(FramePipelineConfig config = {});

    UiFramePipeline(const UiFramePipeline&) = delete;
    UiFramePipeline& operator=(const UiFramePipeline&) = delete;
    ~UiFramePipeline() noexcept;

    // Owner Thread에서만 호출 가능. 타 스레드 호출은 ErrorCode::wrong_thread를 반환한다.
    // stale frame_revision(이전 완료 세대 이하)은 ErrorCode::invalid_argument로 거부한다.
    [[nodiscard]] Result<PreparedFrameResult> prepareFrame(const UiFrameSnapshot& snapshot);

    [[nodiscard]] std::uint32_t workerCount() const noexcept;
    [[nodiscard]] std::uint64_t lastCompletedRevision() const noexcept;
    [[nodiscard]] bool usingAxiontela() const noexcept;

private:
    struct Impl;
    explicit UiFramePipeline(std::unique_ptr<Impl> impl) noexcept;
    std::unique_ptr<Impl> impl_;
};

} // namespace graphics_ui::core

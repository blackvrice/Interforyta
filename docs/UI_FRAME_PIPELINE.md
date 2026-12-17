# Interforyta UI Frame Pipeline (v1.2.0+)

## 파이프라인 흐름

```text
Platform Input
      ↓
Owner Thread Event Dispatch
      ↓
State & Binding Update (ObservableDataContext — selective dirty key + cycle guard)
      ↓
Dirty Tree Analysis (DirtyTracker — 9 dirty flags, color-only skips layout)
      ↓
Immutable Frame Snapshot (UiFrameSnapshot — read-only, monotonic frame_revision)
      ↓
Parallel Preparation (UiFramePipeline — Persistent Worker / Axiontela JobSystem)
      ↓
Deterministic Command Merge (Owner Thread, chunk 0..N-1 exact order)
      ↓
Dirty Region Analysis (DirtyRegionTracker — rect merge + safe full redraw fallback)
      ↓
Interforyta::Renderer → Graphoryta::Core → Present / Host Submission
```

## Dirty Region 안전 폴백 규칙

`DirtyRegionTracker`는 겹치거나 근접한(`merge_padding`) 사각형을 병합해 부분 갱신 영역을 최소화하되, 다음 조건에서는 픽셀 정확성 보장을 위해 즉시 `requiresFullRedraw() == true`로 폴백한다:

- `resize` / `dpi_change` / `scroll`
- `overlay_or_transparency`
- `device_loss_or_recovery`
- `backbuffer_unpreserved`
- `rect_budget_exceeded` (`dirtyRects().size() > max_rects`)

## 프레임 메모리 수명 (`FrameArena`)

- 프레임 단위 스크래치 메모리(Layout/Dirty/Command staging)는 `FrameArena` (`axiontela::Arena` 또는 자체 선형 블록)에서 할당하고 프레임 종료 시 `reset()`으로 일괄 회수한다.
- GPU가 참조 중인 버퍼/아틀라스는 완료 Fence 확인 후에만 재사용한다.

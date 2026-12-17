# Interforyta Threading & Concurrency Model (v1.2.0+)

## Owner Thread 계약

- `ComponentTree`, `StateStore`, `InputDispatcher`, `ApplicationHost`, `UiFramePipeline`, `Renderer`는 모두 **생성 스레드(Owner Thread)**에 귀속된다.
- 살아 있는 UI Tree와 사용자 상태는 오직 Owner Thread에서만 변경한다.
- 타 스레드에서 호출 시 명시적으로 `ErrorCode::wrong_thread`를 반환하며 상태를 변경하지 않는다.

## Worker Thread 격리

- Worker Thread는 Owner Thread가 생성한 읽기 전용 불변 스냅샷(`UiFrameSnapshot`)만 참조한다.
- 각 Worker는 자신의 독립 출력 버퍼(`chunk_outputs[chunk_idx]`)에만 기록하므로 데이터 레이스나 락 경합이 없다.
- 완료 후 Owner Thread가 청크 인덱스 순(`0 .. N-1`)으로 결정적(deterministic) 병합을 수행하므로, 워커 수(0, 1, 2, 4, 8)와 무관하게 최종 `DrawCommand` 시퀀스가 비트 단위로 동일하다.

## Persistent Worker & 자동 순차 Fallback

- `INTERFORYTA_USE_AXIONTELA=ON` 빌드에서는 `axiontela::JobSystem` (Work-Stealing, Priority)을 재사용한다.
- Standalone Core(`INTERFORYTA_USE_AXIONTELA=OFF`)에서는 내장 `PersistentWorkerPool`을 사용하여 매 프레임 신규 `std::thread` 생성/종료 비용을 제거한다.
- `snapshot.nodes.size() < FramePipelineConfig::parallel_threshold` (기본 256)인 소규모 UI에서는 병렬 스케줄링 오버헤드를 피하기 위해 자동으로 순차 경로로 실행된다.

## Stale Revision & 수명 보호

- `UiFramePipeline::prepareFrame`은 `frame_revision == 0`이거나 `<= lastCompletedRevision()`인 구 세대 스냅샷을 즉시 거부한다.
- GPU 자원과 Staging/Atlas 메모리는 실제 완료 Fence 확인 이전에 재사용하지 않는다.

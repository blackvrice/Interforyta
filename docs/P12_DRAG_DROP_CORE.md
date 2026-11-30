# P12-14 — Core 범용 Drag & Drop 세션 및 Payload 협상 Portable 계약

## 범위 및 분리 사유

`P12-04`(범용 Drag & Drop)의 선행 작업인 `P11-11`이 환경 제약으로 차단되어 있으므로, [AGENTS.md](../AGENTS.md) 규칙 2.4에 따라 OS 독립 `GraphicsUI::Core` Drag & Drop 세션 계층을 독립 ID(`P12-14`)로 분리 구현·검증했다. 네이티브 OS 드래그 앤 드롭 및 크로스 창 연동은 원래 `P12-04`에 그대로 보존한다.

- 공개 헤더: [drag_drop.hpp](../include/graphics-ui/core/drag_drop.hpp)
- 구현: [drag_drop.cpp](../src/core/drag_drop.cpp)
- 단위·세대 무효화·키보드 대체·리플레이 테스트: [core_drag_drop_tests.cpp](../tests/core_drag_drop_tests.cpp)
- 설치 Core 소비자 검증: [core-consumer/main.cpp](../tests/core-consumer/main.cpp)

## 핵심 계약

1. **타입 페이로드 및 연산 협상 (`DragPayload`, `DragOperation`):**
   - 비어 있지 않은 `mime_type`과 최대 16 MiB 바이트 페이로드를 검증한다.
   - `updatePointer()`는 최상위 `z_order`의 생존·가시 타깃을 선택하고 MIME 일치·`source & target` 연산 교집합(Ctrl 시 `copy` 우선, 기본 `move` 우선)·`can_accept` 프레디케이트를 협상한다.
2. **ComponentTree 세대 검증 (`ComponentTree::resolve`):**
   - 드래그 도중 소스가 언마운트되면 즉시 세션을 자동 취소(`cancelled_source_unmounted`)한다.
   - 타깃이 언마운트되면 히트 테스트에서 제외되고 드롭 시 거부(`cancelled_rejected`)되며, 비생존 타깃 재등록 및 종료된 세션 ID 재사용은 `ErrorCode::stale_handle`을 반환한다.
3. **키보드 대체 경로 및 시각 세션 (`beginKeyboardDrag`, `handleKey`, `buildDisplayList`):**
   - `Tab`/`Shift+Tab`/방향키로 호환 타깃 순환, `C`/`M`으로 복사/이동 전환, `Enter`/`Space` 커밋, `Esc` 취소를 지원한다.
   - `buildDisplayList(viewport)`는 타깃 강조와 뷰포트 클립된 프리뷰 배지 `RenderCommand`를 생성한다(`MockRenderer` 리플레이 검증).

## 검증 결과 (2026-11-30)

- **Windows 11 MSVC 19.44 Release (`/W4 /permissive-`):** `core_*` **40/40 PASS** (`core_drag_drop_contracts` 포함, 신규 파일 경고 0), `--install --component Core` + `tests/core-consumer` **1/1 PASS**.
- **Linux Ubuntu 24.04 Docker GCC 13.3 Release (`-O2`):** `core_drag_drop_contracts` / `core_overlay_contracts` **2/2 PASS**, 설치 `core_consumer` **1/1 PASS**.
- **Linux GCC 13.3 ASan+UBSan+LSan (`-O1 -g`):** **2/2 PASS** (메모리 오류·UB·누수 0).

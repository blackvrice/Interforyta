# P12-13 — Core List/Tree/DataGrid 안정 키 다중 선택 Portable 계약

## 범위 및 분리 사유

`P12-06`(List/Tree/DataGrid 다중 선택)의 선행 작업인 `P11-11`이 환경 제약으로 차단되어 있으므로, [AGENTS.md](../AGENTS.md) 규칙 2.4에 따라 OS 독립 `GraphicsUI::Core` 안정 키 다중 선택 모델을 독립 ID(`P12-13`)로 분리 구현·검증했다. 네이티브 호스트 키보드/스크롤 실기 트레이스 수용은 원래 `P12-06`에 그대로 보존한다.

- 공개 헤더: [multi_selection.hpp](../include/graphics-ui/core/multi_selection.hpp)
- 구현: [multi_selection.cpp](../src/core/multi_selection.cpp)
- 단위·10만 행·무작위 오라클 테스트: [core_multi_selection_tests.cpp](../tests/core_multi_selection_tests.cpp)
- 설치 Core 소비자 검증: [core-consumer/main.cpp](../tests/core-consumer/main.cpp)

## 핵심 계약

1. **안정 키 기반 다중 선택 (`MultiSelectionModel`):**
   - `selected_`(해시 집합), `anchor_`, `focused_`, 단조 증가 `revision_`을 `ListItemKey` 기준으로 유지한다.
   - `syncProjection(all_model_keys, visible_ordered_keys)`는 삭제된 키를 즉시 제거하고, `focused_`가 삭제된 경우 이전 가시 위치 인접 생존 항목으로 결정적 복구하며, 일시 숨겨진 키는 `HiddenSelectionPolicy`(`preserve_hidden` / `deselect_hidden`)에 따라 처리한다.
2. **원자적 배치·Stale 개정 거부·롤백:**
   - `applyBatch(expected_revision, deltas)`는 개정 불일치 시 `ErrorCode::stale_handle`을 반환하고, 배치 내 존재하지 않는 키가 하나라도 포함되면 전체 변경을 거부(롤백)한다.
3. **범위·키보드 탐색:**
   - `selectSingle`, `toggle`, `selectRangeTo(target, additive)`, `selectAllVisible`, `clearSelection`, `handleKey`(Up/Down/Home/End/PageUp/PageDown + Shift 범위 확장 / Ctrl 포커스 이동 / Ctrl+Space 토글 / Ctrl+A / Esc)를 제공하며 `reveal_key`를 반환해 `TableView::reveal()` / `TreeView::reveal()`과 연동한다.

## 검증 결과 (2026-11-30)

- **Windows 11 MSVC 19.44 Release (`/W4 /permissive-`):** `core_*` **39/39 PASS** (`core_multi_selection_contracts` 100,000행 범위 선택·역순 재정렬·50k 필터·10k 삭제 + 500스텝 무작위 오라클 대조 포함), `--install --component Core` + `tests/core-consumer` **1/1 PASS**.
- **Linux Ubuntu 24.04 Docker GCC 13.3 Release (`-O2`):** `core_data_view_contracts` / `core_multi_selection_contracts` **2/2 PASS**, 설치 `core_consumer` **1/1 PASS**.
- **Linux GCC 13.3 ASan+UBSan+LSan (`-O1 -g`):** **2/2 PASS** (메모리 오류·UB·누수 0).

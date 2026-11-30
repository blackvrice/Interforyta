# P12-15 — Core PropertyGrid·편집 트랜잭션 및 다중 객체 Mixed Value Portable 계약

## 범위 및 분리 사유

`P12-07`(PropertyGrid·편집 transaction)의 선행 작업인 `P12-06`이 `P11-11` 환경 제약에 대기 중이므로, [AGENTS.md](../AGENTS.md) 규칙 2.4에 따라 `P12-13` 위에 올라가는 OS 독립 `GraphicsUI::Core` PropertyGrid 모델 계층을 독립 ID(`P12-15`)로 분리 구현·검증했다. 네이티브 인스펙터 샘플 수용은 원래 `P12-07`에 그대로 보존한다.

- 공개 헤더: [property_grid.hpp](../include/graphics-ui/core/property_grid.hpp)
- 구현: [property_grid.cpp](../src/core/property_grid.cpp)
- 단위·검증기·원자 롤백·Undo/Redo 테스트: [core_property_grid_tests.cpp](../tests/core_property_grid_tests.cpp)
- 설치 Core 소비자 검증: [core-consumer/main.cpp](../tests/core-consumer/main.cpp)

## 핵심 계약

1. **타입 속성 스키마 및 검증기 (`PropertySchema`, `PropertyValue`):**
   - `bool`, `int64_t`, `double`, `std::string`(유효 UTF-8 및 바이트 상한), `RenderColor` 5종 타입, `read_only`, `[min_number, max_number]`, 사용자 정의 `validator`를 사전 검증한다.
2. **다중 객체 혼합 값 (`mixed value`) 및 필터:**
   - `setSelectedTargets()`로 1~N개 대상 객체를 동시 선택하면 `rows(filter)`가 공통 값과 서로 다른 속성(`mixed = true`, `common_value = nullopt`)을 자동 계산한다.
3. **원자적 다중 쓰기·Stale 개정 거부·Undo/Redo:**
   - `applyWrites(expected_revision, writes)`는 개정 불일치 시 `ErrorCode::stale_handle`을 반환하고, 배치 내 어느 하나라도 검증 실패하면 전체 변경을 거부(롤백)해 직전 상태를 완벽히 보존한다.
   - `undo(expected_revision)` / `redo(expected_revision)`는 다중 객체에 통일 적용한 편집을 각 객체의 원래 개별 값(이전 `mixed` 상태 포함)으로 정확히 복원하며, `max_undo_entries` 상한 축출을 보장한다.

## 검증 결과 (2026-11-30)

- **Windows 11 MSVC 19.44 Release (`/W4 /permissive-`):** `core_*` **41/41 PASS** (`core_property_grid_contracts` 포함, 신규 파일 경고 0), `--install --component Core` + `tests/core-consumer` **1/1 PASS**.
- **Linux Ubuntu 24.04 Docker GCC 13.3 Release (`-O2`):** `core_property_grid_contracts` / `core_multi_selection_contracts` **2/2 PASS**, 설치 `core_consumer` **1/1 PASS**.
- **Linux GCC 13.3 ASan+UBSan+LSan (`-O1 -g`):** **2/2 PASS** (메모리 오류·UB·누수 0).

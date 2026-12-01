# P16-10: Core IDE 비의존 재사용 Designer 엔진 (GXML/GCSS 최소 패치·선택·트랜잭션·롤백) portable 계약

## 1. 목적 및 경계

- **작업 ID:** `P16-10` (원본 `P16-01` `재사용 Designer engine`의 OS·IDE 독립 `GraphicsUI::Core` 선행 분리 계약)
- **범위:**
  - `GraphicsUI::Core`에 IDE/Host/GPU 의존성이 전혀 없는 버전형 GXML/GCSS 최소 패치·선택·트랜잭션·원자적 롤백·Undo/Redo 엔진 `DesignerEngine` (`include/graphics-ui/core/designer_engine.hpp`, `src/core/designer_engine.cpp`)을 구현.
  - 원본 `P16-01`은 기존 `tools/gxml_designer` 및 VS Code 패치 코퍼스와의 통합·대조 수용 기준을 보존한 채 `planned` 상태를 유지하고 `P16-10`을 선행 조건으로 연결.

## 2. 구현 요약

- **IDE 비의존 아키텍처:**
  - `designer_engine.hpp`는 오직 `<graphics-ui/core/core.hpp>`와 표준 C++23 헤더만 포함하며, 설치된 `GraphicsUI::Core` 소비자가 IDE 계층 없이 독립적으로 소비할 수 있다.
- **최소 범위 GXML/GCSS 소스 패치 (`setAttribute`, `setStyleProperty`, `applyPatches`):**
  - `loadDocument`는 주석(`<!-- -->`)과 처리 명령(`<? ?>`)을 보존한 채 GXML 태그 균형·중복 `id`를 검증하고 노드 바이트 스팬(`DesignerNodeSpan`)과 부모-자식 관계를 색인한다.
  - `setAttribute`는 대상 노드의 시작 태그 내부에서 기존 속성 값만 교체하거나 닫는 `>`/`/>`(및 기존 공백) 직전에 최소 삽입 패치(`DesignerTextPatch`)를 생성해 주석·들여쓰기·나머지 바이트를 100% 보존한다.
  - `setStyleProperty`는 GCSS 주석(`/* */`)을 무시하고 대상 선택자 블록 내부의 선언 값만 최소 교체하거나 블록 끝/문서 끝에 최소 삽입한다.
- **버전형 트랜잭션·원자적 롤백·Undo/Redo (`undo`, `redo`):**
  - `expected_revision != revision()` 및 미존재 노드 ID는 `ErrorCode::stale_handle`로 거부한다.
  - 겹치는 패치 구간, UTF-8 멀티바이트 경계 위반, 태그 균형 붕괴, 중복 ID 생성 또는 외부 `CandidateValidator` 실패 시 `gxml`/`gcss`/`revision`/`selectedIds`를 단 1바이트도 변경하지 않고 원자적으로 롤백한다.
  - `undo`/`redo`는 선택 상태까지 포함해 라운드트립 복원하며, 타 스레드 호출은 `ErrorCode::wrong_thread`로 거부한다.

## 3. 검증 증거 (2026-12-01)

| 환경 | 명령 / 대상 | 결과 |
| --- | --- | --- |
| Windows MSVC 19.44 Release (`out/p13-02-win`) | `ctest --test-dir out/p13-02-win --output-on-failure -R "^(core_\|gxml_schema_extension_contracts$\|gxml_templates_resources_contracts$\|gxml_incremental_aot_contracts$\|gxml_lsp_sourcemap_contracts$)"` | **67/67 PASS** (`core_designer_engine_contracts` 포함) |
| Windows MSVC 19.44 설치 소비자 (`out/p16-10-win-install` → `out/p16-10-win-consumer`) | `find_package(GraphicsUI)` + `core_consumer.exe` (`designer_engine.hpp` 독립 스모크 포함) | **1/1 PASS** |
| Linux Docker GCC 13.3.0 Release / ASan+UBSan+LSan | Docker Desktop Linux 엔진 데몬 확인 (`docker info`) | **미실행** (로컬 Docker Desktop 미실행 상태; 향후 Docker 기동 시 교차 검증 대상) |

## 4. 한계 및 후속 (`P16-01`)

- 본 작업은 `GraphicsUI::Core`의 IDE 비의존 `DesignerEngine` 최소 패치·트랜잭션·롤백 계약에 한정된다.
- 기존 `tools/gxml_designer` 및 VS Code 패치 코퍼스와의 회귀 대조·통합은 `P16-01`의 잔여 수용 기준으로 유지된다.

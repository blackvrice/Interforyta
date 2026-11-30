# P14-13: Core 바인딩/커맨드 맵·반응형 브레이크포인트 및 Anchor 레이아웃 확장 portable 계약

## 1. 목적 및 경계

- **작업 ID:** `P14-13` (원본 `P14-05` `Binding/event/command/responsive layout`의 OS·GPU 독립 Core 계층 분리 계약)
- **범위:**
  - `GraphicsUI::Core` `DocumentStyle` / `DocumentRule` / `DocumentSession`에 반응형 브레이크포인트(`min_width`, `max_width`), 반응형 레이아웃 전환(`horizontal`, `grid_columns`), `DocumentAnchor` 엣지 고정·스트레치 배치, 타입 안전 배치 바인딩 원자적 롤백(`applyBindings`), 이름 기반 커맨드 실행(`invokeCommand`, `invokeEditCommand`)을 추가 (`include/graphics-ui/core/document.hpp`, `src/core/document.cpp`).
  - 원본 `P14-05`는 `P14-02`/`P14-03` 네이티브 통합 및 GXML 컴파일러 반응형 규칙 수용 기준을 보존한 채 `planned` 상태를 유지하고 `P14-13`을 선행 조건으로 연결.

## 2. 구현 요약

- **반응형 브레이크포인트(`DocumentRule::min_width`, `max_width`):**
  - `validateDocument`에서 음수/비유한 너비 및 `min_width > max_width` 규칙을 `ErrorCode::invalid_argument`로 거부한다.
  - `DocumentSession::render(offer)`가 현재 뷰포트 너비(`activeBreakpointWidth()`)를 기준으로 활성 규칙만 병합해 `StackPanel`/`FlexPanel`/`Splitter` 방향(`horizontal`)과 `Grid` 열 수(`grid_columns`) 및 크기 스타일을 즉시 재배치한다.
- **Anchor 레이아웃 확장 결정 및 구현(`DocumentAnchor`):**
  - 부모 콘텐츠 영역(패딩 제외)을 기준으로 `left`/`top`/`right`/`bottom` 엣지 고정 및 양쪽 지정(`left+right`, `top+bottom`) 스트레치를 계산한다.
  - `resolvedBounds(id)`로 Anchor가 반영된 최종 노드 `LayoutRect`를 조회하며, 뷰포트 변경에 따른 부모 크기 변화 시 Anchor 자식 좌표·크기가 반응형으로 함께 갱신된다.
- **타입 바인딩 롤백 및 커맨드 맵:**
  - `applyBindings`는 모든 필드 존재·쓰기 가능(`!computed`)·중복 키를 사전 검증한 뒤 `StateStore::transact`로 원자 커밋한다. 타입 불일치, 읽기 전용 computed 필드, 미존재 필드, validator 거부 시 전체 배치가 롤백되어 이전 값과 revision이 보존된다.
  - `invokeCommand` / `invokeEditCommand`는 미존재 커맨드나 시그니처 불일치(Invoke ↔ Edit)를 `ErrorCode::invalid_argument`로 거부한다.

## 3. 검증 증거 (2026-11-30)

| 환경 | 명령 / 대상 | 결과 |
| --- | --- | --- |
| Windows MSVC 19.44 Release (`out/p13-02-win`) | `ctest --test-dir out/p13-02-win --output-on-failure -R "^(core_\|gxml_schema_extension_contracts$\|gxml_templates_resources_contracts$)"` | **56/56 PASS** (`core_document_responsive_binding_contracts` 포함) |
| Windows MSVC 19.44 설치 소비자 (`out/p14-13-win-install` → `out/p14-13-win-consumer`) | `find_package(GraphicsUI)` + `core_consumer.exe` (`activeBreakpointWidth()`/`resolvedBounds()` 스모크 포함) | **1/1 PASS** |
| Linux Docker GCC 13.3.0 Release (`-O2 -j4`, `--network none`) | `ctest -R "^(core_document_responsive_binding_contracts\|core_document_input_portability_contracts)$"` + 설치 `core_consumer` | **2/2 PASS + 소비자 1/1 PASS** (새 코드 경고 0) |
| Linux Docker GCC 13.3.0 ASan+UBSan+LSan (`-O0 -g -j2`, `--network none`) | `ctest -R "^(core_document_responsive_binding_contracts\|core_document_input_portability_contracts)$"` | **2/2 PASS** (누수·UB 0) |

## 4. 한계 및 후속 (`P14-05`)

- 본 작업은 헤드리스/포터블 `GraphicsUI::Core` `DocumentSession` 반응형 브레이크포인트·Anchor·바인딩 롤백·커맨드 맵 계약에 한정된다.
- GCSS `@media` 문법 파싱 통합 및 `P14-02`/`P14-03` 네이티브 환경에서의 동일 모델 C++/GXML 반응형 프레임 대조는 `P14-05`의 잔여 수용 기준으로 유지된다.

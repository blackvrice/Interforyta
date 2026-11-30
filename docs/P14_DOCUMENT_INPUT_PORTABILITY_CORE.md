# P14-12: Core DocumentSession 입력·포커스·IME·클립보드·스크롤 포터빌리티 계약

## 1. 목적 및 경계

- **작업 ID:** `P14-12` (원본 `P14-04` `DocumentSession input/portability`의 OS·GPU 독립 Core 계층 분리 계약)
- **범위:**
  - `GraphicsUI::Core` `DocumentSession` 및 `DocumentHost`에 포커스 조회/설정/순환 이동(`focus`, `focusedId`, `setFocus`, `moveFocus`), 캐럿/선택 조회/설정(`selection`, `setSelection`), 실제 호스트 클립보드 콜백(`DocumentHost::read_clipboard`, `write_clipboard`), 포커스 연동 격리 IME 조합(`beginComposition`, `updateComposition`, `commitComposition`, `cancelComposition`, `composition`), 휠/스크롤 오프셋 관리(`scroll`, `scrollOffset`, `setScrollOffset`)를 추가 (`include/graphics-ui/core/document.hpp`, `src/core/document.cpp`).
  - 원본 `P14-04`는 실제 네이티브 혼합 호스트 예제 및 `P13-03`/`P14-03` 통합 수용 기준을 보존한 채 `planned` 상태를 유지하고 `P14-12`를 선행 조건으로 연결.

## 2. 구현 요약

- **실제 호스트 클립보드 연동:** `DocumentHost::read_clipboard` / `write_clipboard`를 `TextEditCallbacks`로 전달해 `TextEditAction::copy` / `cut` / `paste`가 호스트 클립보드와 직접 연동된다.
- **포커스 및 캐럿/선택 가드:**
  - `focus()`, `focusedId()`, `setFocus()`, `moveFocus()`로 포커스 상태를 조회·제어한다.
  - `selection()`, `setSelection()`은 UTF-8 확장 그래핌 경계를 검증하며 비포커스/미존재 ID 접근을 `ErrorCode::stale_handle`로 거부한다.
- **IME 조합(preedit) 격리 및 stale edit 가드:**
  - `updateComposition`은 유효 UTF-8과 그래핌 경계를 검증하며 조합 텍스트를 `StateStore` 모델 및 Undo 히스토리와 완전히 격리한다.
  - `commitComposition`만 `TextInput::edit(replace_selection)` 경로로 모델과 Undo에 원자적으로 반영하고, `cancelComposition`은 모델/Undo를 변경하지 않는다.
  - 포커스 이동·언마운트 발생 시 기존 조합 토큰은 자동 무효화되어 이후 `updateComposition`/`commitComposition`/`cancelComposition`이 `ErrorCode::stale_handle`로 거부된다.
- **휠/스크롤 및 parity:**
  - `scroll(point, delta_x, delta_y)`는 히트 노드에서 스크롤 가능한(콘텐츠 > 뷰포트) 가장 가까운 컨테이너를 찾아 `[0, max(0, content - viewport)]` 범위로 클램프하고, `NaN`/무한대 델타를 `ErrorCode::invalid_argument`로 거부한다.
  - 독립 `DocumentSession::create`와 외부 호스트 `DocumentSession::mount`에서 동일한 포커스·클립보드·IME·스크롤 시퀀스의 100% parity를 검증했다.

## 3. 검증 증거 (2026-11-30)

| 환경 | 명령 / 대상 | 결과 |
| --- | --- | --- |
| Windows MSVC 19.44 Release (`out/p13-02-win`) | `ctest --test-dir out/p13-02-win --output-on-failure -R "^(core_\|gxml_schema_extension_contracts$\|gxml_templates_resources_contracts$)"` | **55/55 PASS** (`core_document_input_portability_contracts` 포함) |
| Windows MSVC 19.44 설치 소비자 (`out/p14-12-win-install` → `out/p14-12-win-consumer`) | `find_package(GraphicsUI)` + `core_consumer.exe` (`focus()`/`scrollOffset()` 스모크 포함) | **1/1 PASS** |
| Linux Docker GCC 13.3.0 Release (`-O2 -j4`, `--network none`) | `ctest -R "^(core_document_input_portability_contracts\|core_document_mount_contracts)$"` + 설치 `core_consumer` | **2/2 PASS + 소비자 1/1 PASS** (새 코드 경고 0) |
| Linux Docker GCC 13.3.0 ASan+UBSan+LSan (`-O0 -g -j2`, `--network none`) | `ctest -R "^(core_document_input_portability_contracts\|core_document_mount_contracts)$"` | **2/2 PASS** (누수·UB 0) |

## 4. 한계 및 후속 (`P14-04`)

- 본 작업은 헤드리스/포터블 `GraphicsUI::Core` 입력 계약과 독립 ↔ 외부 호스트 parity에 한정된다.
- 실제 OS 네이티브 혼합 호스트 예제 및 시스템 IME/클립보드 통합 수용 검증은 `P14-04`의 잔여 수용 기준으로 유지된다.

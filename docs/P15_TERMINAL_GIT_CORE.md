# P15-14: Core Console/Terminal 세션 및 Git 상태·Diff·명시적 Stage/Commit 워크플로 portable 계약

## 1. 목적 및 경계

- **작업 ID:** `P15-14` (원본 `P15-06` `Console/Terminal/Git`의 OS·프로세스 독립 Core 계층 선행 분리 계약)
- **범위:**
  - `GraphicsUI::Core`에 터미널 수명·UTF-8 출력/입력·취소/종료·도구 부재 모델 `TerminalSessionModel`과 Git 상태(`porcelain=v1`)·Unified Diff·명시적 Stage/Unstage/Commit 프로포절 모델 `GitWorkspaceModel` (`include/graphics-ui/core/terminal_git.hpp`, `src/core/terminal_git.cpp`)을 구현.
  - 원본 `P15-06`은 실제 PTY/프로세스 수명 제어, 실제 로컬 저장소 `git` 실행 및 IDE UI 통합 수용 기준을 보존한 채 `planned` 상태를 유지하고 `P15-14`를 선행 조건으로 연결.

## 2. 구현 요약

- **`TerminalSessionModel` (유니코드 콘솔·취소/종료·도구 부재):**
  - `startSession(title, command, working_dir)`은 빈 명령·잘못된 UTF-8을 `invalid_argument`, 중복 실행을 `busy`로 거부하고 새 `session_id`를 발급한다.
  - `appendOutput(session_id, stream, utf8_chunk)`는 strict UTF-8 검증(overlong·surrogate·범위 초과 거부 시 기존 버퍼 보존), `\r\n`/`\n` 줄바꿈 정리, `stdout`/`stderr` 독립 청크 분할 버퍼링, 상한 `max_scrollback_lines = 16384` 롤링을 수행한다.
  - `enqueueInput`/`takePendingInputs`로 실행 중 UTF-8 입력 큐(`max_pending_inputs = 256`, `queue_full`)와 선택적 `stdin_echo`를 관리한다.
  - `requestCancel`(`running -> closing`) → `finishSession(session_id, exit_code)` 시 미완성 출력 줄을 플러시하고 `exited`로 확정하며, `reportToolMissing`은 `failed` + `tool_missing = true` + system 오류 줄을 기록한다.
- **`GitWorkspaceModel` (암묵적 변경 금지·정확한 상태/Diff·명시적 UI 확인):**
  - `loadStatusPorcelain(branch, porcelain_v1)`는 `M`/`A`/`D`/`R`(`old -> new`)/`C`/`??`/충돌(`UU` 등) 상태를 원자적으로 파싱하며 오류 시 이전 상태와 `statusRevision()`을 보존한다. 읽기만으로는 `mutationCount() == 0` 및 `pendingProposal() == nullopt`로 암묵적 변경(no silent Git mutations)을 보장한다.
  - `loadUnifiedDiff(path, diff_text)`는 파일 헤더·`@@ -a,b +c,d @@` hunk 헤더와 `context`/`added`/`removed`의 old/new 줄 번호를 파싱한다.
  - `proposeStage` / `proposeUnstage` / `proposeCommit`은 `expected_revision` 불일치(`stale_handle`), 보류 중 액션 존재(`busy`), 도구 미가용·충돌 존재(`evaluation_failed`), 미존재 경로·이미 staged/unstaged 불일치·빈 커밋 메시지(`invalid_argument`)를 거부하고, `confirmAction(proposal_id, succeeded, summary)` 성공 시에만 `mutationCount()`를 증가시킨다.

## 3. 검증 증거 (2026-12-01)

| 환경 | 명령 / 대상 | 결과 |
| --- | --- | --- |
| Windows MSVC 19.44 Release (`out/p13-02-win`) | `ctest --test-dir out/p13-02-win --output-on-failure -R "^(core_\|gxml_schema_extension_contracts$\|gxml_templates_resources_contracts$\|gxml_incremental_aot_contracts$\|gxml_lsp_sourcemap_contracts$)"` | **63/63 PASS** (`core_terminal_git_contracts` 포함) |
| Windows MSVC 19.44 설치 소비자 (`out/p15-14-win-install` → `out/p15-14-win-consumer`) | `find_package(GraphicsUI)` + `core_consumer.exe` (`terminal_git.hpp` 스모크 포함) | **1/1 PASS** |
| Linux Docker GCC 13.3.0 Release / ASan+UBSan+LSan | Docker Desktop Linux 엔진 데몬 확인 (`docker info`) | **미실행** (로컬 Docker Desktop 미실행 상태; 향후 Docker 기동 시 교차 검증 대상) |

## 4. 한계 및 후속 (`P15-06`)

- 본 작업은 OS·프로세스 비의존 `GraphicsUI::Core` `TerminalSessionModel`·`GitWorkspaceModel` 계약에 한정된다.
- 실제 OS 터미널/프로세스 실행 및 강제 종료, 임시 로컬 Git 저장소 대상 실제 `git` 실행·도구 누락 E2E 검증, IDE Console/Git 패널 UI 통합은 `P15-06`의 잔여 수용 기준으로 유지된다.

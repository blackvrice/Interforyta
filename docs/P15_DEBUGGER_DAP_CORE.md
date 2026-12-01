# P15-15: Core Debugger/DAP 프레이밍·중단점·콜스택·워치·프로세스 소유권 portable 계약

## 1. 목적 및 경계

- **작업 ID:** `P15-15` (원본 `P15-07` `Debugger/DAP adapter`의 OS·프로세스 독립 Core 계층 선행 분리 계약)
- **범위:**
  - `GraphicsUI::Core`에 DAP `Content-Length` 스트리밍 프레이밍(`encodeDapFrame`, `DapFrameDecoder`)과 디버그 세션·중단점·콜스택·워치·프로세스 소유권 모델 `DebugSessionModel` (`include/graphics-ui/core/debugger_dap.hpp`, `src/core/debugger_dap.cpp`)을 구현.
  - 원본 `P15-07`은 실제 설치된 DAP 어댑터(`lldb-dap`/`cppdbg` 등)를 통한 소형 실행 파일 디버깅 E2E 및 IDE UI 통합 수용 기준을 보존한 채 `planned` 상태를 유지하고 `P15-15`를 선행 조건으로 연결.

## 2. 구현 요약

- **DAP `Content-Length` 스트리밍 프레이밍 (`encodeDapFrame`, `DapFrameDecoder`):**
  - 1바이트 단위 분할 수신과 다중 프레임 연속 디코딩을 지원하며, 헤더 형식 오류(`invalid_argument`) 및 최대 프레임 크기(`4 MiB`, `limit_exceeded`) 초과 시 버퍼를 오염시키지 않고 거부한다.
- **명시적 실행 및 프로세스 소유권 (`DebugProcessOwnership`):**
  - `beginLaunch`는 `launched_owned` 소유권으로, `beginAttach`는 `attached_external` 소유권으로 세션을 시작하고 `initialize`+`launch`/`attach` DAP 요청 프레임을 아웃바운드 큐에 적재한다.
  - `requestTerminate(session_id, force_terminate_external)`은 `launched_owned`에 `terminate` 요청을, `attached_external`에는 기본적으로 `disconnect(terminateDebuggee:false)`를 발급하여 외부 프로세스를 임의로 강제 종료하지 않는 소유권 계약을 지킨다.
- **중단점·콜스택·스텝·워치 세대 검증 (`stop_generation`):**
  - 중단점 경로 정규화(`\` → `/`), 중복·0번 줄 거부, 어댑터 `verified`/`bound_line` 반영을 지원한다.
  - `reportStopped`로 `paused` 전이 및 `stop_generation` 증가, `selectStackFrame` 및 `updateWatchValue` 검증을 수행한다.
  - `requestStep`(`continue`/`next`/`stepIn`/`stepOut`) 호출 시 즉시 `stop_generation`을 증가시키고 콜스택을 비워, 실행 재개 후 도착하는 이전 스텝의 지연 워치 응답을 `stale_handle`로 정확히 거부한다.

## 3. 검증 증거 (2026-12-01)

| 환경 | 명령 / 대상 | 결과 |
| --- | --- | --- |
| Windows MSVC 19.44 Release (`out/p13-02-win`) | `ctest --test-dir out/p13-02-win --output-on-failure -R "^(core_\|gxml_schema_extension_contracts$\|gxml_templates_resources_contracts$\|gxml_incremental_aot_contracts$\|gxml_lsp_sourcemap_contracts$)"` | **64/64 PASS** (`core_debugger_dap_contracts` 포함) |
| Windows MSVC 19.44 설치 소비자 (`out/p15-15-win-install` → `out/p15-15-win-consumer`) | `find_package(GraphicsUI)` + `core_consumer.exe` (`debugger_dap.hpp` 스모크 포함) | **1/1 PASS** |
| Linux Docker GCC 13.3.0 Release / ASan+UBSan+LSan | Docker Desktop Linux 엔진 데몬 확인 (`docker info`) | **미실행** (로컬 Docker Desktop 미실행 상태; 향후 Docker 기동 시 교차 검증 대상) |

## 4. 한계 및 후속 (`P15-07`)

- 본 작업은 OS·프로세스 비의존 `GraphicsUI::Core` `DapFrameDecoder`·`DebugSessionModel` 계약에 한정된다.
- 실제 설치된 DAP 어댑터 프로세스 연동, 소형 타깃 실행 파일의 실제 중단점·콜스택·워치·종료 E2E 검증, IDE 디버거 패널 UI 통합은 `P15-07`의 잔여 수용 기준으로 유지된다.

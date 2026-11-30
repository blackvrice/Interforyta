# P15-11: Core Native IDE Shell 및 Workspace·문서 탭·저장/종료 가드 portable 계약

## 1. 목적 및 경계

- **작업 ID:** `P15-11` (원본 `P15-01` `Native IDE MVP Shell` 및 `P15-02` `프로젝트/솔루션 탐색·문서 탭`의 OS·GPU 독립 Core 계층 선행 분리 계약)
- **범위:**
  - OS·GPU·웹/Qt/ImGui 런타임 의존성이 전혀 없는 `GraphicsUI::Core` 계층에 `IdeWorkspaceShell` (`include/graphics-ui/core/ide_workspace.hpp`, `src/core/ide_workspace.cpp`)을 추가하여 `DockLayout`, `TabControlModel`, `CommandRegistry`, `StatusBarModel`, `TextDocument`를 단일 IDE 워크스페이스 셸 모델로 통합.
  - 원본 `P15-01`/`P15-02`는 실제 Windows/Linux/macOS 네이티브 셸 실행·스크린샷 및 임시 CMake 워크스페이스 실기 통합 수용 기준을 보존한 채 `planned` 상태를 유지하고 `P15-11`을 선행 조건으로 연결.

## 2. 구현 요약

- **시작 화면 ↔ 워크스페이스 전환 및 최근 프로젝트 LRU:**
  - `IdeShellMode::start_screen` / `workspace`, `openProject()`, `closeProject()`, `recentProjects()`(최대 16개 LRU 중복 제거), `addProjectFile()` 및 확장자 기반 언어 추론(`cpp`, `gxml`, `gcss`, `cmake`, `json`, `plain_text`).
- **다중 UTF-8 문서 탭 및 Refused Save / Unsaved Close·Exit 가드:**
  - `openDocument()`는 동일 경로 재오픈 시 중복 탭 없이 기존 탭을 활성화하며, `editDocument()`는 `TextDocument::applyEdit()`의 `expected_revision` 검증(`stale_handle` 거부) 후 탭 dirty 상태를 동기화한다.
  - `saveDocument()` / `saveAll()`은 호스트 저장 콜백 실패(refused save) 시 dirty 상태와 문서 내용을 보존하고 에러를 전파한다.
  - `requestCloseDocument(tab, false)`, `closeProject(false)`, `requestExit(false)`는 미저장 문서가 있으면 `IdeCloseDecision{false, unsaved_tabs}`로 거부하며, 저장 완료 또는 `force=true`일 때만 닫기·종료를 허용한다.
- **IDE 4-패널 도킹 레이아웃 및 영속화:**
  - `explorer`/`editor`/`inspector`/`output` 4개 도킹 패널과 `Open Project`/`Save`/`Save All`/`Close Project` 커맨드·상태 표시줄을 자동 구성하고, `saveDockState()`/`restoreDockState()`에서 손상된 바이트를 거부하고 기존 상태를 보존한다.

## 3. 검증 증거 (2026-11-30)

| 환경 | 명령 / 대상 | 결과 |
| --- | --- | --- |
| Windows MSVC 19.44 Release (`out/p13-02-win`) | `ctest --test-dir out/p13-02-win --output-on-failure -R "^(core_\|gxml_schema_extension_contracts$\|gxml_templates_resources_contracts$\|gxml_incremental_aot_contracts$\|gxml_lsp_sourcemap_contracts$)"` | **60/60 PASS** (`core_ide_workspace_contracts` 포함) |
| Windows MSVC 19.44 설치 소비자 (`out/p15-11-win-install` → `out/p15-11-win-consumer`) | `find_package(GraphicsUI)` + `core_consumer.exe` (`ide_workspace.hpp` 스모크 포함) | **1/1 PASS** |
| Linux Docker GCC 13.3.0 Release (`-O2 -j4`, `--network none`) | `ctest -R "^core_ide_workspace_contracts$"` + 설치 `core_consumer` | **1/1 PASS + 소비자 1/1 PASS** (새 코드 경고 0) |
| Linux Docker GCC 13.3.0 ASan+UBSan+LSan (`-O0 -g -j2`, `--network none`) | `ctest -R "^core_ide_workspace_contracts$"` | **1/1 PASS** (누수·UB 0) |

## 4. 한계 및 후속 (`P15-01`, `P15-02`)

- 본 작업은 헤드리스/포터블 `GraphicsUI::Core` `IdeWorkspaceShell` 모델 및 계약에 한정된다.
- 실제 OS 네이티브 윈도우 셸 실행·스크린샷·의존성 감사(`P15-01`) 및 실제 디스크 CMake 워크스페이스 통합(`P15-02`)은 원본 항목의 잔여 수용 기준으로 유지된다.

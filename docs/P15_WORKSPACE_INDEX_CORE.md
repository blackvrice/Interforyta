# P15-12: Core 전체 프로젝트 검색·원자적 치환·심볼/정의 인덱스 portable 계약

## 1. 목적 및 경계

- **작업 ID:** `P15-12` (원본 `P15-04` `전체 프로젝트 검색/심볼`의 OS·GPU 독립 Core 계층 선행 분리 계약)
- **범위:**
  - `GraphicsUI::Core`에 버전형 프로젝트 검색·원자적 치환·심볼/정의 인덱스 `WorkspaceIndex` 및 협력적 취소 토큰 `WorkspaceCancelToken` (`include/graphics-ui/core/workspace_index.hpp`, `src/core/workspace_index.cpp`)을 구현.
  - 원본 `P15-04`는 실제 파일시스템 워커 스캐너 및 `P15-03` IDE 에디터 UI 통합 수용 기준을 보존한 채 `planned` 상태를 유지하고 `P15-12`를 선행 조건으로 연결.

## 2. 구현 요약

- **선언된 생성물/제외 경로(`excludedPrefixes`, `setExcludedPrefixes`):**
  - 기본 제외 경로 `out/`, `build/`, `.git/`, `.deps/`, `node_modules/`를 선언하며 `upsertFile`에서 제외 경로 파일은 인덱싱하지 않고 `false`를 반환한다. 제외 목록 갱신 시 이미 인덱싱된 제외 파일도 즉시 축출한다.
- **버전 태깅 검색 및 변경 경합·취소 안전 치환:**
  - `search()`와 `findSymbols()`/`findDefinitions()` 결과는 항상 `index_version`과 `cancelled`/`truncated` 플래그를 함께 반환한다.
  - `applyReplace(expected_version, query, replacement, cancel)`은 `expected_version != indexVersion()`이면 변경 경합으로 간주해 `ErrorCode::stale_handle`을 반환하고 인덱스를 전혀 변경하지 않으며, 취소 시에도 스테이징 결과를 폐기해 원자성을 보존한다.
- **C++/GXML/GCSS 심볼 추출 및 Go to Definition:**
  - C++ 주석(`//`, `/* */`)과 문자열 리터럴을 무시한 어휘 스캔으로 `class`/`struct`/`enum [class]` 타입과 함수 정의를 추출하고, GXML(`id`/`Component`/`Template`/`Resource`)과 GCSS(`--token`) 심볼 및 정의 위치를 추출한다. 치환 후에는 심볼 인덱스도 원자적으로 재구축된다.

## 3. 검증 증거 (2026-11-30)

| 환경 | 명령 / 대상 | 결과 |
| --- | --- | --- |
| Windows MSVC 19.44 Release (`out/p13-02-win`) | `ctest --test-dir out/p13-02-win --output-on-failure -R "^(core_\|gxml_schema_extension_contracts$\|gxml_templates_resources_contracts$\|gxml_incremental_aot_contracts$\|gxml_lsp_sourcemap_contracts$)"` | **61/61 PASS** (`core_workspace_index_contracts` 포함) |
| Windows MSVC 19.44 설치 소비자 (`out/p15-12-win-install` → `out/p15-12-win-consumer`) | `find_package(GraphicsUI)` + `core_consumer.exe` (`workspace_index.hpp` 스모크 포함) | **1/1 PASS** |
| Linux Docker GCC 13.3.0 Release (`-O2 -j2`, `--network none`) | `ctest -R "^core_workspace_index_contracts$"` + 설치 `core_consumer` | **1/1 PASS + 소비자 1/1 PASS** (새 코드 경고 0) |
| Linux Docker GCC 13.3.0 ASan+UBSan+LSan (`-O0 -g -j2`, `--network none`) | `ctest -R "^core_workspace_index_contracts$"` | **1/1 PASS** (누수·UB 0) |

## 4. 한계 및 후속 (`P15-04`)

- 본 작업은 OS·파일시스템 비의존 `GraphicsUI::Core` `WorkspaceIndex` 검색/치환/심볼/취소/버전 계약에 한정된다.
- 실제 디스크 디렉터리 감시·비동기 인덱싱 및 `P15-03` IDE 에디터 내 이동 통합은 `P15-04`의 잔여 수용 기준으로 유지된다.

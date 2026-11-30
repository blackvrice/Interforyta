# P15-13: Core 빌드 구성·CMake Presets·AOT·실행 파이프라인 및 구조화 진단/소스맵 portable 계약

## 1. 목적 및 경계

- **작업 ID:** `P15-13` (원본 `P15-05` `Build configuration/CMake/AOT/run`의 OS·프로세스 독립 Core 계층 선행 분리 계약)
- **범위:**
  - `GraphicsUI::Core`에 CMake Presets/빌드 구성/실행 상태 머신·Output/Error List·구조화 진단 파서·소스맵 역매핑 모델 `BuildPipelineModel` (`include/graphics-ui/core/build_pipeline.hpp`, `src/core/build_pipeline.cpp`)을 구현.
  - 원본 `P15-05`는 실제 OS 프로세스 실행(`cmake`/컴파일러/AOT/샘플 바이너리 실행) 및 IDE UI 통합 수용 기준을 보존한 채 `planned` 상태를 유지하고 `P15-13`을 선행 조건으로 연결.

## 2. 구현 요약

- **프리셋 로드 시 자동 실행 금지 (`loadPresets`, `selectPreset`):**
  - `loadPresets`는 프리셋 이름·비어있음·중복을 검증해 저장하며, 실행 상태를 항상 `BuildRunState::idle`로 유지하고 `runCount()`를 증가시키지 않는다(프로젝트 열기 시 자동 실행 금지 계약).
- **명시적 실행·Output 스트리밍·취소·종료 상태 머신 (`startRun`, `appendOutput`, `requestCancel`, `finishRun`):**
  - `startRun(stage, preset_name, target_name)`으로만 `configure`/`aot_compile`/`build`/`run` 단계를 시작하며 이미 실행 중이면 `ErrorCode::busy`, 미등록 프리셋이면 `ErrorCode::invalid_argument`를 반환한다.
  - `appendOutput(run_id, utf8_chunk)`는 분할된 UTF-8 청크를 줄 단위로 버퍼링해 `outputLines()`에 기록(상한 `max_output_lines = 16384`)하고, 오래된 `run_id`는 `ErrorCode::stale_handle`로 거부한다.
  - `requestCancel(run_id)`는 `running -> cancelling`으로 전이하고, `finishRun(run_id, exit_code)`는 `cancelling`이면 `cancelled`, 아니면 `exit_code == 0` 기준으로 `succeeded`/`failed`를 확정한다. 소유 스레드 외 호출은 `ErrorCode::wrong_thread`로 거부한다.
- **구조화 진단 파서 및 생성물 → GXML/GCSS 소스맵 역매핑 (`parseDiagnosticLine`, `registerSourceMap`):**
  - MSVC (`file(line,col): error Cxxxx: msg`), GCC/Clang (`file:line:col: warning: msg`), GXML/GCSS (`file:line:col: error [GXML0001]: msg`) 형식을 구조화된 `BuildDiagnostic`으로 파싱하고 `error_count`/`warning_count`를 집계한다.
  - 경로 정규화(`\` → `/`)를 거쳐 등록된 `BuildSourceMapEntry`와 일치하는 생성 파일·줄 번호를 `mapped_source_file`/`mapped_source_line`으로 자동 역매핑한다.

## 3. 검증 증거 (2026-11-30)

| 환경 | 명령 / 대상 | 결과 |
| --- | --- | --- |
| Windows MSVC 19.44 Release (`out/p13-02-win`) | `ctest --test-dir out/p13-02-win --output-on-failure -R "^(core_\|gxml_schema_extension_contracts$\|gxml_templates_resources_contracts$\|gxml_incremental_aot_contracts$\|gxml_lsp_sourcemap_contracts$)"` | **62/62 PASS** (`core_build_pipeline_contracts` 포함) |
| Windows MSVC 19.44 설치 소비자 (`out/p15-13-win-install` → `out/p15-13-win-consumer`) | `find_package(GraphicsUI)` + `core_consumer.exe` (`build_pipeline.hpp` 스모크 포함; MSVC CP949 비-`/utf-8` 소비자 컴파일 확인) | **1/1 PASS** |
| Linux Docker GCC 13.3.0 Release / ASan+UBSan+LSan | Docker Desktop Linux 엔진 데몬 확인 (`docker info`) | **미실행** (로컬 Docker Desktop 엔진 `500 Internal Server Error` 응답; 향후 Docker 정상화 시 재검증 대상) |

## 4. 한계 및 후속 (`P15-05`)

- 본 작업은 OS·프로세스 비의존 `GraphicsUI::Core` `BuildPipelineModel` 상태 머신·진단 파서·소스맵 역매핑 계약에 한정된다.
- 실제 `cmake` configure/build, AOT 컴파일러 및 샘플 실행 파일 프로세스 기동/강제 종료, IDE Output/Error List 패널 UI 통합은 `P15-05`의 잔여 수용 기준으로 유지된다.

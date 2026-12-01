# P15-16: Core CPU/Wait/GPU/Memory 프로파일러 세션·출처·백분위수·오버헤드 portable 계약

## 1. 목적 및 경계

- **작업 ID:** `P15-16` (원본 `P15-08` `CPU/GPU/Memory Profiler 통합`의 OS·GPU 독립 Core 계층 선행 분리 계약)
- **범위:**
  - `GraphicsUI::Core`에 CPU·Wait·GPU 타임스탬프·메모리 출처(Provenance) 구분, 백분위수(P50/P95/P99/Max) 집계 및 OFF 대비 ON 계측 오버헤드 비교 모델 `ProfilerSessionModel` (`include/graphics-ui/core/profiler.hpp`, `src/core/profiler.cpp`)을 구현.
  - 원본 `P15-08`은 실제 Settings/IDE 워크로드에서 프로파일링 ON/OFF 및 프로세스 CPU·메모리·GPU 타임스탬프 실측 통합 수용 기준을 보존한 채 `planned` 상태를 유지하고 `P15-16`을 선행 조건으로 연결.

## 2. 구현 요약

- **출처(Provenance) 및 미지원 GPU 필드 `nullopt` 강제:**
  - `ProfilerProvenance`는 `backend_name`/`adapter_name`/`workload_id`/`gpu_timestamps_supported`/`instrumentation_enabled`를 명시한다.
  - `gpu_timestamps_supported == false` 세션에서 `gpu_pass_us` 값을 주입하거나, `instrumentation_enabled == false` 세션에서 `instrumentation_overhead_us` 값을 주입하면 `ErrorCode::invalid_argument`로 거부한다. 미측정/미지원 GPU·프로세스 메모리 필드는 집계 보고서에서도 반드시 `std::nullopt`로 유지된다.
- **CPU / Wait / GPU / Memory 분리 집계 (`ProfilerAggregateReport`):**
  - `cpu_total_us` (`layout + paint + submit`), `wait_fence_us`, 선택적 `gpu_pass_us`, 선택적 `instrumentation_overhead_us`의 P50/P95/P99/Max를 독립 집계한다.
  - 메모리 또한 `peak_core_pmr_bytes`, 선택적 `peak_process_working_set_bytes`, 선택적 `peak_gpu_dedicated_bytes`로 종류를 엄격히 분리한다.
  - 음수/NaN/Inf 입력, 오래된 `capture_id`(`stale_handle`), 종료 후 기록(`closed`), 타 스레드 호출(`wrong_thread`)을 모두 거부하고 기존 샘플을 보존한다.
- **계측 오버헤드 비교 (`compareOverhead`):**
  - 동일 `workload_id`의 프로파일링 OFF 기준선과 ON 계측 보고서를 비교해 `cpu_p50_delta_us`, `cpu_p95_delta_us`, `cpu_p50_overhead_ratio`를 산출하며, 서로 다른 workload 비교는 `invalid_argument`로 거부한다.

## 3. 검증 증거 (2026-12-01)

| 환경 | 명령 / 대상 | 결과 |
| --- | --- | --- |
| Windows MSVC 19.44 Release (`out/p13-02-win`) | `ctest --test-dir out/p13-02-win --output-on-failure -R "^(core_\|gxml_schema_extension_contracts$\|gxml_templates_resources_contracts$\|gxml_incremental_aot_contracts$\|gxml_lsp_sourcemap_contracts$)"` | **65/65 PASS** (`core_profiler_contracts` 포함) |
| Windows MSVC 19.44 설치 소비자 (`out/p15-16-win-install` → `out/p15-16-win-consumer`) | `find_package(GraphicsUI)` + `core_consumer.exe` (`profiler.hpp` 스모크 포함) | **1/1 PASS** |
| Linux Docker GCC 13.3.0 Release / ASan+UBSan+LSan | Docker Desktop Linux 엔진 데몬 확인 (`docker info`) | **미실행** (로컬 Docker Desktop 미실행 상태; 향후 Docker 기동 시 교차 검증 대상) |

## 4. 한계 및 후속 (`P15-08`)

- 본 작업은 OS·GPU 비의존 `GraphicsUI::Core` `ProfilerSessionModel` 집계·출처·오버헤드 계약에 한정된다.
- 실제 OS 프로세스 CPU/Working Set 수집, 실제 GPU 타임스탬프 쿼리 연동, Settings/IDE 실워크로드 ON/OFF 실측 및 IDE 프로파일러 패널 UI 통합은 `P15-08`의 잔여 수용 기준으로 유지된다.

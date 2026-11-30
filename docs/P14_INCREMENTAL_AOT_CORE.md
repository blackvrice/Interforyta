# P14-15: 증분 GXML/GCSS AOT 콘텐츠 캐시·depfile·소스맵 및 4후보 결정성 portable 계약

## 1. 목적 및 경계

- **작업 ID:** `P14-15` (원본 `P14-07` `증분 GXML/GCSS AOT·호환`의 포터블 컴파일러/캐시/의존성/소스맵 분리 계약)
- **범위:**
  - `tools/gxmlc.py`의 5개 Core 배포 모드(`--compile-core`, `--compile-ir`, `--compile-bytecode`, `--compile-hybrid-header`, `--compile-hybrid-data`)에 CMake/Ninja 호환 Makefile `.d` 의존성 파일(`--depfile`)과 결정적 JSON 소스맵/콘텐츠 해시 매니페스트(`--source-map`) 출력을 추가하고, 신뢰된 콘텐츠 캐시(`--cache-dir`)에서 소스맵까지 해시 검증·재사용하며 no-op 재빌드 시 출력·소스맵·depfile 타임스탬프를 보존.
  - 원본 `P14-07`은 독립 CMake AOT Release 배포 예제 및 `P14-06`/`P5-09` 통합 수용 기준을 보존한 채 `planned` 상태를 유지하고 `P14-15`를 선행 조건으로 연결.

## 2. 구현 요약

- **CMake/Ninja 호환 `--depfile`:** 출력 경로와 `.gxml`/`.gcss`/`.model.json` 및 컴파일러/스키마 소스(`gxmlc.py`, `gxml_schema.py`, `gxml_core.py`, `gcss_syntax.py`, `gcss_core.py`, `gxml_ir.py`)를 `.d` 형식으로 기록한다.
- **결정적 `--source-map`:** `format`, `mode`, `schema_version`, `topology_hash`, 입력별 SHA-256/바이트 수, 출력 SHA-256/바이트 수, `nodes`/`rules`/`resources` 소스 span을 결정적 JSON으로 기록하며, 캐시 hit 시 SHA-256 검증을 거쳐 `publish_file`로 무변경 파일의 `mtime`을 보존한다.
- **증분 시나리오 및 손상 캐시 복구 검증 (`tests/test_p14_15_incremental_aot.py`):**
  - **Clean → No-op rebuild:** 5개 모드 모두 `Core cache hit` 및 산출물·소스맵·depfile의 `st_mtime_ns` 불변 확인.
  - **Style-only change:** `.gcss`만 변경 시 Hybrid `topology` 헤더(`.hpp`)의 바이트와 `mtime`은 100% 불변이고 `topology_hash`가 유지되며, 나머지 데이터/네이티브 후보는 결정적으로 갱신.
  - **Structure/Schema change:** 확장 컨트롤 추가 시 `topology_hash`가 갱신되고 재컴파일됨을 확인.
  - **Determinism & Corrupt cache recovery:** 서로 다른 두 임시 디렉터리에서 5개 산출물과 소스맵의 바이트가 100% 일치하고, 캐시 파일 1바이트 변조 시 자동 무효화(`Core cache miss`) 후 정상 복구됨을 검증.

## 3. 검증 증거 (2026-11-30)

| 환경 | 명령 / 대상 | 결과 |
| --- | --- | --- |
| Windows MSVC 19.44 Release (`out/p13-02-win`) | `ctest --test-dir out/p13-02-win --output-on-failure -R "^(core_\|gxml_schema_extension_contracts$\|gxml_templates_resources_contracts$\|gxml_incremental_aot_contracts$)"` | **58/58 PASS** (`gxml_incremental_aot_contracts` 포함) |
| Linux Docker GCC 13.3.0 Release (`-O2 -j4`, `--network none`) | `ctest -R "^(gxml_incremental_aot_contracts\|gxml_templates_resources_contracts\|gxml_schema_extension_contracts\|core_document_schema_contracts)$"` | **4/4 PASS** |

## 4. 한계 및 후속 (`P14-07`)

- 본 작업은 `gxmlc.py`의 증분 콘텐츠 캐시·depfile·소스맵·결정성·손상 캐시 복구 및 구/확장 코퍼스 인코딩 계약에 한정된다.
- 독립 CMake AOT Release 배포 예제와 4후보 런타임 실행 비교 수용 기준은 `P14-07`에 유지된다.

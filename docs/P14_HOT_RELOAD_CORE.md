# P14-14: Core DocumentSession 버전형 트랜잭션 Hot Reload portable 계약

## 1. 목적 및 경계

- **작업 ID:** `P14-14` (원본 `P14-06` `transactional Hot Reload`의 OS·GPU 독립 Core 계층 분리 계약)
- **범위:**
  - `GraphicsUI::Core` `DocumentSession`에 버전형 트랜잭션 Hot Reload(`reloadVersion()`, `reload(candidate_version, candidate, offer)`, `DocumentReloadResult`)를 추가하여 안정 ID 키 보존, 포커스·선택·IME 조합·스크롤·상태 유지, 오래된 후보(stale) 거부, 잘못된 후보 롤백(직전 정상 프레임/상태 보존) 및 `invalid → fix` 복구를 구현 (`include/graphics-ui/core/document.hpp`, `src/core/document.cpp`).
  - 원본 `P14-06`은 다중 파일 감시·컴파일러 파이프라인 및 `P8-08`/`P14-04`/`P14-05` 통합 수용 기준을 보존한 채 `planned` 상태를 유지하고 `P14-14`를 선행 조건으로 연결.

## 2. 구현 요약

- **버전 가드 및 사전 검증(Preflight):**
  - `candidate_version <= reloadVersion()`인 오래된 후보는 즉시 `ErrorCode::stale_handle`로 거부하고 직전 프레임·버전·상태를 그대로 보존한다.
  - 트리를 변경하기 전에 `validateDocument(candidate)`와 모든 노드의 `text_field`/`enabled_field`/`command` 타입·쓰기 가능 계약을 기존 `StateStore`/`DocumentHost`와 사전 대조한다.
- **안정 ID 및 상태 보존:**
  - 노드 `id -> ComponentKey` 안정 매핑을 유지하여 리로드 후에도 동일 ID 노드들이 기존 `ComponentHandle` identity를 유지한다(외부 호스트 마운트 시 형제 C++ 호스트 노드 identity도 보존).
  - 리로드 성공 시 동일 ID 노드의 포커스(`focus_preserved`), 스크롤 오프셋(새 콘텐츠 범위로 클램프), 편집 선택 범위(`TextSelection`), 진행 중인 IME 조합(`composition_preserved` — 기존 `token`·`utf8`·`selection`을 새 `EditSession`으로 이어받아 리로드 직후 커밋 가능)을 복원한다.
- **원자적 롤백:**
  - 커밋/바인딩/렌더 단계에서 실패가 발생하면 이전 호스트 트리 스냅샷, 문서, 컨트롤, 핸들러, 직전 정상 `LayoutFrame`/`DisplayList`/`reloadVersion`을 원자적으로 복구한다.

## 3. 검증 증거 (2026-11-30)

| 환경 | 명령 / 대상 | 결과 |
| --- | --- | --- |
| Windows MSVC 19.44 Release (`out/p13-02-win`) | `ctest --test-dir out/p13-02-win --output-on-failure -R "^(core_\|gxml_schema_extension_contracts$\|gxml_templates_resources_contracts$)"` | **57/57 PASS** (`core_document_hot_reload_contracts` 포함) |
| Windows MSVC 19.44 설치 소비자 (`out/p14-14-win-install` → `out/p14-14-win-consumer`) | `find_package(GraphicsUI)` + `core_consumer.exe` (`reloadVersion()` 스모크 포함) | **1/1 PASS** |
| Linux Docker GCC 13.3.0 Release (`-O2 -j4`, `--network none`) | `ctest -R "^(core_document_hot_reload_contracts\|core_document_responsive_binding_contracts)$"` + 설치 `core_consumer` | **2/2 PASS + 소비자 1/1 PASS** (새 코드 경고 0) |
| Linux Docker GCC 13.3.0 ASan+UBSan+LSan (`-O0 -g -j2`, `--network none`) | `ctest -R "^(core_document_hot_reload_contracts\|core_document_responsive_binding_contracts)$"` | **2/2 PASS** (누수·UB 0) |

## 4. 한계 및 후속 (`P14-06`)

- 본 작업은 헤드리스/포터블 `GraphicsUI::Core` `DocumentSession` 트랜잭션 Hot Reload 계약에 한정된다.
- 다중 파일 GXML/GCSS 파일 감시·증분 컴파일 후보 생성 및 Designer/네이티브 호스트 통합 검증은 `P14-06`의 잔여 수용 기준으로 유지된다.

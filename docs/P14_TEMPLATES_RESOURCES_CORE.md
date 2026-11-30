# P14-10: Core ResourceDictionary·TemplateRegistry 및 GXML/GCSS 템플릿·리소스·테마 스위칭 portable 계약

## 1. 목적 및 경계

- **작업 ID:** `P14-10` (원본 `P14-02` 커스텀 컴포넌트·템플릿·리소스의 portable Core/GXML/GCSS 분리 계약)
- **범위:**
  - OS·GPU·외부 UI 라이브러리에 독립적인 `GraphicsUI::Core` C++23 계층에 계층적 `ResourceDictionary` 및 `TemplateRegistry` 추가 (`include/graphics-ui/core/resources.hpp`, `src/core/resources.cpp`).
  - GXML `Component`/`Template`/`Use`/`Resource` + GCSS `:root` 테마 토큰 오버라이드(`var(--token)`, `resource(id)`) + `.guir` 라운드트립 및 부정 계약(`E_CYCLE`, `E_GCSS`, `E_REFERENCE`, `E_RESOURCE`) 검증 (`tests/test_p14_10_templates_resources.py`).
  - 원본 `P14-02`는 네이티브 테마 스냅샷 수용 기준을 보존한 채 `planned` 상태를 유지하고 `P14-10`을 선행 조건으로 연결.

## 2. 구현 요약

### 2.1 `ResourceDictionary` (`GraphicsUI::Core`)
- **리소스 종류(`ResourceKind`):** `text`, `color`(`RenderColor`), `font`(`FontResource`), `length`(`double`), `alias`(`ResourceAlias`).
- **계층적 스코프 및 우선순위:**
  1. 자식/로컬 스코프 오버라이드 (부모·테마를 오염시키지 않음)
  2. 활성 테마 레이어 (`applyTheme`)
  3. 루트 스코프 기본값
- **세대 검증 및 수명:** `ResourceScopeHandle { id, generation }` 기반 스코프 생성/제거, 제거된 스코프 및 하위 스코프 접근 시 `ErrorCode::stale_handle`, 소유 스레드 외 접근 시 `ErrorCode::wrong_thread`.
- **타입 제약 및 순환 검출:** `setKeyTypeConstraint`로 키별 타입 계약 등록, 직접/간접 별칭 순환(`A -> A`, `A -> B -> A`) 시 `ErrorCode::dependency_cycle` 반환 및 이전 상태·`generation()` 보존.
- **원자적 테마 전환 및 롤백:** `applyTheme` 실행 전 임시 테마 레이어로 모든 오버라이드와 살아 있는 스코프의 순환·미해결 별칭·타입 제약을 사전 검증(preflight)한다. 실패 시 활성 테마·리소스·`generation()`이 전혀 변경되지 않으며, 정상 적용 후 `rollbackTheme()`으로 직전 테마 스냅샷으로 복원할 수 있다.

### 2.2 `TemplateRegistry` (`GraphicsUI::Core`)
- **계층적 템플릿 오버라이드:** 부모 스코프 템플릿을 보존하면서 자식 스코프에서 동일 ID 템플릿 재정의 가능.
- **의존성 순환 검출 및 검증:** 등록 전 현재 스코프 및 하위 스코프에서 DFS 기반 순환 의존성(`A -> B -> A`)을 사전 검출해 `ErrorCode::dependency_cycle`로 거부하고 이전 상태·`generation()`을 보존한다. `validateDependencies`로 미존재 의존성 참조를 검출한다.

### 2.3 GXML/GCSS 템플릿·리소스·테마 계약
- `<Resource>`(`color`/`text`/`font`), `<Template>`, `<Component>`, `<Use component="...">`와 GCSS `:root { --token }` 오버라이드(`light` vs `dark`) 컴파일 및 `.guir` 바이너리 인코딩 차등 생성 확인.
- 컴포넌트 순환(`E_CYCLE`), 리소스 순환(`E_CYCLE`), GCSS 토큰 순환(`E_CYCLE`), 미정의 GCSS 리소스(`E_GCSS`), 미정의 컴포넌트 참조(`E_REFERENCE`), 미등록 리소스 타입(`E_RESOURCE`) 거부 확인.

## 3. 검증 증거 (2026-11-30)

| 환경 | 명령 / 대상 | 결과 |
| --- | --- | --- |
| Windows MSVC 19.44 Release (`out/p13-02-win`) | `ctest --test-dir out/p13-02-win --output-on-failure -R "^(core_\|gxml_schema_extension_contracts$\|gxml_templates_resources_contracts$)"` | **53/53 PASS** (`core_resources_contracts`, `gxml_templates_resources_contracts` 포함) |
| Windows MSVC 19.44 설치 소비자 (`out/p14-10-win-install` → `out/p14-10-win-consumer`) | `find_package(GraphicsUI)` + `core_consumer.exe` (`resources.hpp` 스모크 포함) | **1/1 PASS** |
| Linux Docker GCC 13.3.0 Release (`-O2 -j4`, `--network none`) | `ctest -R "^(core_resources_contracts\|gxml_templates_resources_contracts)$"` + 설치 `core_consumer` | **2/2 PASS + 소비자 1/1 PASS** (새 코드 경고 0) |
| Linux Docker GCC 13.3.0 ASan+UBSan+LSan (`-O0 -g -j2`, `--network none`) | `ctest -R "^(core_resources_contracts\|gxml_templates_resources_contracts)$"` | **2/2 PASS** (누수·UB 0) |

## 4. 한계 및 후속 (`P14-02`)

- 본 작업은 헤드리스/포터블 `GraphicsUI::Core` 및 GXML/GCSS 컴파일러·IR 계약에 한정된다.
- 실제 네이티브 윈도우/렌더러에서의 테마 스냅샷 시각 회귀 검증은 `P14-02`의 잔여 수용 기준으로 유지된다.

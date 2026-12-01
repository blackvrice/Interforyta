# P15-17: Core 패키지 매니페스트·호환성·신뢰/활성화·오프라인 프로젝트 템플릿 카탈로그 portable 계약

## 1. 목적 및 경계

- **작업 ID:** `P15-17` (원본 `P15-09` `템플릿/확장·컴포넌트 패키지`의 OS·파일시스템 독립 Core 계층 선행 분리 계약)
- **범위:**
  - `GraphicsUI::Core`에 SemVer 파싱·호환성 검사, 패키지 발견/신뢰/활성화 게이트, 순환 의존성 검출 및 오프라인 프로젝트 템플릿 생성 모델 `PackageCatalogModel` (`include/graphics-ui/core/package_catalog.hpp`, `src/core/package_catalog.cpp`)을 구현.
  - 원본 `P15-09`는 임시 프로필 디스크 패키지 픽스처, 외부 생성 프로젝트 실제 빌드 검증 및 IDE UI 통합 수용 기준을 보존한 채 `planned` 상태를 유지하고 `P15-17`을 선행 조건으로 연결.

## 2. 구현 요약

- **SemVer 및 호환성 검증 (`parseSemVer`, `isCompatible`):**
  - `major.minor.patch` 파싱 및 `[min_core_version, max_core_version]` 범위 호환성 검사를 수행하며, 호환성 불일치 시 `activatePackage`가 `ErrorCode::evaluation_failed`와 사유(`lastFailureReason()`)를 반환한다.
- **암묵적 네이티브 코드 차단 및 명시적 활성화 (`discoverPackage`, `grantTrust`, `activatePackage`, `deactivatePackage`):**
  - `discoverPackage`는 패키지를 등록만 하고 절대 자동 활성화하지 않는다(`activated == false`).
  - `contains_native_code == true` 패키지는 등록 시 초기 신뢰 인자와 무관하게 항상 `PackageTrustState::untrusted`로 강등되며, `grantTrust(id, /*allow_native_code=*/true)` 명시적 동의 없이는 활성화할 수 없다.
  - 의존성 미설치/미활성 거부, 순환 의존성 DFS 검출(`ErrorCode::dependency_cycle`), 다른 활성 패키지가 의존 중인 패키지 비활성화 거부(`ErrorCode::busy`), 타 스레드 호출 거부(`ErrorCode::wrong_thread`)를 구현했다.
- **오프라인 프로젝트 템플릿 생성 (`instantiateOfflineTemplate`):**
  - 절대 경로·드라이브 문자(`:`)·상위 디렉터리 순회(`..`)가 포함된 템플릿 경로와 부적절한 프로젝트명을 거부하고, 안전한 상대 경로와 `{{PROJECT_NAME}}` 치환 결과를 결정적으로 반환한다.

## 3. 검증 증거 (2026-12-01)

| 환경 | 명령 / 대상 | 결과 |
| --- | --- | --- |
| Windows MSVC 19.44 Release (`out/p13-02-win`) | `ctest --test-dir out/p13-02-win --output-on-failure -R "^(core_\|gxml_schema_extension_contracts$\|gxml_templates_resources_contracts$\|gxml_incremental_aot_contracts$\|gxml_lsp_sourcemap_contracts$)"` | **66/66 PASS** (`core_package_catalog_contracts` 포함) |
| Windows MSVC 19.44 설치 소비자 (`out/p15-17-win-install` → `out/p15-17-win-consumer`) | `find_package(GraphicsUI)` + `core_consumer.exe` (`package_catalog.hpp` 스모크 포함) | **1/1 PASS** |
| Linux Docker GCC 13.3.0 Release / ASan+UBSan+LSan | Docker Desktop Linux 엔진 데몬 확인 (`docker info`) | **미실행** (로컬 Docker Desktop 미실행 상태; 향후 Docker 기동 시 교차 검증 대상) |

## 4. 한계 및 후속 (`P15-09`)

- 본 작업은 OS·파일시스템 비의존 `GraphicsUI::Core` `PackageCatalogModel` 매니페스트·신뢰·호환성·오프라인 템플릿 계약에 한정된다.
- 실제 디스크 프로필 디렉터리 탐색·설치, 오프라인 생성 프로젝트의 외부 CMake 빌드 검증 및 IDE 확장/템플릿 마법사 UI 통합은 `P15-09`의 잔여 수용 기준으로 유지된다.

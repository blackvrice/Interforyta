# GraphicsUI AOT 포맷 통합 및 마이그레이션 정책 (`P30-02`)

## 1. 기존 AOT 포맷 현황과 통합 아키텍처

GraphicsUI는 단계적 확장 과정에서 용도별로 4종의 바이너리 AOT 포맷을 도입했으며, `P30-01`·`P30-02`를 통해 **단일 통합 리소스 컨테이너(`GURC` v1)**와 **단일 Runtime↔AOT Factory(`UnifiedAotRuntimeFactory`)**로 수렴한다.

| 포맷 | 매직 헤더 | 기존 용도 | 로더 API | 통합 정책 |
|---|---|---|---|---|
| **`.guir` (Document IR)** | `GUIIR\r\n\x1a` / `GUIBC\r\n\x1a` / `GUIHY\r\n\x1a` | `P5` Core Document IR·Bytecode·Hybrid | `loadDocumentIr` / `loadDocumentBytecode` / `loadDocumentHybrid` | 읽기 호환 유지 + `AotFormatMigrator::convertDocumentIrToGxmlPackage()` / `migrateDocumentIrToGurc()`로 `GURC` v1 전환 |
| **`GUIA` v1** | `GUIA` | `P25`/`P28` GXML/GCSS AST+규칙 AOT | `compileGxmlGcssToAot` / `loadGxmlGcssFromAot` | `GURC` v1 내부 GXML/GCSS 엔트리의 컴파일 페이로드로 통합 + `migrateGuiaToGurc()` 지원 |
| **`.guit` v1** | `GUIT` | `P24`/`P29` ThemeProfile 바이너리 AOT | `compileThemeToBinaryAot` / `loadThemeFromBinaryAot` | 단독 테마 캐시 호환 유지 + `migrateThemeGuitToGurc()` 및 `loadThemeFromAnyAot()` 통합 지원 |
| **`GURC` v1 (표준)** | `GURC` | `P30-01` 10종 리소스 통합 컨테이너 | `ResourceCompiler::serializeAot` / `ResourcePipeline::loadAot` | **공식 표준 배포 포맷** (명시적 Little-Endian 필드 단위 직렬화 + 64-bit FNV-1a 체크섬) |

## 2. 단일 Runtime ↔ AOT Factory 계약

- **UI 문서/스타일 경로:** Runtime 텍스트(`parseGxmlGcssRuntime`), `GUIA` v1, `.guir`/`GUIBC`, `GURC` v1 모든 입력은 `UnifiedAotRuntimeFactory::loadPackageFromAnyAot()`를 통해 동일한 `CompiledGxmlPackage`로 수렴하며, `UnifiedAotRuntimeFactory::mountIntoHost()` 단일 팩토리로 `UiControlHost`에 마운트된다.
- **테마 경로:** Runtime GCSS(`ThemeResourceLoader`), `.guit` v1, `GURC` v1 테마 번들은 `UnifiedAotRuntimeFactory::loadThemeFromAnyAot()`를 통해 동일한 `ThemeProfile`로 복원된다.

## 3. 호환성 및 마이그레이션 정책

1. **v1.x 읽기 호환 보장:** 기존 `.guir`(`GUIIR`/`GUIBC`/`GUIHY`), `GUIA` v1, `.guit` v1 로더와 공개 C++ API는 v1.x 기간 동안 제거하지 않고 회귀 테스트로 보존한다.
2. **신규 배포 권장 포맷:** 모든 신규 애플리케이션·테마 패키지는 `gui_resource_compiler` 또는 `ResourceCompiler::serializeAot()`로 생성한 **`GURC` v1**을 기본 배포 포맷으로 사용한다.
3. **자동 판별 및 점진적 마이그레이션:** 소비자는 `detectAotFormat()` 및 `UnifiedAotRuntimeFactory`를 사용해 레거시 바이너리와 `GURC` v1을 구분 없이 로드할 수 있으며, `AotFormatMigrator`를 통해 오프라인으로 `GURC` v1으로 전환할 수 있다.
4. **이식형 직렬화 전환 (`P30-03` 후속):** `GURC` v1은 처음부터 명시적 Little-Endian·고정 크기 정수·필드 단위 직렬화를 적용하며, 레거시 `.guit`의 구조체 `appendPod`/`readPod`는 `P30-03`에서 동일 기준으로 전환한다.

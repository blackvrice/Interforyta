# Graphoryta Migration Guide (v1.0.1)

## 개요

GraphicsUI `1.0.1`은 기존 `GraphicsSDK` (패키지 `0.0.1`, RHI `0.5.0`)에 더해 정식 GPU SDK인 **Graphoryta (`>= 0.3.0`, 권장 `0.3.1`, ABI `3`)**를 1급 GPU 백엔드로 지원한다.

- **Core 독립성 유지**: `GraphicsUI::Core` (향후 `Interforyta::Core`)는 GPU·OS·외부 UI 프레임워크 의존성이 0이다. Graphoryta 의존성은 `GraphicsUI::SdkRenderer` (`Interforyta::Renderer`)에 한정된다.
- **역사적 Snapshot 보존**: 기존 `GUI_SDK_MODE=SNAPSHOT` (`.deps/sdk-stable-verified`, `GraphicsSDK 0.0.1 / RHI 0.5.0`)는 과거 실험 및 회귀 재현을 위해 보존된다.

## Provider 모드

| 모드 | 설명 | 대상 |
|---|---|---|
| `PACKAGE` (신규) | 설치된 정식 `Graphoryta` 바이너리 패키지를 `find_package(Graphoryta CONFIG REQUIRED)`로 연결 | 단독 빌드, 바이너리 패키징, 외부 소비자 |
| `EXTERNAL` | 상위 프로젝트가 이미 제공한 `Graphoryta::Core` (우선) 또는 레거시 `GraphicsSDK::Core`를 공유하거나 설치 패키지 탐색 | 게임 엔진(Sandbox 등) 단일 프로세스·단일 GPU SDK 공유 |
| `SNAPSHOT` | `.deps/sdk-stable-verified` 고정 스냅샷 사용 | 과거 GraphicsSDK 0.0.1/0.5.0 재현 |

## CMake Target 및 ABI 검증

`cmake/GraphicsSDKDependency.cmake`는 다음을 검증한다:

1. **Canonical Target 우선**: `Graphoryta::Core`를 우선 선택하며, `GraphicsSDK::Core`가 `INTERFACE_LIBRARY` 호환 타깃인 경우 실제 구현 타깃(`STATIC_LIBRARY`)을 추적해 검증한다.
2. **중복 SDK 링크 차단**: 동일 빌드 그래프에 `GraphorytaCore`와 독립 `GraphicsSDKCore`가 공존하면 즉시 구성 오류(`FATAL_ERROR`)를 발생시킨다.
3. **버전 및 ABI 검증**:
   - Graphoryta: `Graphoryta_VERSION >= 0.3.0`, `GRAPHORYTA_ABI_VERSION == 3`
   - C++ 컴파일 타임: `graphoryta::version == GRAPHICSUI_SDK_REQUIRED_VERSION`, `GRAPHORYTA_ABI_VERSION >= 3`
   - Legacy GraphicsSDK: `0.0.1 EXACT`, `GFX_VERSION_MINOR >= 5`

## 헤더 및 네임스페이스 호환성

- `GraphicsUISdkRenderer`가 Graphoryta로 빌드되면 `PUBLIC` 정의 `GRAPHICSUI_USE_GRAPHORYTA=1`을 전파한다.
- `include/graphics-ui/sdk/external_context.hpp`는 Graphoryta 빌드 시 `<graphoryta/graphoryta.hpp>`를 포함하고 `namespace gpu = ::graphoryta;`를 사용한다.
- `include/graphics-ui/sdk/renderer.hpp`는 Graphoryta 빌드 시 `namespace graphoryta { struct Fence; class Texture; }` 전방 선언을 사용하여 Graphoryta의 레거시 별칭 `namespace gfx = graphoryta;`와의 충돌을 방지한다.

## ABI 호환성 평가

- **Core ABI (`GraphicsUI::Core` 및 C ABI v1)**: 변경 없음 (완전 호환).
- **Renderer ABI (`GraphicsUI::SdkRenderer`)**: `GraphicsSDK 0.0.1` (`namespace gfx`)에서 `Graphoryta 0.3.1` (`namespace graphoryta`, ABI 3)로 전환 시 C++ 심볼 망글링(`std::shared_ptr<graphoryta::Texture>` vs `std::shared_ptr<gfx::Texture>`) 및 링크 대상 라이브러리가 달라지므로, **기존 GraphicsSDK 기반 Renderer 바이너리와 Graphoryta 기반 Renderer 바이너리는 상호 호환되지 않는다**. 패키지 매니페스트 및 CMake `find_dependency(Graphoryta <version> EXACT CONFIG)`로 명확히 구분하여 배포한다.

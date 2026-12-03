# `v0.1.0` 마일스톤 보고서 (`P11-22`): `GraphicsSDK 0.5.0` 정식 승급 및 `GraphicsUI 0.1.0` 버전 전환

- **작성일**: 2026-12-03
- **작업 ID**: `P11-22` ([버전 개발 로드맵](VERSION_ROADMAP.md) `v0.1.0` 첫 마일스톤)
- **버전 전환**:
  - `GraphicsUI`: `0.0.1` → **`0.1.0`** (`CMakeLists.txt`, `GUI_VERSION_MAJOR=0`, `GUI_VERSION_MINOR=1`, `GUI_VERSION_PATCH=0`)
  - `GraphicsSDK` SNAPSHOT pin: `0.0.1` (`9ae01bb7`) → **`0.5.0`** (`681f0b33a5c4ae866ccc5bf7a89e77639ddccb5d`, `snapshot_manifest_sha256`: `9ca7e0634024d126b1695f34d667cd36f21b96d4809c26d89bd3fd07e3ab8e46`, 35 files)

## 1. 주요 변경 사항

1. **버전 개발 로드맵 수립**: [VERSION_ROADMAP.md](VERSION_ROADMAP.md) (`v0.1.0`~`v1.0.0` Windows GA, `v1.1.0+` Linux/macOS 크로스 플랫폼 플러그인 연동).
2. **`GraphicsSDK 0.5.0` 정식 승급 (방식 A)**:
   - [dependencies.lock.json](../dependencies.lock.json)의 `graphics-sdk` 커밋·매니페스트 SHA-256·버전(`0.5.0`) 갱신 및 `.deps/sdk-stable-verified` 재export·무결성 검증.
   - [renderer.cpp](../src/sdk/renderer.cpp)에 `GFX_VERSION_MAJOR == 0 && GFX_VERSION_MINOR >= 5` 컴파일 타임 검증 추가 (`GraphicsSDK`의 패키지 호환 버전 `0.0.1` 및 `gfx::version` 계약과 `GFX_VERSION_*` RHI 마일스톤 매크로를 모두 검증).
3. **`GraphicsUI 0.1.0` 정본 버전 승급 및 동기화**:
   - [CMakeLists.txt](../CMakeLists.txt), [GraphicsUIVersion.hpp.in](../cmake/GraphicsUIVersion.hpp.in) (`GUI_VERSION_MAJOR/MINOR/PATCH` 매크로 추가).
   - [core_api_compat_probe.cpp](../tests/core_api_compat_probe.cpp), 설치 소비자(`core-consumer`, `game-runtime-consumer`, `external-entrypoints-consumer`, `examples/headless/learning`), [package_windows_bundle.py](../tools/package_windows_bundle.py), [QUICKSTART_TUTORIAL.md](QUICKSTART_TUTORIAL.md), [PUBLIC_API_INVENTORY.json](PUBLIC_API_INVENTORY.json), [API_REFERENCE.md](API_REFERENCE.md) `0.1.0` 동기화.

## 2. 실제 검증 결과 (Windows x64 · MSVC 19.44 · Release · `out/v0.1.0-sdk050-win`)

| 검증 항목 | 결과 | 세부 지표 |
| --- | --- | --- |
| SDK 스냅샷 무결성 (`verify_sdk_snapshot.py`) | **PASS** | `commit=681f0b33...`, `mode=stable`, `files=35` |
| 전체 빌드 (`GraphicsUI::Core` + `GraphicsSDK 0.5.0` + `SdkRenderer` + 5종 앱 + 테스트) | **PASS** | 167/167 + 5종 앱 0 errors |
| Core ABI 프로브 + `sdk_adapter_warp_*` CTest | **13/13 PASS** | `12.46s` (`external_surface/images/context`, `multi_surface`, `device_loss`, reuse 5종 포함) |
| 제품 앱 WARP CTest (`ide`, `designer`, `game_hud`, `controls_gallery`, `code_editor`) | **6/6 PASS** | `sdk_ide_mvp_warp` 7.92s + 5종 6.04s |
| 물리 GPU (`NVIDIA GeForce GTX 1660 SUPER`) 4종 직접 검증 | **4/4 PASS** | Designer `215210`/`905039` px · Game HUD `108486`/`786432` px · Controls Gallery `1092269` px (`native_resources=0`) · Code Editor `12439` px (`native_resources=0`) |
| `0.1.0` 설치 Core 튜토리얼 & 오프라인 문서 (`test_p19_docs_and_tutorial.py`) | **4/4 PASS** | `GraphicsUI 0.1.0 quickstart OK (root=264x64)` |
| 공개 API 경계 감사 (`audit_public_api.py --check` + 단위 테스트) | **PASS (3/3)** | `version=0.1.0`, `headers=41`, `symbols=428`, `violations=0` |

## 3. 다음 마일스톤
- **`v0.2.0`**: `GraphicsSDK 0.3.0`/`0.5.0`의 **Push Constants**, **Dynamic Buffer Offsets (`setDynamicOffsets`)**, **`copyTextureToTexture` & 확장 Sampler**를 `GraphicsUI::SdkRenderer`에 통합하고 A/B 성능·픽셀 동치성을 검증한다.

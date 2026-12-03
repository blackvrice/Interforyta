# GraphicsUI 버전 기반 개발 로드맵 (`v0.1.0` → `v1.0.0` → `v1.1.0+`)

- **기준일**: 2026-12-03
- **기준 전략**:
  1. **방식 A (`GraphicsSDK 0.5.0` 정식 승급)**: 기본 SNAPSHOT pin 및 `gui_sdk_required_version`을 `GraphicsSDK 0.5.0` (`681f0b33`)으로 승급하고 `0.2.0`~`0.5.0` 신규 RHI 기능을 단계적으로 통합한다.
  2. **`v1.0.0` Windows x64 (Win32 + D3D12) 우선 완성**: `GraphicsUI::Core`의 OS·GPU 비의존 경계를 엄격히 유지하면서 Windows 제품 완성·성능·안정성·API 동결을 완결한다.
  3. **`v1.1.0+` 크로스 플랫폼 플러그인 연동**: `1.0.0` 이후 `GraphicsUI::Core` ABI를 깨지 않고(SemVer MINOR) Linux(Vulkan/X11/Wayland)와 macOS(Metal/AppKit) 백엔드 및 Native Host를 순차 연동한다.

## 1. 버전별 마일스톤

| 버전 | 핵심 목표 | 주요 범위 | 완료 게이트 |
| --- | --- | --- | --- |
| **`v0.1.0`** | **`GraphicsSDK 0.5.0` 정식 승급 & 버전 체계 전환** | `CMakeLists.txt` `0.1.0`, `GUI_VERSION_*` 매크로, `dependencies.lock.json` & `.deps/sdk-stable-verified` `GraphicsSDK 0.5.0` (`681f0b33`), `SdkRenderer` 호환성 보정 | Windows Release CTest · D3D12 WARP/GTX · 설치 소비자 `0.1.0` · `audit_public_api` 0 위반 |
| **`v0.2.0`** | **현대 RHI 렌더링 경로 통합 (`SDK 0.3.0`/`0.5.0`)** | `SdkRenderer`에 Push Constants, Dynamic Buffer Offsets(`setDynamicOffsets`), `copyTextureToTexture`, 확장 Sampler 적용 | WARP/GTX 픽셀 동치성(max delta 0~1) + 전후 A/B 성능 매니페스트 봉인 |
| **`v0.3.0`** | **고급 UI 렌더링 & 비동기 리소스 (`SDK 0.2.0`/`0.4.0`)** | Stencil 비사각/라운드 클리핑, 3D Viewport `StoreOp`/Pipeline State 고도화, `allowConcurrentResourceCreation` 백그라운드 글리프/이미지 생성 | Stencil/비동기/장치손실 회귀 PASS + `native_resources=0` |
| **`v0.4.0`** | **Windows 5종 제품군 통합 고도화** | `gui_sdk_ide`, `gui_sdk_designer`, `gui_sdk_game_hud`, `gui_sdk_controls_gallery`, `gui_sdk_code_editor` 전 5종 신규 RHI 통합 & IDE↔Designer 왕복 편집 | 5종 앱 WARP + 물리 GPU GTX 1660 SUPER 검증 PASS |
| **`v0.5.0`** | **`1.0` API/ABI Freeze 초안 & 안정성 게이트** | `GraphicsUI::Core` 공개 API/ABI 동결 초안(`GUI_API_FREEZE_STAGE`), `0.5.0` SDK 기반 300+20초 장시간 안정성, 크로스 플랫폼 확장 경계 감사 | API/ABI 프로브 0 위반 + 300+20초 풀-천 안정성 매니페스트 봉인 |
| **`v1.0.0`** | **Windows GA 1.0 정식 릴리스** | `SemVer 1.0.0` 하위 호환 보증 개시, `GraphicsUI-1.0.0-win64.zip` 포터블 번들 & 설치 SDK `1.0.0`, 오프라인 문서·릴리스 게이트 100% PASS | Windows 사전 릴리스 게이트 100% PASS (Linux/macOS는 `1.1.0+` 명시) |
| **`v1.1.0`** | **Linux 크로스 플랫폼 연동 (1.0 이후)** | `1.0.0` Core ABI 유지 + Linux 물리 Vulkan(`P11-05`) + X11/Wayland Native Host(`P11-11`/`P11-18`) + PangoFT2/외부 IME | Linux 물리 Vulkan + 설치 소비자/번들 검증 |
| **`v1.2.0`** | **macOS 크로스 플랫폼 연동 & 3-OS CI (1.0 이후)** | Metal 제품 렌더러(`P11-06`) + AppKit Native Host(`P11-11`) + 3-OS CI 매트릭스(`P19-04`) + 3-OS 외부 소비자(`P19-03`) | macOS 물리 Metal + 3-OS CI 매트릭스 PASS |

## 2. `v1.1.0+` 크로스 플랫폼 확장을 위한 필수 불변 수칙

1. **`GraphicsUI::Core` 순수성 유지**: `include/graphics-ui/core/*.hpp`에 OS/GPU 네이티브 헤더 및 타입 노출 금지 (`tools/audit_public_api.py --check` 매 버전 강제).
2. **`SdkRenderer`의 RHI 중립성 유지**: `v0.2.0`~`v0.3.0`에서 도입하는 Push Constants, Dynamic Buffer Offsets, Stencil, 동시 리소스 생성은 모두 `GraphicsSDK` 공용 RHI API만 사용하며 D3D12 직접 호출을 추가하지 않음.
3. **Host 추상화 유지**: 모든 제품 앱의 입력·DPI·IME·창 이벤트는 `ApplicationHost`를 통해 Core로 전달하여 추후 X11/Wayland/AppKit 브리지 연동을 보장.
4. **기존 로드맵 정본 보존**: [DEVELOPMENT_TASKS.json](DEVELOPMENT_TASKS.json)의 기존 `P11`~`P19` 멀티 OS 상위 항목(`planned`/`blocked`)은 임의로 삭제하거나 완료 처리하지 않고 버전 마일스톤과 추적 연결.

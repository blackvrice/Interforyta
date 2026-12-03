# `v0.3.0` 마일스톤 보고서 (`P11-24`): `GraphicsSDK 0.2.0`/`0.4.0` Stencil 비사각 클리핑 및 백그라운드 동시 리소스 생성

- **작성일**: 2026-12-03
- **작업 ID**: `P11-24` ([버전 개발 로드맵](VERSION_ROADMAP.md) `v0.3.0`)
- **버전 전환**: `GraphicsUI` `0.2.0` → **`0.3.0`** (`GraphicsSDK 0.5.0` `681f0b33` 기반)

## 1. 구현 범위

`GraphicsUI::Core`의 OS·GPU 비의존 경계(41헤더·428심볼, 0 OS/GPU 의존성)를 유지하면서 `GraphicsUI::SdkRenderer`([renderer.hpp](../include/graphics-ui/sdk/renderer.hpp), [renderer.cpp](../src/sdk/renderer.cpp))에 `GraphicsSDK 0.2.0`과 `0.4.0` 핵심 기능을 통합했다.

1. **D24S8 Stencil 비사각 클리핑 + `StoreOp::DontCare` (`Renderer::renderStencilClippedBatches`)**:
   - `gfx::Format::D24UNormS8UInt` 임시 깊이/스텐실 첨부에 `StoreOp::DontCare` (`store` 및 `stencilStore`)를 적용해 오프스크린 임시 스텐실 저장 대역폭을 절감.
   - Pass 1 (`stencil_mask`): `ColorBlendAttachment::writeMask = 0` + `StencilOp::Replace` + `setStencilReference(1)`로 임의 비사각/라운드 폴리곤 마스크 기록.
   - Pass 2 (`stencil_clipped_rect`): `CompareOp::Equal` + `setStencilReference(1)` + Push Constants + Dynamic Buffer Offsets로 마스크 내부에만 UI 배치 렌더링.
2. **Opt-in 백그라운드 동시 텍스처 생성 (`Renderer::uploadViewportBatchConcurrent`)**:
   - `Options::allow_concurrent_resource_creation`을 `gfx::DeviceDesc::allowConcurrentResourceCreation`으로 전달(미활성화 시 `ErrorCode::unsupported_capability` 명시 거부).
   - 최대 4개의 워커 스레드(`std::thread`)에서 `device.createTexture` + `device.createBuffer` + row-pitch 픽셀 패킹을 병렬 수행하고, 소유(UI) 스레드에서 단일 커맨드 리스트로 일괄 GPU 업로드·제출.
3. **`Capabilities` 확장**: `stencil_clipping`, `concurrent_resource_creation` 노출.

## 2. 실제 검증 결과 (Windows x64 · MSVC 19.44 · Release)

### 2.1 Stencil 비사각 클리핑 & 워커 스레드 동시 텍스처 업로드 (`tests/sdk_v030_advanced_rhi_tests.cpp`)

| 어댑터 / 검증 모드 | 다이아몬드 Stencil 내부/외부 픽셀 | 4 워커 스레드 × 16 텍스처 동시 생성 | 결과 |
| --- | --- | --- | --- |
| Microsoft Basic Render Driver (WARP, `validation=true`) | `interior=6385` exact · `exterior=17535` clear | **16/16 exact (`validation_errors=0`)** | **PASS** |
| NVIDIA GeForce GTX 1660 SUPER (`validation=true`) | `interior=6385` exact · `exterior=17535` clear | **16/16 exact (`validation_errors=0`)** | **PASS** |
| NVIDIA GeForce GTX 1660 SUPER (`validation=false`) | `interior=6385` exact · `exterior=17535` clear | **16/16 exact** | **PASS** |

### 2.2 전체 회귀 및 공개 API 감사

| 검증 항목 | 결과 | 세부 내용 |
| --- | --- | --- |
| Core ABI 프로브 + `sdk_adapter_warp_*` CTest (`sdk_adapter_warp_v030_advanced_rhi` 포함) | **15/15 PASS** | 전체 SDK WARP 회귀 통과 |
| `0.3.0` 설치 Core 튜토리얼 & 오프라인 문서 (`test_p19_docs_and_tutorial.py`) | **4/4 PASS** | `GraphicsUI 0.3.0 quickstart OK (root=264x64)` |
| 공개 API 경계 감사 (`audit_public_api.py --check` + 단위 테스트) | **3/3 PASS** | `version=0.3.0`, `headers=41`, `symbols=428`, `violations=0` |

## 3. 다음 마일스톤
- **`v0.4.0`**: 5종 Windows 제품 앱(`gui_sdk_ide`, `gui_sdk_designer`, `gui_sdk_game_hud`, `gui_sdk_controls_gallery`, `gui_sdk_code_editor`) 통합 고도화 및 전체 WARP/물리 GPU 검증.

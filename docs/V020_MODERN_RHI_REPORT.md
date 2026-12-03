# `v0.2.0` 마일스톤 보고서 (`P11-23`): `GraphicsSDK 0.3.0`/`0.5.0` 현대 RHI 경로 통합

- **작성일**: 2026-12-03
- **작업 ID**: `P11-23` ([버전 개발 로드맵](VERSION_ROADMAP.md) `v0.2.0`)
- **버전 전환**: `GraphicsUI` `0.1.0` → **`0.2.0`** (`GraphicsSDK 0.5.0` `681f0b33` 기반)

## 1. 구현 범위

`GraphicsUI::Core`의 OS·GPU 비의존 경계(41헤더·428심볼, 0 OS/GPU 의존성)를 100% 유지하면서 `GraphicsUI::SdkRenderer`([renderer.hpp](../include/graphics-ui/sdk/renderer.hpp), [renderer.cpp](../src/sdk/renderer.cpp))에 `GraphicsSDK 0.3.0`/`0.5.0` 현대 RHI 기능을 통합했다.

1. **Push Constants (`0.3.0`) + Dynamic Buffer Offsets (`0.5.0`) 배치 렌더링 (`Renderer::renderModernRhiBatches`)**:
   - 정적 단위 사각형(unit quad) 정점 버퍼 1개 + 단일 동적 상수 버퍼(`256B * N`, `BindingLayoutEntry::dynamicOffset = true`) + `PushConstantRange{16, slot=1, space=0, All}` 파이프라인을 구성.
   - `CommandList::bindResources`를 프레임당 **단 1회**만 호출하고, 각 UI 배치마다 디스크립터 재할당 없이 `setDynamicOffsets` + `setPushConstants` + `draw(6)`만 수행.
2. **GPU-to-GPU 부분 텍스처 복사 (`Renderer::copyTextureRegionGpu`)**:
   - `GraphicsSDK 0.3.0` `CommandList::copyTextureToTexture`를 통해 CPU 왕복 없이 `ViewportImage`의 지정 부분 영역을 오프스크린 타깃에 직접 복사하고 소스/대상 상태 전이 및 경계·`stale_viewport` 검증 수행.
3. **확장 `StaticSampler` 적용 및 `Capabilities` 노출**:
   - `StaticSampler`에 `SamplerMipFilter::Nearest`, `maxAnisotropy=1`, `SamplerCompareOp::None`, `SamplerBorderColor::TransparentBlack` 명시 적용.
   - `Capabilities`에 `push_constants`, `dynamic_buffer_offsets`, `gpu_texture_copy` 노출.

## 2. 실제 검증 결과 (Windows x64 · MSVC 19.44 · Release)

### 2.1 픽셀 동치성 · GPU 복사 · A/B 프레임 시간 (`tests/sdk_modern_rhi_tests.cpp`)

| 어댑터 / 검증 모드 | 픽셀 동치성 (`256x192`, 16배치) | GPU 복사 (`24x20`) | 기존 `renderGeometry` P50 (64배치) | 신규 `renderModernRhiBatches` P50 (64배치) |
| --- | --- | --- | --- | --- |
| Microsoft Basic Render Driver (WARP, `validation=true`) | **49,152 px exact (`max_delta=0`)** | **480/480 exact** | `1.3222 ms` | `3.6727 ms` (SW 래스터라이저 64 draw 오버헤드) |
| NVIDIA GeForce GTX 1660 SUPER (`validation=true`) | **49,152 px exact (`max_delta=0`)** | **480/480 exact** | `2.0684 ms` | `2.7039 ms` |
| **NVIDIA GeForce GTX 1660 SUPER (`validation=false`, Release)** | **49,152 px exact (`max_delta=0`)** | **480/480 exact** | `1.3306 ms` | **`1.2979 ms`** (`-2.46%`) |

### 2.2 전체 회귀 및 공개 API 감사

| 검증 항목 | 결과 | 세부 내용 |
| --- | --- | --- |
| Core ABI 프로브 + `sdk_adapter_warp_*` CTest (`sdk_adapter_warp_modern_rhi` 포함) | **14/14 PASS** | `11.61s` |
| `0.2.0` 설치 Core 튜토리얼 & 오프라인 문서 (`test_p19_docs_and_tutorial.py`) | **4/4 PASS** | `GraphicsUI 0.2.0 quickstart OK (root=264x64)` |
| 공개 API 경계 감사 (`audit_public_api.py --check` + 단위 테스트) | **3/3 PASS** | `version=0.2.0`, `headers=41`, `symbols=428`, `violations=0` |

## 3. 다음 마일스톤
- **`v0.3.0`**: `GraphicsSDK 0.2.0` **Stencil 비사각/라운드 클리핑 & 3D Pipeline State(`StoreOp`)** 및 `0.4.0` **`allowConcurrentResourceCreation` 백그라운드 비동기 리소스 생성**을 통합한다.

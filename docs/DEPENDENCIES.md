# Interforyta Dependency Policy

## 핵심 원칙

1. **Core 완전 독립성**: `Interforyta::Core`는 OS API(Win32/X11/Wayland/AppKit), GPU API(D3D12/Vulkan/Metal), 외부 UI 프레임워크(Qt/ImGui/RmlUi/Slint) 및 다른 자체 SDK에 대한 필수 의존성이 **0**이다.
2. **GPU SDK 격리**: `Graphoryta` 의존성은 `Interforyta::Renderer`에만 한정한다.
3. **단일 프로세스 단일 SDK**: `Interforyta::Renderer`와 상위 엔진은 `EXTERNAL` 또는 `PACKAGE` 모드를 통해 정확히 하나의 `Graphoryta::Core` 구현 타깃을 공유한다. 중복 GPU SDK 타깃은 CMake 구성 단계에서 즉시 `FATAL_ERROR`로 차단한다.

## SDK 의존성 매트릭스

| SDK | 관계 | 기본값 | 용도 |
|---|---|---|---|
| **Graphoryta v0.3.1** | 선택적 (Renderer 전용) | `INTERFORYTA_BUILD_RENDERER=OFF` | GPU RHI, Command, UploadRing, RenderGraph, SwapChain |
| **Axiontela v0.3.0** | 선택적 (Core 성능 가속) | `INTERFORYTA_USE_AXIONTELA=OFF` | `axiontela::Arena`(FrameArena), `axiontela::JobSystem`(UiFramePipeline) |
| **GraphicsSDK 0.0.1 Snapshot** | 역사적 재현용 (`SNAPSHOT`) | `INTERFORYTA_GRAPHORYTA_MODE=SNAPSHOT` | 과거 실험 및 P11~P35 스냅샷 회귀 재현 |
| **Nexoryta / Cytoryta / Dynamoryta / Navoryta / Cognoryta / Mathoryta** | **의존성 없음 (금지)** | — | Core에 직접 필수 의존성 추가 금지 |
| **Qt / Dear ImGui / RmlUi / Slint** | 연구·비교 대상 격리 | `GUI_BUILD_*=OFF` | 벤치마크 비교 전용 |

상세 외부 핀 및 라이선스 고지는 [dependencies.lock.json](../dependencies.lock.json) 및 [THIRD_PARTY_NOTICES.md](../THIRD_PARTY_NOTICES.md)를 따른다.

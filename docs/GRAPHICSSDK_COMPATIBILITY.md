# GraphicsSDK 호환성

## SDK 공급 모드

| 설정 | 기본값/범위 | 공급·책임 |
|---|---|---|
| `GUI_SDK_MODE=SNAPSHOT` | 기본값; 제품/연구 | GraphicsUI가 기존 manifest 검증을 하고 별도 SDK target을 빌드한다. 제품은 verified stable pin만 허용. |
| `GUI_SDK_MODE=EXTERNAL` | 명시 opt-in; `GUI_BUILD_SDK_ADAPTER=ON`, 연구 모드 금지 | 소비자가 먼저 제공한 정적 `GraphicsSDK::Core`를 그대로 링크한다. UI가 SDK source/snapshot을 추가하거나 consumer의 GFX 옵션을 변경하지 않는다. |

소스 통합 예:

```cmake
# 소비자 프로젝트에서 SDK의 backend/테스트 설정을 먼저 결정한다.
set(GFX_BUILD_TESTS OFF)
set(GFX_BUILD_EXAMPLES OFF)
add_subdirectory(path/to/GraphicsSDK sdk-build)

set(GUI_BUILD_SDK_ADAPTER ON)
set(GUI_SDK_MODE EXTERNAL)
add_subdirectory(path/to/GraphicsUI ui-build)
target_link_libraries(my_app PRIVATE GraphicsSDK::Core GraphicsUI::SdkRenderer)
```

설치 SDK를 사용하는 경우 `add_subdirectory(…GraphicsSDK…)` 대신
`find_package(GraphicsSDK 0.0.1 EXACT CONFIG REQUIRED)`를 **동일 소비자 scope**에서 호출한다.
UI 어댑터는 현재 build-tree 대상이며 어댑터 설치/export는 P19-02 범위다.

External mode는 기존 SDK가 없거나 정적 라이브러리가 아니거나 별도 `GraphicsSDKCore`가 공존하면 구성 단계에서 실패한다. 소스 target의 SDK project version 또는 `find_package`가 보고한 version은 정확히 `0.0.1`이어야 한다. 실제 빌드에서는 `gfx::version` 및 renderer API 컴파일·링크를 확인하며 실행 시 SDK fingerprint를 반환한다. 버전 0.0.1이 같다고 다른 revision/컴파일 설정의 binary가 ABI 호환된다는 뜻은 아니다. 소비자가 같은 target의 헤더/라이브러리/컴파일 설정 및 재빌드를 책임진다. 별도 SDK를 링크하거나 임의 native ABI를 공유하지 않는다.

External mode에서 `GUI_SDK_SOURCE`를 지정하거나 `GUI_SDK_COMPATIBILITY=ON`이면 거부한다. 기존 snapshot 빌드 폴더에서 전환할 때는 새 폴더를 사용하거나 `-U GUI_SDK_SOURCE`로 캐시를 제거해야 한다. Snapshot mode에서 선행 SDK target이 있으면 구성 단계에서 거부한다. Core-only는 SDK 입력/링크를 필요로 하지 않는다. SDK 공급 방식과 별도로 P11-02의 `Renderer::createExternal`이 host Device·기본 graphics queue·submit/fence 수명을 연결한다. P11-03은 동일 SDK device의 RGBA8 image/일반 render target 및 실제 queue fence 연결을 제공한다. [외부 이미지/target](P11_EXTERNAL_IMAGE_TARGET.md). P11-04는 동일 SDK의 host-acquired RGBA8 SwapChain buffer를 렌더링하고 host Present를 지원한다. [외부 D3D12 표면](P11_D3D12_EXTERNAL_SURFACE.md). P11-05는 같은 pin/공급 모드로 Vulkan backend 및 별도 SPIR-V profile을 사용한다. [Vulkan 검증 범위](P11_VULKAN_RENDERER.md). [P11-01 검증 및 재현](P11_EXTERNAL_SDK_TARGET.md) · [P11-02 외부 컨텍스트](P11_EXTERNAL_DEVICE_CONTEXT.md).

## 기본 snapshot 정책

안정 기준 SHA: `9ae01bb7cd7d5dae23f1064b20ee6641e0117848` (0.0.1).
`dependencies.lock.json`을 원본으로 관리한다. 제품 어댑터는 기본으로 GraphicsUI의
`.deps/sdk-stable-verified`에서 schema 2 snapshot을 읽는다. 다른 snapshot 경로를 쓰려면
`GUI_SDK_SOURCE`를 지정한다. 선행 실험의 기본값은 `.deps/sdk-stable`이다.

안정 source manifest SHA-256:
`02086f5212a09856d2714645f796a0367da74791c5dd8eb0e94acb07160fa07a` (build 입력 30개).
안정 export 명령은 Git 아카이브에 검증된 CRLF 설정을 적용한다. 호스트의 Git 줄바꿈 기본값이 달라도 기존 고정 파일 해시를 재현한다.
내용 변경 거부, source 경로 보호 및 실제 CMake negative control은
[Phase 0 완료 보고서](research/PHASE0_REPORT.md)의 최신 결과를 따른다.

2026-10-27 제한 범위 검증:

- Windows/MSVC 19.44 Release에서 public API probe 빌드.
- D3D12 hardware, WARP, hardware validation: quad/scissor의 모든 4,096 pixel 확인.
- 제출 후 caller resource 해제, fence 대기/readback, 최종 resource count 0 확인.
- validation run의 오류 count 0. raw 기록은 `benchmarks/results/runtime/2026-10-27/sdk-*.json`.

2026-11-18 P2-11 검증에서 같은 안정 SDK를 빌드하고 D3D12 하드웨어·WARP의 인덱스 UI geometry, DirectWrite 글리프, RGBA atlas, scissor·합성·GPU 타임스탬프를 확인했다. 25개 프레임 전체가 CPU 기준과 일치했다. 다른 크기의 두 프레임을 제출한 뒤 펜스와 readback을 검사했고, WARP 장치를 새 세대로 복구해 같은 UI를 출력했다. [P2-11 검증 범위와 실행 증거](research/SDK_RENDERER_REPORT.md)

2026-11-24 P5-01은 같은 안정 SDK로 제품 어댑터를 빌드해 D3D12 하드웨어·WARP 화면 밖 RGBA8 사각형과 미지원 오류·명시적 Mock 대체를 검증했다. [P5-01 제품 경로](SDK_RENDERER.md)

P5-06에서 고정 SDK의 D3D12 프레임 티켓·숨긴 Win32 swapchain 리사이즈와 WARP·GTX 장치 제거·복구를 검증했다. 실제 표시, 외부 Viewport와 Vulkan·Metal GPU 실행은 후속 검증 범위다. [제품 자원 수명 검증](SDK_RENDERER.md#p5-06-검증)
원본 SDK는 다른 개발 작업으로 갱신될 수 있으며 현재 HEAD와 stable pin을 동치로 두지 않는다.
최신 SDK 별도 CI는 아직 구축 전이다. [로드맵 CI 계획](ROADMAP.md#16-ci와-sdk-업데이트-계획)을 따른다.

업데이트: 새 SHA 별도 export → public API diff → Adapter 조정 → 함께 재빌드 → CPU/GPU/consumer 회귀
→ 지원 상태 기록 → stable lock 갱신. ABI가 다르면 기존 binary를 혼용하지 않는다.

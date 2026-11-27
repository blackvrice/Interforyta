# P11-03 DrawImage / 외부 Texture·Render Target

P11-02의 같은 Device/graphics queue에 대한 submit/fence 계약을 사용한다. **GPU 소스와 출력은 호스트의 SDK 텍스처**이며 UI가 CPU 픽셀 복사나 별도 SDK Device를 만드는 경로가 아니다. 이 작업은 일반 same-device RGBA8 offscreen texture의 직접 render/sample 계약이다. 외부 swapchain/presentation, 물리 GPU 및 Vulkan/Metal 실제 수용은 P11-04 이후. 아래 구현·결과는 P11-03 당시 기록이다. P11-04에서 별도 external image shader를 도입해 물리 GPU의 정확한 UV 경계 샘플 선택을 보정하고, D3D12 host swapchain 경로를 추가했다. [P11-04 후속 계약·재현](P11_D3D12_EXTERNAL_SURFACE.md).

## 1. Core 이미지 명령

`graphics-ui/core/render.hpp`에 SDK/OS와 독립적인 `ImageHandle{owner,generation,value}` 및
`DrawImage{bounds, image, uv, tint}`를 추가했다. 모든 ID 항목이 0이 아니어야 하며 UV는 [0,1] 내부의 nonempty normalized source rectangle이다. UV는 component transform/DPI와 무관한 텍스처 좌표이고, destination bounds는 기존 logical layout/paint transform·clip을 따른다. Straight RGBA tint는 텍스처의 각 RGBA 채널을 곱하며 visual opacity는 tint alpha에 적용한다.

Core는 image handle의 native resource를 소유하거나 lookup하지 않는다. Mock은 immutable DrawImage와 clip/visible bounds를 기록하고 zero-alpha/zero-extent는 그리기에서 제거한다. 잘못된 UV·identity는 기존 transactional recording 규칙으로 거부한다. `DisplayList::containsImages()`는 실제 draw visibility와 별개로 이미지 명령이 존재함을 표시한다. 기존 GXML/GCSS schema에서 이미지 속성을 자동 추가하지 않았다; GXML/Designer 지원 범위 확대는 P14/P16으로 추적한다.

## 2. SDK API와 계약

```cpp
#include <graphics-ui/sdk/external_context.hpp>
// renderer = Renderer::createExternal(...).value();
// sourceTexture와 outputTexture는 호스트가 renderer와 동일한 SDK Device에서 생성.
auto registered = renderer->registerExternalImage(sourceTexture);
if (!registered) return; // handle error
graphics_ui::core::DrawImage draw{
    {10, 20, 320, 180}, *registered, {0, 0, 1, 1}, {255, 255, 255, 255}};
// RenderNode에 draw를 포함해 DisplayList를 생성한 뒤:
auto receipt = renderer->submitExternalFrame(displayList,
    {outputTexture, gfx::ResourceState::ShaderRead}, {0, 0, 0, 0});
// receipt->fence: 실제 host graphics queue fence. Host는 같은 queue에서
// 후속 command를 submit하거나 필요한 시점에 wait한다.
```

- `registerExternalImage`는 host Device의 단일 샘플·단일 mip/layer·2D RGBA8 texture strong pointer만 수용한다. 최신 SDK의 확장 description에서는 차원, mip/layer/depth/sampleCount도 검사한다. Stable SDK의 기본 공개 description은 해당 제한 구조다. 비-RGBA8, depth, multisample/subresources, backbuffer, foreign device는 거부한다. 같은 device의 ShaderRead 자격/owner는 SDK command list의 **미제출** transition으로 검증한다. 등록 시 host texture state/timeline은 변경하지 않는다. 호스트는 픽셀을 초기화하고 동일 queue에서 생산을 제출할 책임이 있다. UI는 등록의 성공을 텍스처 내용 유효성 또는 GPU 완료의 대체로 간주하지 않는다.
- 모든 DrawImage 명령의 ID를 renderer owner/device generation/registry로 대조한다. malformed, 다른 renderer, 제거·퇴역 세대의 핸들을 거부한다. 잘려 있거나 alpha 0인 명령도 논리 identity를 검사한다. registry가 보유한 strong pointer는 `unregisterExternalImage`로 해제되며 ID는 재사용하지 않는다. 이미 성공 submit된 작업은 SDK native batch가 완료 fence까지 필요한 native resource를 유지한다.
- 실제 표시가 있는 image batch만 같은 queue에서 ShaderRead로 transition해 원본 texture를 직접 bind/sample한다. 성공 submit 후 소스는 ShaderRead에 남으며 이후 host가 필요한 상태로 전환한다. Point clamp 및 normalized UV crop을 사용한다. 순서가 인접하고 clip 및 image ID가 같은 경우만 batch를 합친다. image/solid/gradient/shadow/glyph/기존 viewport 배치가 painter order를 보존한다.
- 기존 source-over의 3 plane과 resolve를 재사용한다. viewport shader의 image branch는 straight sample × tint를 사용하며 기존 viewport의 white vertex tint는 그대로다. 외부 image 자체는 CPU texture upload가 없다. glyph atlas 또는 geometry staging 등 기존 필요한 UI 데이터는 여전히 업로드한다. 새로운 texture 내부 content가 display list에 의해 불변으로 보장되지 않으므로 image 명령이 있는 프레임은 completed pixel cache와 prepared geometry cache를 우회한다. 호스트가 기록 이후 submit 전에 source/target 상태를 변경하면 SDK의 observed-version 검사에 따라 stale recording이 거부되며 UI receipt를 발행하지 않는다.
- `submitExternalFrame`은 renderer가 보유한 화면 밖 target 대신 host가 제공한 **동일 Device의 RGBA8 renderTarget texture** 전체를 clear 후 새 UI 결과로 작성한다. 별도 CPU readback/Present를 하지 않고 실제 fence와 frame stats/extent/revision을 반환한다. 마지막 state는 ShaderRead(기본), RenderTarget, CopySource 또는 Common 중 명시 선택한다. 기존 target 내용을 load/preserve하는 overlay 모드는 아직 없으며 host가 소스(scene texture)와 다른 출력 texture를 제공한다. 입력 image 또는 viewport와 출력의 동일 texture pointer alias를 거부한다. SDK owner/resource-state 검사는 실제 명령 기록에도 적용한다.
- 렌더링 전 외부 타깃 또는 image가 다른 Device면 submit을 하지 않는다. 기록 단계에서 필요한 private 준비/캐시·atlas는 기존과 같이 해제/재사용할 수 있지만 성공 프레임으로 게시되지 않는다. 외부 target은 일반 texture이며 swapchain buffer는 ShaderRead 검증에서 거부한다.
- `Selection::capabilities.external_images` 및 `external_render_target`로 지원 범위를 확인한다. 외부 Device의 direct/host-coordinated submission을 모두 그대로 사용한다. Host submission decline, SDK submit failure, 외부 Device loss는 기존 오류로 반환한다.

**Zero-copy의 의미:** DrawImage 원본을 다시 CPU staging/readback 하지 않고 같은 native resource를 샘플링한다. 외부 타깃은 호스트 texture에 UI를 직접 기록하고 CPU readback 없이 반환한다. Source-over 중간 GPU attachment는 합성 알고리즘에 필요한 GPU 자원으로, host texture를 CPU로 복제하는 작업과 다르다. GPU time 개선/프레임 속도 우위를 이번 기능 검사로 주장하지 않는다. 새 배치 metadata와 shader tint 계산의 비용은 통합 P18에서 동일 조건으로 계측한다. 개발 스냅샷의 공개 variant와 DisplayList 구조가 변경되어 소비자는 재빌드해야 하며 ABI 안정화는 P19이다.

## 3. 실제 검증 방법

Windows VS2022 x64 Developer PowerShell, 별도 빌드 경로.

```powershell
cmake -S . -B out/p11-image-replay -G "Ninja Multi-Config" -DGUI_BUILD_SDK_ADAPTER=ON -DBUILD_TESTING=ON
cmake --build out/p11-image-replay --config Release --parallel 6
ctest --test-dir out/p11-image-replay -C Release --output-on-failure

python tests/test_external_sdk_target.py --source . --sdk-source D:/source/GraphicsSDK `
  --scratch out/p11-image-consumer-replay --cmake (Get-Command cmake).Source `
  --generator "Ninja Multi-Config" --configuration Release --warp --context --images
```

- Core Mock에서 identity, UV, transform/opacity/clip, invalid bounds/UV, 실패 보존, alpha 0 및 설치 소비자 API를 검사한다.
- WARP 소비자는 SDK의 host upload로 만든 네이티브 텍스처(패딩 포함)를 등록한 뒤 crop/clip/DPI/point sample/tint/alpha/Texel 갱신 및 ordered draw, glyph batch를 실제 GPU output과 CPU oracle/기존 glyph reference로 대조한다.
- consumer target의 CopySource/ShaderRead/RenderTarget 상태, host submission decline, host-side state version 변경 후 실패/재시도, foreign/stale/invalid format/alias 및 제출 이후 source/target 수명을 검증한다. SDK 검증 오류 증가 0을 확인한다.
- GPU 테스트는 WARP 소프트웨어 렌더러의 화면 밖 경로이다. 추가 물리 장비·native present는 P11-04, P11-05/06에서 검증한다.


## 4. 실제 결과 — 2026-11-27

GraphicsUI 시작 커밋 `1db1d806b86d8b724a46718e78411298f80ca7ed`. VS 2022 MSVC 19.44.35228, CMake 4.3.1, Ninja Multi-Config Release/x64. 고정 SDK pin `9ae01bb7cd7d5dae23f1064b20ee6641e0117848`은 기존 manifest 30개를 그대로 검증했고, 실제 최신 SDK HEAD `95967d2ea3c2412fa1b51ee21a2e8fcee0759a59` source와 별도 install package도 각각 소비했다. SDK 사용자 기존 수정은 건드리지 않았다.

| 검증 | 결과 |
|---|---|
| 고정 Release 전체 빌드/CTest | 101/101 통과 (새 이미지, 기존 context, Mock/WARP 픽셀·수명/캐시·미디어/게임 smoke 및 Core/연구 회귀 포함) |
| 고정 SDK WARP 외부 이미지 | 1,061 assertions · 640 exact pixels, 이 중 alpha blend oracle 256픽셀, 최대 채널 차 0 |
| 최신 SDK source consumer | 4/4 CTest · 이미지 1,063 assertions/640 exact pixels, max delta 0 |
| 최신 SDK installed consumer | 4/4 CTest · 이미지 1,063 assertions/640 exact pixels, max delta 0 |
| SDK 없는 Core/GXML | 6/6 (Core render 및 기존 compiler/IR/Document/LSP/Designer) |
| 설치 Core 독립 소비자 | 1/1, 새 논리 DrawImage Mock 실행, Core-only cache에 SDK 입력 없음 |
| MSVC Release AddressSanitizer | 5/5 (Core render, Mock, WARP, shared context와 external image), image 1,061/640 max delta 0 |

최신 SDK의 2개 추가 assertion은 multi-mip image/target 명시 거부다. 고정 SDK는 해당 description 필드가 존재하지 않는다. 외부 이미지/target 검사에서 실제 host callback fence, native CopySource/ShaderRead/RenderTarget 계약, UV crop/clip·fractional DPI·straight alpha/transparent clear·tint·painter order/glyph, UI 내부 cache 우회, stale resource update 실패 후 정상 재시도, in-flight unregister/host target readback 및 teardown에 대한 검증을 통과했다. Common 반환은 SDK transition 계약으로 허용하지만 이번 실기 state fixture의 세 state와 구분한다. 외부 image-only target 제출의 UI texture upload bytes 및 UI readback bytes는 각각 0, 합성은 actual SDK submit 1회다. Host pixel oracle을 위한 별도 readback은 UI 통계와 혼동하지 않는다. Validation 오류 증가 0.

고정 SDK fingerprint `f087dfc25690055367ae4df0fbb8d3b9533b348522ce3450e5d20997d0416f5d`; 최신 SDK source/installed fingerprint `8c31153515136da38fc23ea9335fd49d20b3d9bb642c0863be74961e4df292f3`. 기존 pin/실패/벤치마크 원자료를 변경하지 않았다. 초기 이미지 검사(685 assertions/320 exact)와 확대된 최종 검사 기록 모두 보존. ASan Release에는 기존 MSVC C5072(debug symbols 미포함) 경고가 있으며 성능/장시간 수용의 대체가 아니다.

[원자료 및 sha256 manifest](../benchmarks/results/phase11/2026-11-27/external-image-target-01/manifest.json).

**P11-03 완료 (Windows WARP, 동일 device RGBA8 offscreen source/target).** P11-04 물리 D3D12/외부 render path 검증, P11-05/06 Vulkan/Metal과 외부 실제 표면 및 제품 load 합성은 후속 범위다.

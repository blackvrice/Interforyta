# GraphicsSDK Adapter 실험 계약

기준: [고정 소스](https://github.com/blackvrice/GraphicsSDK/tree/9ae01bb7cd7d5dae23f1064b20ee6641e0117848),
namespace `gfx`, public include `graphics/Graphics.hpp`, target `GraphicsSDK::Core`, version `0.0.1`.
원본 소스와 Git 상태를 수정하지 않는다. UI Core/Layout은 SDK API나 GPU 헤더를 직접 포함하지 않는다.

| 필요한 기능 | 실제 공개 API | 상태 |
|---|---|---|
| backend/capability | backendCompiled, enumerateAdapters, Device::caps | 있음, backend별 실제 support 별도 |
| buffer/texture | createBuffer/createTexture, write/read, footprint | 있음 |
| shader/pipeline | compileHlsl, createGraphicsPipeline, vertexLayout, alphaBlend | 있음; HLSL bootstrap은 Windows DXBC |
| command recording | createCommandList, begin/end, transition, begin/endRenderPass, draw/drawIndexed | 있음 |
| texture/resources | bindTexture/bindResources, bindingLayout | 있음 |
| clipping | setScissor | 직사각형 있음; 임의 path clip은 추가 경로 필요 |
| completion | queue::submit/wait/waitIdle, Fence | 있음 |
| timing | writeTimestamp/resolveTimestamps/elapsedGpuMilliseconds | caps.timestampQueries 확인 필요 |
| offscreen/presentation | render-target texture, Surface/SwapChain | 있음, OS/backend별 검증 별도 |

초기 probe는 opaque quad + rect scissor, full RGBA readback와 fence 후 자원 해제만 검증한다.
resource transition과 rowPitch를 준수하고 모든 Result 오류를 처리한다. submit 후 caller 자원을
해제해도 GPU 완료까지 수명이 보존되는지 확인한다. UI text/atlas/blend/배칭은 아직 probe 범위가 아니다.

UI RenderCommand의 최종 형식은 Phase 2/3에서 결정한다. 현재 probe를 final Adapter API로 고정하지 않는다.
SDK의 Unsupported/DeviceLost/Timeout은 상위 정책에서 구분하며 가짜 성공이나 0 timestamp로 대체하지 않는다.

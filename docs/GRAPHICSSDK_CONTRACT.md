# GraphicsSDK 어댑터 계약과 선행 실험

기준: [고정 소스](https://github.com/blackvrice/GraphicsSDK/tree/9ae01bb7cd7d5dae23f1064b20ee6641e0117848),
namespace `gfx`, public include `graphics/Graphics.hpp`, target `GraphicsSDK::Core`, version `0.0.1`.
원본 소스와 Git 상태를 수정하지 않는다. UI Core/Layout은 SDK API나 GPU 헤더를 직접 포함하지 않는다.

안정 build 입력 30개의 정렬된 경로/SHA-256 manifest도 `dependencies.lock.json`에 고정한다.
schema 2 snapshot은 commit/mode/manifest/실제 파일을 검증하며, 기존 파일 변경·누락·추가를 거부한다.
receipt의 hash만 다시 써도 stable lock과 다르면 거부한다. CMake configure에 검증을 연결하고
build 입력 변경 시 재검증하도록 구성한다. source-only export는 SDK 원본과 경로가 겹칠 수 없다.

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

초기 probe는 opaque quad·사각 scissor·RGBA readback·펜스를 검증한다. P2-11 어댑터는 UI `Frame.paint`를 정점·인덱스·인접 배치로 변환하고 이미지와 DirectWrite 글리프의 RGBA atlas를 바인딩한다. SDK `rowPitch`를 사용하고 resource transition과 `Result`를 검사한다. 제출 후 호출자 소유권을 놓고 펜스까지 자원이 유지됨을 확인했다. WARP 장치 제거 후 CPU 계획에서 GPU 자원을 재생성했다. [P2-11 규약](research/SDK_RENDERER_PROTOCOL.md) · [P2-11 검증 결과](research/SDK_RENDERER_REPORT.md)

안정 D3D12 `alphaBlend`는 RGB에 source-over 계수를 적용하며 출력 alpha 채널에는 source alpha를 쓴다. P2-11 실험은 alpha가 0인 texel에서 기존 RGBA를 보존한다. P5-03 제품 DisplayList는 다중 색 대상과 resolve를 사용해 실제 대상 alpha를 누적하고 straight RGBA8을 반환한다. [합성 계약](SDK_RENDERER.md#displaylist-합성과-dpi)

제품 경로는 Core의 불변 `DisplayList`를 받아 D3D12 RGBA8 화면 밖 사각형을 출력한다. 어댑터는 UI 오류 코드와 SDK의 네이티브 오류 값을 반환한다. 호출자가 Mock을 허용하면 지원 범위 밖의 일부 요청을 기록 경로로 돌릴 수 있다. [제품 어댑터 계약](SDK_RENDERER.md)

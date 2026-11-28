# P11-04 D3D12 외부 GPU 렌더링 / 호스트 표면

## 1. 구현 계약

P11-02의 동일 SDK Device/default graphics queue와 P11-03의 논리 DrawImage를 실제 D3D12 SwapChain에 연결한다. 이 문서는 P11-04의 역사적 RGBA8 범위이며, P11-05에서는 native BGRA8 borrowed surface와 Vulkan backend를 별도로 연결했다. [Vulkan 후속](P11_VULKAN_RENDERER.md). `Renderer::submitExternalSurfaceFrame`은 **호스트가 이미 acquire한 현재 RGBA8 swapchain buffer**에 UI를 기록하고 `gfx::ResourceState::Present`로 돌려놓은 뒤 실제 SDK fence와 프레임 통계를 반환한다. 호출 예시는 호스트의 단일 그래픽 큐에서 scene 생산을 먼저 submit했다고 가정한다.

```cpp
// hostSwapchain, renderer, displayList는 기존 호스트 소유 객체.
// displayList의 DrawImage는 같은 Device의 host scene texture를 등록한 ID.
auto acquired = hostSwapchain->acquire();
if (!acquired) return; // handle SDK error
auto receipt = renderer->submitExternalSurfaceFrame(displayList, *acquired, {0, 0, 0, 255});
if (!receipt) return; // handle UI error, do not present failed frame
auto presented = hostSwapchain->present(); // Host owns presentation.
if (!presented) return; // handle SDK error
// Host manages acquired-buffer release, fence completion, resize and teardown.
```

- `Selection::capabilities.external_surface_frames`는 borrowed context에만 광고한다. `surface_frames`는 기존 UI-owned surface와 별개다. 일반 external target API는 계속 일반 RGBA8 texture만 수용하고 backbuffer는 거부한다. 대상의 extent는 SDK texture description에서 읽는다.
- UI는 호스트 HWND, SwapChain의 생성/acquire/present/resize/파괴를 담당하지 않는다. 호스트는 실제 current backbuffer만 공급하고, renderer와 동일 Device/기본 graphics queue, 생성 스레드 계약을 유지해야 한다. UI-direct 및 host-coordinated 제출 모두 같은 경로이며 후자는 동기 single-use `HostSubmission`으로 실행한다.
- SDK의 미제출 `Present` transition으로 backbuffer/owner/version을 확인한다. null·일반 texture·foreign device·이미 퇴역한 backbuffer를 거부하고, callback이 제출을 거절하거나 Present로 기록의 acquisition/version을 무효화한 경우 성공 receipt를 발행하지 않는다. 대상과 image/viewport source의 alias도 허용하지 않는다. 정상적으로 다시 acquire한 버퍼는 재시도할 수 있다.
- 기록에서 UI의 display list batching, scissor, RGBA16Float source-over attachment/resolve를 재사용한다. source는 같은 native GPU texture에서 직접 읽고, 출력은 host backbuffer 자체에 기록한다. API는 UI의 별도 readback, ticket 또는 Present를 만들지 않는다. UI의 geometry/glyph 등 필요한 upload는 여전히 별도다. 기존 대상 내용을 load/preserve하는 in-place overlay가 아닌 전체 clear/compose이며 host scene은 별도 sampleable texture로 전달한다.
- borrowed surface command list는 `reuse_command_lists=true`여도 보관하지 않는다. 이미 submit된 SDK batch는 GPU fence까지 native 자원을 유지한다. 호스트는 buffer reference 해제 및 fence 관리를 수행한 뒤 renderer가 살아 있는 동안에도 resize/retire할 수 있다. UI가 외부 device를 destroy/recover하지 않는다.

## 2. 실제 물리 GPU에서 발견한 UV 경계 회귀

첫 GTX 1660 SUPER 실행에서 P11-03의 일반 external image fixture가 `(6,5)`의 기대 RGBA `(0,255,0,255)` 대신 `(0,0,0,255)`를 출력했다. 기존 viewport용 음수 UV 표현(`-3-u`)의 역변환과 point sampler에서 정확한 텍셀 경계 선택이 WARP와 물리 GPU에서 달라졌다. 처음 실패 log를 보존했다.

외부 DrawImage에만 일반 normalized UV와 별도 `ImagePS`/texture-only binding을 사용한다. `GetDimensions`와 `Texture2D.Load`로 텍셀을 직접 고른다: clamp된 UV × 크기를 half-open 구간의 `floor`로 변환하되, float 연산으로 정수 경계에서 벗어난 경우 texel 단위 상대 4×float epsilon 이내를 정수 경계로 정규화한다. 마지막 texel 인덱스는 texture extent에 clamp한다. tint와 source-over는 그대로 유지한다. 이 명시적인 boundary tie rule은 pixel oracle 허용 오차를 높인 것이 아니다. 기존 viewport shader의 경로는 분리된다. 이미지 전용 pipeline은 최초 유효 image registration 때 생성하여 기존 image 없는 사용자의 추가 pipeline 생성 비용을 피한다.

기존 실패 픽셀을 포함한 혼합 fixture와 경계 직전/정확한 경계/직후를 추가 검증했다. GPU 성능 개선을 주장하지 않는다. 실제 비용/장시간 workload 수용은 후속 벤치마크에서 검증한다.

## 3. 검증 방법

VS2022 x64 Developer PowerShell에서 검증된 기존 SDK pin을 준비하고 새 빌드 경로에서 실행한다. GPU 테스트는 serial 실행한다. hidden Win32 host는 foreground를 요구하지 않는다.

```powershell
cmake -S . -B out/p11-surface-replay -G "Ninja Multi-Config" -DGUI_BUILD_SDK_ADAPTER=ON -DBUILD_TESTING=ON
cmake --build out/p11-surface-replay --config Release --parallel 6
ctest --test-dir out/p11-surface-replay -C Release --output-on-failure
& ./out/p11-surface-replay/Release/gui_sdk_external_image_tests.exe --hardware
& ./out/p11-surface-replay/Release/gui_sdk_external_surface_tests.exe --hardware
python tests/test_external_sdk_target.py --source . --sdk-source D:/source/GraphicsSDK `
  --scratch out/p11-surface-consumer-replay --cmake (Get-Command cmake).Source `
  --generator "Ninja Multi-Config" --configuration Release --warp --context --images --surface --hardware
```

`gui_sdk_external_surface_tests`: 호스트가 같은 native Device에서 8×8 RGBA8 scene texture를 실제 GPU render pass로 blue/green clear한다. UI DrawImage/rectangle/alpha overlay를 현재 80×48, 이후 96×56 host buffer에 그린다. host의 독립 CopySource readback으로 CPU oracle과 모든 채널을 대조한다. no-wait submit→host Present, declined/stale 기록·retry, renderer 생존 중 bounded resize, UI-direct/host-coordinated, host chain destruction 이후 stale 거부 및 같은 Device의 offscreen 지속 동작을 확인한다. UI receipt에는 1 submission, 0 texture-upload bytes, 0 readback bytes가 있어야 한다. 검증 전후 SDK validation error count가 동일해야 한다.

## 4. 실제 결과 — 2026-11-27

GraphicsUI 시작 커밋 `b0a3c27caa4cf3b592dbceaf3273fbc356476621`, Windows x64, MSVC 19.44.35228, CMake 4.3.1, Ninja Multi-Config Release. Stable pin `9ae01bb7cd7d5dae23f1064b20ee6641e0117848`의 기존 30개 manifest 입력 검증. 현재 SDK source HEAD `95967d2ea3c2412fa1b51ee21a2e8fcee0759a59`; SDK의 기존 사용자 테스트 수정과 pin은 변경하지 않았다.

| 고정 SDK 실제 D3D12 | WARP (Microsoft Basic Render Driver) | 물리 GPU (NVIDIA GeForce GTX 1660 SUPER) |
|---|---:|---:|
| 일반 external image/target assertions | 1,131 | 1,131 |
| 일반 image exact pixels (blend subset 256) | 704 | 704 |
| host surface assertions | 23,847 | 23,847 |
| host surface exact pixels | 23,808 / 23,808 | 23,808 / 23,808 |
| 모든 최대 채널 차이 | 0 | 0 |
| Host Present / resize | 6 / 1 | 6 / 1 |
| validation, zero-copy, lifetime | PASS | PASS |

다섯 pixel oracle에는 resize/retire 이후 offscreen 대조가 포함되며 Host Present 6회 중 1회는 stale 기록을 검증하기 위한 host-side invalidation이다. 생성한 HWND는 hidden 상태를 유지했다. SDK SwapChain/Present API 성공 및 직접 native buffer pixels를 검증했지만 실제 데스크톱 표시, presentation latency나 오랜 churn은 측정하지 않았다.

| 회귀 / 공급 모드 | 결과 |
|---|---|
| 고정 SDK Release 전체 | 102/102 CTest (192.80초; Core/연구 회귀, 게임/미디어/도킹, 기존 SDK/WARP 및 외부 표면 포함) |
| 현재 SDK source 소비자 | 7/7 CTest — WARP/GTX 각각 표면 23,847 assertions / 23,808 exact pixels 및 이미지 1,133 / 704 exact pixels; 채널 차 0 |
| 현재 SDK installed 소비자 | 7/7 CTest — 동일 각 adapter metrics, 별도 SDK archive와 동일 fingerprint 확인 |
| 공급 모드 negative / Core-only | 11/11 구성 거부 및 Core-only configure 통과 |
| MSVC Release ASan | 5/5 Mock, WARP 일반 렌더, context, images, surface; WARP surface 23,847/23,808, image 1,131/704, max delta 0; C5072 debug symbols 경고 있음 |

고정 fingerprint `f087dfc25690055367ae4df0fbb8d3b9533b348522ce3450e5d20997d0416f5d`; 최신 source/installed fingerprint `8c31153515136da38fc23ea9335fd49d20b3d9bb642c0863be74961e4df292f3`. 최신 SDK 이미지 검사에 확장 texture description 거부 2개가 추가된다. 모든 최종 실제 GPU fixture에서 SDK validation error 증가 0, receipt의 UI texture upload/readback 0, host 및 UI submit owner와 lifetime 검증이 통과했다. 초기 물리 이미지 실패, 초기 및 최종 surface 결과와 빌드/회귀 raw logs를 별도 증거 폴더에 그대로 보존했다.

**상세 로그 추가 채증 (2026-11-27):** 첫 102/102 통과의 192.80초 전체 요약은 보존했다. 뒤이은 `ctest -N` 목록 조회로 첫 실행의 `LastTest.log`가 148바이트 목록 로그로 바뀌어, 해당 원본 파일도 그대로 보존했다. 별도 verbose 로그 경로로 동일 테스트 102/102(167.18초)를 한 번 더 수행하고 전체 상세·console·독립 소비자 빌드 로그를 새 파일로 추가했다. 최초 성공을 재채증 결과로 대체하지 않는다.

[원자료 및 SHA-256 manifest](../benchmarks/results/phase11/2026-11-27/external-d3d12-surface-01/manifest.json).

**P11-04 완료 (Windows D3D12 WARP/GTX; 일반 RGBA8 target 및 호스트 소유 RGBA8 swapchain).** 실제 화면 표시/다중 표면, load/preserve, 장기 physical resize/churn(P9-06/P11-09), Vulkan(P11-05), Metal(P11-06), CI(P19-04)는 별도의 미완료 수용 조건을 유지한다. 단일 bounded resize를 P9-06 장기 memory gate의 결과로 사용하지 않는다.

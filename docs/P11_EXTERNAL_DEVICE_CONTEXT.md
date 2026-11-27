# P11-02 외부 Device / Queue / Command / Fence 컨텍스트

P11-01 build target 공급 계약에 이어 **호스트가 이미 만든 GraphicsSDK Device 및 단일 graphics queue**에서 UI의 기존 offscreen 렌더러를 실행한다. GPU target/Texture 공유, host SwapChain/Surface 합성은 P11-03 이후이며, 다중 queue 및 다른 backend 공유를 이번 완료로 간주하지 않는다.

## 1. 공개 진입점

호스트는 기존 [GraphicsSDK 공급 방식](GRAPHICSSDK_COMPATIBILITY.md#sdk-공급-모드)에 따라 SDK와 UI 어댑터를 같은 target에 연결한다. 기존 `renderer.hpp`만 사용하는 owned renderer API는 계속 SDK include 없이 사용할 수 있다. 외부 컨텍스트 코드에서는 SDK 전용 `<graphics-ui/sdk/external_context.hpp>`를 포함하고 `GraphicsSDK::Core`를 직접 링크한다.

```cpp
#include <graphics-ui/sdk/external_context.hpp>

// Host owns this shared reference; SDK createDevice gives a unique_ptr.
auto unique = gfx::createDevice(hostDeviceDescription);
if (!unique) // handle SDK error
    return;
auto device = std::shared_ptr<gfx::Device>(std::move(*unique));

graphics_ui::sdk::Options uiOptions;
uiOptions.adapter_class = device->caps().softwareAdapter
    ? graphics_ui::sdk::AdapterClass::software
    : graphics_ui::sdk::AdapterClass::hardware;

// Synchronous host-controlled submission (default submission owner).
auto renderer = graphics_ui::sdk::Renderer::createExternal(
    {device, &device->queue(), graphics_ui::sdk::SubmissionOwner::host,
     [](void*, graphics_ui::sdk::HostSubmission& request) noexcept {
         auto submitted = request.submit();
         // The real gfx::Fence can be observed here; renderer receives the
         // same success/error. Not calling submit() declines this frame.
         (void)submitted;
     }, {}}, uiOptions);
```

호스트가 렌더러 자체의 동기 submit을 선택할 수도 있다: 같은 Device·queue를 공급하고
`SubmissionOwner::renderer`와 빈 callback/user_data를 지정한다. `Selection::device_ownership`과
`submission_owner`로 실제 계약을 확인한다. Owned D3D12는 `renderer/renderer`, Mock은 device ownership `none`이다.

## 2. 수명 및 검증 계약

- Device 공유는 실제 Device 수명을 소유하는 `std::shared_ptr<gfx::Device>`이다. 빈 제어 블록의 non-owning alias는 생성 시 거부한다. 임의 no-op deleter 등으로 실제 수명을 보장하지 않는 참조를 공급해서는 안 된다. UI는 참조를 보유하지만 호스트가 만든 Device를 직접 복구, 제거 또는 별도 Device로 대체하지 않는다. 생성·기록·submit·wait·종료는 SDK device 생성 스레드에서 진행한다.
- `createExternal`은 비어 있는 Device/queue, 다른 Device나 기본 graphics queue가 아닌 queue, 부적절한 submit callback/owner, 옵션/adapter class/exact ID 불일치, unsupported backend/target을 자원 생성 전에 거부한다. SDK thread check의 `gfx::InvalidState`는 external creation의 `invalid_state`로 전달하며, 생성된 Renderer의 off-thread 작업은 기존 `wrong_thread`를 유지한다.
- 호스트가 생성한 device의 caps를 사용하고 별도 adapter enumeration/device creation은 하지 않는다. D3D12 offscreen만 제공하며 external mode에서 Mock 대체, UI removal/recovery 및 UI 소유 SwapChain/Surface API는 거부한다. validation을 요청하면 호스트가 이미 켠 경우만 수용한다. validation 오류 수와 native resource statistics는 공유 device 전체의 진단값이지 UI 단독 집계가 아니다.
- Renderer만 UI 전용 command list를 만들고 닫는다. HostSubmission 요청은 callback 동안만 유효하며 외부로 반환, 보존하거나 thread를 바꿔 지연 실행하지 않는다. callback은 `noexcept`이고 Renderer 재진입/파괴를 하지 않는다. 요청의 `submit()`을 정확히 한 번 호출하면 실제 SDK queue submit 결과를 얻는다. callback이 임의의 native fence를 renderer에 반환하거나 다른 queue에서 UI 명령을 제출할 수 있는 경로는 없다. 잘못된 thread/중복 호출은 queue 접근 전 거부하며 정상 첫 호출 결과는 보존한다.
- callback이 제출하지 않으면 `submission_declined`이다. PendingFrame 슬롯 및 UI fence는 게시하지 않는다. 호스트 자체 작업을 하지 않았다면 queue timeline도 전진하지 않는다. SDK submit 실패는 실제 error로 전달하고 rollback은 기존 private upload reservation/list lease 취소 규칙을 따른다. 사전 준비된 private cache가 남을 수 있으나 제출 성공으로 기록하지 않는다. SDK가 이미 실행 뒤 Signal 실패한 경우의 native batch 보유는 SDK 계약에 따른다.
- `submitFrame`의 살아 있는 `FrameTicket`에서 `Renderer::frameFence(ticket)`를 호출하면 실제 `gfx::Fence`를 비소비 조회한다. host callback의 반환 fence와 같다. SDK stable/최신에서 `Fence.device`는 device/queue owner 토큰이므로 임의 비교·재구성보다 값을 그대로 사용한다. `device->queue().wait(fence)`로 필요할 때 동기화할 수 있다. UI frame → host command → 다음 UI frame은 같은 timeline 순서를 유지한다. pending ticket query는 아직 finish/discard되지 않은 동일 renderer·generation에 한정된다.
- 여러 in-flight frame과 reverse finish, cancel, timeout/invalid wait 재시도에서 슬롯 수명 보존. Renderer가 먼저 파괴되어도 SDK submitted batch가 fence completion까지 native resource를 보유한다. UI는 host queue에 별도 idle signal을 추가하지 않고 공유 Device 참조를 해제한다. host가 Device를 보유하고 있다면 UI 종료 후 native 작업 및 wait/readback을 계속할 수 있다.
- Device loss 시 남아 있는 old frame은 `device_lost`. Host가 SDK에서 새 Device를 복구하고 새 external Renderer를 만든다. 새 Renderer는 old FrameTicket을 wrong_device로, 새 SDK queue는 old native fence를 WrongDevice로 거부한다. 기존 owned Renderer의 자체 recovery/generation 경로는 보존한다. 동일 인스턴스 context reattach는 P11-08에서 다룬다.

## 3. 검증과 재현

검증 target: `gui_sdk_external_context_tests`. 기존 provider source/installed fixture에서도 `--warp --context`를 선택하면 동일 C++ 검사 소스를 해당 consumer SDK에 링크해 실행한다. Windows WARP offscreen 소프트웨어 GPU이며 물리 GPU/외부 presentation/Vulkan/Metal 수용을 대신하지 않는다.

```powershell
# Visual Studio x64 Developer PowerShell; 기존 run과 새 출력 경로 분리
cmake -S . -B out/p11-device-replay -G "Ninja Multi-Config" -DGUI_BUILD_SDK_ADAPTER=ON -DBUILD_TESTING=ON
cmake --build out/p11-device-replay --config Release --target gui_sdk_external_context_tests gui_sdk_adapter_tests gui_sdk_adapter_lifetime_tests
ctest --test-dir out/p11-device-replay -C Release -R '^sdk_adapter_warp_' --output-on-failure

python tests/test_external_sdk_target.py --source . --sdk-source D:/source/GraphicsSDK `
  --scratch out/p11-device-external-replay --cmake (Get-Command cmake).Source `
  --generator "Ninja Multi-Config" --configuration Release --warp --context
```

`--make-program`은 Ninja가 PATH에 없을 때 지정한다. SDK stable pin과 최신 source revision을 각각 기록하며 원자료는 새 경로에 보존한다.


## 4. 실제 실행 결과 — 2026-11-27

GraphicsUI 기반 커밋 `10c9e8ec611275529712f7da1b45fe99d6f73066`; MSVC 19.44.35228, CMake 4.3.1, Ninja Multi-Config Release/x64. 기존 pin `9ae01bb7cd7d5dae23f1064b20ee6641e0117848`의 30개 manifest를 다시 검증했다. 최신 SDK source HEAD는 `95967d2ea3c2412fa1b51ee21a2e8fcee0759a59`이며 source checkout 기존 사용자 수정은 빌드·기록 범위를 변경하지 않았다.

| 실행 | 결과 |
|---|---|
| stable SDK 외부 context | 1/1 CTest, 646 검사·576 exact RGBA 픽셀. 호스트 callback/직접 제출, 4개 in-flight, 역순 finish/discard, foreign/native fence, wrong thread, 재진입, duplicate/decline, device loss, host validation, host 종료 수명 |
| stable SDK 기존 경로 | 13/13 CTest (Core, registry, provider/pin, Mock, WARP, owned recovery와 Viewport/composition/upload/command/preparation reuse) |
| 최신 SDK source 외부 소비자 | 3/3 CTest (Mock, WARP, 새 context 646 검사·576픽셀) |
| 최신 SDK 별도 설치 패키지 소비자 | 3/3 CTest (Mock, WARP, 새 context 646 검사·576픽셀), source와 동일 fingerprint |
| MSVC AddressSanitizer Release | 4/4 CTest (Core, Mock, WARP, 새로운 context 646 검사·576픽셀) |

stable 별도 SDK fingerprint `f087dfc25690055367ae4df0fbb8d3b9533b348522ce3450e5d20997d0416f5d`.
최신 source 및 installed SDK fingerprint `8c31153515136da38fc23ea9335fd49d20b3d9bb642c0863be74961e4df292f3`.
Host 자체 copy의 전체 8-byte reference 일치, 같은 큐 timeline 및 UI 파괴 이후의 wait/추가 작업, native resource 수립 전후 비교를 확인했다. 실제 host device removal 뒤 SDK submit failure를 전달했고, host의 새 Device에서는 old ticket과 old native fence를 거부했다. 호스트가 이미 validation을 켠 경우 오류 수 증가 0. Release 및 ASan에서 동일 기능 검사 통과.

초기 negative test는 옵션의 backend를 바꾸면서 기존 exact_adapter의 backend를 유지해 `invalid_argument`가 먼저 반환됐다. 실패를 기록하고 두 조건을 독립적으로 검증하도록 fixture에서 해당 exact_adapter를 제거했다. 제품의 원래 invalid-options 거부 순서나 완료 기준을 완화하지 않았다. 최종 기록만 현재 완료 근거로 사용한다.
ASan은 Release `/EHsc /fsanitize=address`로 빌드했고 C5072(디버그 정보 미포함) 경고가 있었다. ASan 검사는 실제 실행의 범위만 보증하며 장기 메모리/성능 수용 또는 미측정 플랫폼을 대체하지 않는다.

[원자료, 실패 및 검증 manifest](../benchmarks/results/phase11/2026-11-27/external-device-context-01/manifest.json).

주 검증 결과의 범위는 Windows 공통 graphics queue/offscreen이다. P11-03 외부 Texture/Target 및 P11-04 이후 native renderer integration, P11-05/06 다른 backend, P11-08 context recovery 확장, P11-10 세 OS 외부 통합 검증은 미완료로 유지한다.


## 5. 최종 소유권 경계 보강

위 원자료의 성공 기록을 보존한 뒤 non-owning aliasing shared_ptr(Device, callback data)와 직접 제출 경로에서 null pointer이지만 제어 블록을 보유한 callback state를 명시적으로 거부했다. 세 독립 negative assertion을 추가했으며, SDK/renderer 성공 경로의 submit·lifetime 계약은 그대로다. 원래 경로와 같은 SDK artifact를 사용해 제품·테스트 바이너리를 다시 빌드하고 새 로그에 검증했다.

| 최종 코드 실행 | CTest | 외부 컨텍스트 검사 / 정확 픽셀 |
|---|---|---:|
| stable Release 선택 회귀 (context 포함) | 13/13 | 649 / 576 |
| 최신 SDK source 독립 소비자 | 3/3 | 649 / 576 |
| 최신 SDK installed 독립 소비자 | 3/3 | 649 / 576 |
| stable ASan | 4/4 | 649 / 576 |

최종 stable 선택 회귀는 새 context와 기존 Core, registry, pin rejection, Mock, WARP 및 owned recovery/cache tests를 포함한다. P11-01 nested source/installed provider configure/build 검사는 CMake 입력 변경 없이 이전 13/13 회귀에서 이미 실행했다. 최신 SDK source/installed의 기존 target과 context executable 모두 최종 코드로 재링크 및 실행했다. [최종 원자료와 지문](../benchmarks/results/phase11/2026-11-27/external-device-context-02/manifest.json).

**P11-02 완료**: SDK 안정·현재 revision의 동일 device/graphics queue·host controlled submission·실제 fence·수명/거부/손실 회귀. 외부 Texture/Target 합성 및 실기·다른 backend는 신규 ID에서 계속한다.

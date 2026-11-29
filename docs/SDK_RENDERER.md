# GraphicsSDK 렌더 어댑터

`GraphicsUI::SdkRenderer`는 기본 고정 GraphicsSDK 또는 소비자의 SDK target에서 공개 C++ API를 사용하는 선택형 빌드 타깃이다. 애플리케이션은 `<graphics-ui/sdk/renderer.hpp>`를 포함하고 타깃을 링크한다. 일반 인터페이스는 Core의 불변 `DisplayList`와 어댑터 전용 타입을 사용한다. Core 설치 패키지는 SDK 없이 사용할 수 있다. 어댑터의 설치와 배포는 P19-02에서 추적한다.

## 빌드와 실행

GraphicsUI 루트에서 실행한다. 로컬 SDK 체크아웃은 고정 커밋 객체를 포함해야 한다. `prepare_sdk.py`는 그 커밋에서 빌드 파일을 별도 경로로 내보낸다.

```powershell
python tools/prepare_sdk.py D:/source/GraphicsSDK --destination .deps/sdk-stable-verified
cmake -S . -B out/sdk-adapter -DGUI_BUILD_SDK_ADAPTER=ON -DBUILD_TESTING=ON
cmake --build out/sdk-adapter --config Release --target gui_sdk_adapter_tests
ctest --test-dir out/sdk-adapter -C Release -R '^sdk_adapter_(mock_contracts|pin_rejection|external_target_contracts)$' --no-tests=error --output-on-failure
```

이미 검증된 같은 스냅샷이 있으면 내보내기 단계를 생략한다. 다른 경로는 `GUI_SDK_SOURCE`로 지정한다. 기본 pin은 `9ae01bb7cd7d5dae23f1064b20ee6641e0117848`이고 구성 단계에서 빌드 입력 30개의 SHA-256을 검사한다. 제품 어댑터는 호환성 모드와 변조된 스냅샷을 거부한다. [SDK 호환성 정책](GRAPHICSSDK_COMPATIBILITY.md)

P11-01: 외부 소비자 프로젝트의 선행 `GraphicsSDK::Core`를 직접 사용하는 선택 방식은
`GUI_SDK_MODE=EXTERNAL`이다. [외부 공급 계약 및 예제](GRAPHICSSDK_COMPATIBILITY.md#sdk-공급-모드).
기본 snapshot/pin 경로는 그대로 유지한다.

P11-02: `<graphics-ui/sdk/external_context.hpp>`를 포함해 `Renderer::createExternal`에 host Device strong reference와 기본 graphics queue를 공급한다. UI 소유 기록/호스트 조정 제출 또는 UI 직접 제출을 선택하고 `frameFence`로 실제 fence를 조회한다. 외부 Device의 recovery/removal과 host swapchain 소유권은 UI에 없다. [외부 Device/Queue 수명 계약](P11_EXTERNAL_DEVICE_CONTEXT.md).

P11-03: `registerExternalImage`/ `unregisterExternalImage`는 외부 동일-device RGBA8 texture를 논리 ImageHandle과 연결한다. `DrawImage`가 UV·tint·alpha 및 painter order를 적용하고 `submitExternalFrame`이 호스트의 일반 RGBA8 render target에 직접 clear/compose해 GPU fence를 반환한다. 외부 target의 기존 content load/preserve는 별도 범위. [외부 이미지 및 target 계약](P11_EXTERNAL_IMAGE_TARGET.md).

P11-04: `Renderer::submitExternalSurfaceFrame`은 호스트가 acquire한 동일 Device의 RGBA8 swapchain backbuffer를 직접 clear/compose하며 `Present`로 돌려놓고 실제 fence를 반환한다. Host가 acquire/present/resize/destroy를 전담한다. `external_surface_frames`는 이 borrowed 경로이며 `surface_frames` (UI-owned)와 구분된다. [D3D12 외부 표면 계약 및 검증](P11_D3D12_EXTERNAL_SURFACE.md).

P11-05 차단(부분 구현·검증 완료): `Backend::vulkan`/`Route::vulkan`로 실제 SDK Vulkan Device를 선택한다. 오프라인 SPIR-V, Windows GTX (DirectWrite glyph 포함), Linux 격리 lavapipe/Xvfb XCB의 native BGRA8 borrowed surface를 실제 실행했다. `GFX_ENABLE_VULKAN=ON` 및 Vulkan-Headers가 필요하다. 일반 external image/target은 RGBA8, borrowed surface는 RGBA8/BGRA8이다. Linux에서 선택형 `GUI_ENABLE_LINUX_GLYPHS=ON`은 PangoFT2 native grayscale glyph를 활성화한다. 368,640픽셀 exact software oracle을 검증했으며 기본 OFF·Core 독립성은 유지한다. Linux 물리 GPU/native 화면 및 색 글꼴은 미완료. [Vulkan 구현과 검증](P11_VULKAN_RENDERER.md) · [Linux text provider](P11_LINUX_GLYPH_PROVIDER.md).

Windows WARP 캡처와 owned/external 수명 시험도 별도 대상에서 확인한다.

```powershell
cmake --build out/sdk-adapter --config Release --target gui_sdk_external_context_tests gui_sdk_external_image_tests gui_sdk_external_surface_tests gui_sdk_adapter_lifetime_tests
ctest --test-dir out/sdk-adapter -C Release -R '^sdk_adapter_warp_' --no-tests=error --output-on-failure
```

Visual Studio 기본 generator로 빌드했다면 로컬 하드웨어와 SDK validation을 각각 실행할 수 있다.

```powershell
& ./out/sdk-adapter/Release/gui_sdk_adapter_tests.exe --hardware
& ./out/sdk-adapter/Release/gui_sdk_adapter_tests.exe --validation
```

## 선택과 출력

1. `enumerateAdapters(Backend::d3d12)`로 장치의 종류와 backend에 종속된 ID를 조회한다. `Renderer::create()`의 기본값은 하드웨어 D3D12다. 소프트웨어 WARP는 `adapter_class = AdapterClass::software`로 지정한다. 특정 장치는 현재 목록에서 얻은 ID를 `exact_adapter`에 넣어 지정한다. 장치의 종류·ID, 인덱스 드로우, RGBA8 화면 밖 출력과 텍스처 바인딩 지원을 생성 시 확인한다.
2. `selection()`으로 실제 경로와 장치, 지원 기능 및 SDK 빌드 fingerprint를 확인한다. `render(list, target)`은 생성 스레드에서 호출한다. D3D12는 펜스 완료 후 SDK의 행 피치를 적용해 행 우선 RGBA8 픽셀을 반환한다. 대상의 크기와 RGBA8 초기 색을 프레임마다 지정할 수 있다.
3. DisplayList GPU 경로는 사각형, 등록 글꼴의 텍스트, 그리기 순서, DPI 변환과 중첩 사각형 클립을 지원한다. `selection().capabilities`에서 `display_list_source_over`와 `display_list_text`를 확인할 수 있다. 재생 과정에서 출력 픽셀이 없는 명령은 건너뛴다. 미등록 글꼴 ID, 기타 대상 포맷, 창 표시 요청에는 구분 가능한 오류가 반환된다.

명시적으로 `Fallback::mock`을 지정한 호출자는 지원되지 않는 백엔드·장치 종류·기능에 대해 생성 시 Mock을 받을 수 있다. 정확한 장치 지정, validation 활성화, 창 표시 요청은 생성 시 해당 조건의 오류를 반환한다. 이미 선택된 GPU의 특정 프레임에 미지원 명령이나 포맷이 있으면 `MockOutput`에 Core 렌더 기록과 이유를 담는다. Core 원본 클립을 보존하는 기록이며 픽셀은 생성하지 않는다. 다음 지원 프레임은 같은 GPU에서 처리한다. 잘못된 인수나 스레드, 장치 손실, 타임아웃, 메모리 부족 등은 오류로 전달한다.

## 프레임 티켓과 Win32 표면 수명

`submitFrame(list, target)`은 렌더러의 생성 스레드에서 GPU 작업을 큐에 넣고 `FrameTicket`을 반환한다. 이 시점부터 UI 트리와 DisplayList를 해제할 수 있다. 제출의 아틀라스·버퍼·텍스처는 SDK가 GPU 펜스까지 보유하고, 렌더러는 티켓마다 픽셀 읽기 버퍼를 보유한다. 크기가 다른 화면 밖 프레임도 서로 독립적인 티켓으로 완료할 수 있다.

`finishFrame(ticket)`은 펜스 완료를 기다린 뒤 RGBA8 이미지를 반환하고 티켓을 소비한다. `discardFrame(ticket)`은 펜스 완료 뒤 이미지 읽기를 생략하고 티켓을 소비한다. 기본 대기는 30초이며, 0 ms는 즉시 검사한다. `timeout` 뒤에는 같은 티켓을 다시 사용할 수 있다. 한 렌더러에 미수거 티켓 네 개를 보관하며, 추가 요청은 `queue_full`을 반환한다. 다른 렌더러에서 발행한 티켓은 `wrong_device`, 소비·폐기·무효화된 티켓은 `stale_frame`을 반환한다.

Win32 호스트는 생성 스레드의 살아 있는 HWND를 `attachSurface({window, width, height})`에 전달하고 표면 연결 또는 렌더러가 끝날 때까지 창을 보유한다. `submitSurfaceFrame(list, clear)`는 현재 swapchain 버퍼에서 읽어올 티켓을 생성하고 백버퍼를 Present 상태로 되돌린다. 크기가 바뀌면 `resizeSurface()`가 제출된 표면 작업을 기다리고 기존 표면 티켓을 무효화한다. 기존 화면 밖 티켓은 계속 읽을 수 있다. 동일 크기는 기존 표면을 유지한다. `retireSurfaceFrames()`는 표면 GPU 작업과 티켓만 정리하고 HWND와 swapchain을 유지하므로 같은 창을 재부모화할 때 사용할 수 있다. `detachSurface()`는 swapchain도 해제한다. 표시에 사용하는 `presentSurface()`도 리사이즈·분리 시 마지막 제출까지 기다린다.

`resourceStatistics()`는 장치 세대, 미수거 티켓 수, SDK가 집계한 미완료 제출과 자원 할당을 반환한다. GPU가 이미 작업을 끝내도 읽히거나 폐기될 때까지 티켓은 미수거 상태에 남는다.

## Win32 Settings와 Viewport

`renderViewport(geometry, target)`는 호스트가 공급한 인덱스 지오메트리를 불변 RGBA8 GPU 이미지로 제출한다. 입력 배열은 호출 동안만 유효하면 된다. `DisplayListOptions::viewport`에 이미지와 논리 좌표의 사각형을 지정하면 해당 장면을 UI 아래에 그린다. 경계 밖은 잘라내고, 원본 텍셀 좌표와 픽셀 중심의 샘플링 규칙을 유지하며, RGBA8 알파는 source-over에 반영한다. 사용하는 렌더러와 장치 세대가 같아야 한다. 빈 이미지, 다른 렌더러 이미지, 복구 이전 이미지에는 각각 `invalid_argument`, `wrong_device`, `stale_viewport`를 반환한다.

`uploadViewport(TextureView)`는 CPU의 straight RGBA8을 같은 종류의 불변 이미지로 제출한다. 입력 바이트는 호출이 반환된 뒤 해제하거나 다시 쓸 수 있다. 유효한 행 길이와 버퍼 크기를 검사하며, 패딩이 있는 입력의 픽셀만 복사한다. 동일 큐의 후속 합성이 올바른 순서로 읽고, 이미지 핸들이 해제돼도 이미 제출된 GPU 작업은 완료까지 자원을 보유한다. [Media Editor 사용 예](MEDIA_EDITOR.md#p9-03-실제-비디오-preview)

`renderDepthViewport()`는 호스트가 투영한 동차 클립 좌표 `(x, y, z, w)`와 불투명 RGBA8 색의 인덱스 삼각형을 받아 RGBA8/D32 렌더 패스에 제출한다. 유한 좌표, 유효 인덱스와 크기를 검증하고 `Less` 깊이 검사 및 쓰기를 사용한다. 결과는 같은 렌더러의 `ViewportImage` 소유권과 장치 generation 검증을 따른다. `depth_viewport` capability를 확인하며 전용 파이프라인은 첫 호출에 생성한다. [Game Editor 사용 예](GAME_EDITOR.md#p9-05-node-graph와-3d-viewport)

`Options::reuse_viewport_textures`는 기본 `false`인 선택적 작업 집합 재사용이다. `renderViewport`·`uploadViewport`·`renderDepthViewport`의 RGBA8 출력과 3D 전용 D32 depth만 동일 크기·형식·용도별로 최대 12개, 명목 texel 64MiB 이내 유지한다. 살아 있는 `ViewportImage`의 자원은 덮어쓰지 않는다. 마지막 외부 이미지 소유권이 끝나면 이전 readback/Present와 다음 복사·렌더가 동일 SDK queue에서 순서대로 실행되므로 별도 GPU 대기 없이 재사용할 수 있다. 모든 슬롯이 사용 중이거나 새 크기가 예산을 넘으면 cache 외부에 일반 자원을 만든다. 유휴 슬롯만 퇴출하며 장치 복구 시 전체 작업 집합을 버린다. `resourceStatistics()`에는 cache 보유 자원의 실제 SDK 할당 크기도 포함되며 명목 64MiB는 VRAM residency/정렬을 포함한 전체 GPU 할당 상한이 아니다. 표면 분리는 cache를 정리하지 않고 렌더러 파괴 또는 세대 복구는 정리한다. Media/Game Editor는 선택적으로 활성화한다. [검증 범위](EDITOR_VIEWPORT_REUSE.md)

`Options::reuse_composition_targets` (기본 `false`)는 source-over의 premultiplied color/opacity/squared transmittance RGBA16Float 작업 타깃 세 장을 동일 크기에서 재사용하는 후보 옵션이다. 이 텍스처는 외부 이미지/티켓에 노출되지 않으며 같은 순서의 단일 큐에서 이전 resolve 이후 다음 clear를 수행한다. 새 크기에서는 3개를 완전히 생성한 뒤 캐시를 교체하고, SDK 제출 배치가 이전 native 자원을 fence 완료까지 유지한다. 한 extent의 세 타깃, 명목 texel 64MiB가 상한이며 초과 크기는 일반 uncached 경로를 사용하고 기존 작은 set을 보존한다. 장치 복구 시 이전 set을 삭제한다. `FrameStatistics::composition_targets_created/reused`는 실제 이 단계의 생성/재사용 수를 기록한다(각각 0 또는 3, 직접 불투명 경로는 둘 다 0). `resourceStatistics()`는 캐시의 실제 native allocation을 포함하며 정렬/driver residency를 명목 바이트와 혼동하지 않는다. [비교와 채택 판정](COMPOSITION_TARGET_REUSE.md)

`Options::reuse_upload_buffers` (기본 `false`)는 exact byte size CPU staging Buffer를 재사용한다. 현재 배치 예약 및 제출 fence 완료 여부를 확인하며 busy slot 또는 예산 초과는 대기 없이 transient Buffer를 새로 생성한다. 16개·명목 16MiB의 보유 한도, 새 생성 성공 후 idle slot 교체, 기록/제출 실패 시 예약 제거, device generation 복구 시 cache와 누계 초기화를 적용한다. `FrameStatistics::upload_buffers_created/reused`는 해당 frame staging 수, `resourceStatistics()`의 동명 누계는 Viewport·3D staging까지 포함하며 `retained_upload_buffers/bytes`는 명목 캐시 working set이다. [비교와 채택 판정](UPLOAD_BUFFER_REUSE.md)

`Options::reuse_command_lists` (기본 `false`)는 이전 제출의 fence 완료 후 SDK `begin()`으로 allocator 및 resource reference를 초기화한 Command List를 1개까지 보유한다. GPU 사용 중이면 대기 없이 신규 목록, 실패한 recording/submit은 폐기, timing ticket은 조회 성공 뒤에만 반환한다. Surface resize/retire/detach 전 backbuffer를 보유한 목록을 제거하고, device recovery 시 cache와 generation 카운터를 초기화한다. Drained `resourceStatistics()`는 완료 목록의 참조를 비우며, `FrameStatistics::command_lists_created/reused` 및 ResourceStatistics의 성공 누계·보유 개수로 실제 사용을 추적한다. [비교와 채택 판정](COMMAND_LIST_REUSE.md)

`Options::batch_clipped_glyphs`(기본 false)는 정수 픽셀 glyph geometry와 atlas texel을 동일하게 절단해 adjacent viewport-scissor batch를 합친다. 기존 제품은 clipped glyph가 없는 no-op이며 독립 clipped-screen 결과의 GTX 성능 gate 미달로 실험 옵션만 유지한다. `Options::reuse_prepared_geometry`(기본 false)는 exact command stream/target/DPI/viewport bounds/atlas revision으로 CPU geometry를 2개·명목 4MiB까지 보유하며 실제 viewport image/ticket을 캐시하지 않는다. font/atlas reset 및 새 device generation에서 비우고 현재 viewport의 owner/generation 검증은 유지한다. `FrameStatistics::clipped_glyph_quads/prepared_geometry_reused` 및 resourceStatistics의 geometry entry/bytes를 수집한다. Settings opt-in 채택, Game 미채택, Media smoke만 검증했다. [비교와 판정](PREPARATION_OPTIMIZATION.md)

생산자와 소비자의 명령은 같은 GraphicsSDK 그래픽스 큐에 순서대로 제출된다. 제출은 자신이 샘플링하는 GPU 텍스처를 펜스까지 보유한다. Viewport 교체 후에도 제출된 프레임은 이전 이미지를 유지한다. 다음 프레임은 새 이미지를 샘플링하고 Viewport 픽셀의 CPU 복사·재업로드를 생략한다. 이 API의 공유 범위는 동일 렌더러가 생산한 이미지이며, 다른 장치나 큐에서 생산한 native 텍스처를 가져오는 계약은 별도 과제다. [SDK-05](GRAPHICSSDK_REQUIREMENTS.md)

`presentSurface(list, clear, options, measure_gpu)`는 CPU 읽기 버퍼 없이 현재 백버퍼의 렌더 명령을 제출하고 SDK의 Present를 요청한다. 반환값에는 아래 시간과 제출·드로우·업로드 통계가 들어간다. 기본 호출은 GPU 타임스탬프 결과를 기다리지 않는다. 측정 요청에서는 Present를 호출한 뒤 제출 펜스를 기다린다. 이 펜스나 질의가 실패하면 이미 Present를 요청한 프레임에서도 오류가 반환될 수 있다.

| 지표 | 범위 |
|---|---|
| `prepare_submit_cpu_ms` | UI 표시 목록 준비, 장치/표면 검사, 명령 기록과 제출까지의 CPU 경과 시간 |
| `present_call_cpu_ms` | SDK Present 호출의 CPU 경과 시간 |
| `gpu_pass_ms` | D3D12 타임스탬프. 업로드 명령 뒤부터 UI 렌더와 알파 합성 해석 완료까지. 앞선 Viewport 생산, 텍스처 업로드, 타임스탬프 해석, Present와 데스크톱 표시는 범위 밖이다. |
| `gpu_query_wait_cpu_ms` | Present 호출 반환 이후 GPU 질의용 펜스 대기의 CPU 경과 시간. 질의를 끄거나 장치가 지원하지 않으면 두 GPU 질의 필드에 `null`을 기록한다. |
| `present_to_desktop_observation_ms` | `--observe`가 Present 시작부터 창 안의 기대 RGB 3개를 데스크톱에서 처음 읽기까지 잰 호스트 경과 시간. GDI 표본 주기와 호출 비용이 포함된다. 미관측, 비표시 모드, 하드웨어 스캔아웃 시각은 결측이다. |

Win32 예제를 빌드하려면 `GUI_BUILD_SDK_ADAPTER`와 `GUI_BUILD_CORE_EXAMPLES`를 함께 켠다.

```powershell
cmake -S . -B out/sdk-adapter -DGUI_BUILD_SDK_ADAPTER=ON -DGUI_BUILD_CORE_EXAMPLES=ON -DBUILD_TESTING=ON
cmake --build out/sdk-adapter --config Release --target gui_sdk_settings
& ./out/sdk-adapter/Release/gui_sdk_settings.exe
& ./out/sdk-adapter/Release/gui_sdk_settings.exe --verify --warp --recover --validation
& ./out/sdk-adapter/Release/gui_sdk_settings.exe --observe --recover
```

기본 실행은 Settings 창을 열고 Core 입력으로 제어를 갱신한다. `--verify`는 숨긴 창에서 CPU 픽셀 비교와 Present 호출을 검증한다. `--observe`는 활성 창을 바꾸지 않고 짧게 창을 띄우며, 가림 여부와 연속 프레임의 서로 다른 RGB 값을 확인한다. WARP는 `--warp`로 선택한다. `--recover`는 시험 목적으로 장치 손실을 주입한다. 당시 자동 시험에서 표시 검사 지점이 창에 덮이지 않아 표시 지연은 `null)로 남았다. 2026-11-25 사용자가 데스크톱 표시를 직접 확인하여 P5-07과 Windows D3D12 G5를 통과로 기록했다. [P5-07 상태](ROADMAP_STATUS.md#p5-07) · [DXGI flip 모델](https://learn.microsoft.com/en-us/windows/win32/direct3ddxgi/dxgi-flip-model)

2026-11-25 실행에서 Release CTest 50개, ASan 4개, SDK 없는 설치 소비자와 예제 4개가 통과했다. WARP와 GTX 1660 SUPER의 숨긴 창 validation에서 화면 밖 및 리사이즈·복구 후 swapchain 픽셀을 확인했고 validation 오류는 0건이었다. GPU 질의 한 표본에서 렌더 구간은 WARP 3.4201 ms, GTX 0.08768 ms였다. 두 장치 모두 표시 프레임의 CPU 픽셀 읽기량은 0바이트였다. [설정·시험 원자료](../benchmarks/results/phase5/2026-11-25/sdk-presentation-01/summary.json)

## 장치 재생성과 복구

`device_lost`를 관찰한 뒤 `recoverDevice()`를 호출한다. 어댑터는 같은 GPU에서 파이프라인과 연결된 swapchain을 재생성한다. 성공하면 세대를 올리고 이전 세대 티켓·GPU 아틀라스·완료 프레임 캐시를 무효화한다. CPU 글리프와 폰트 ID를 보존해 다음 실행에서 GPU 아틀라스를 다시 올린다. 재생성한 장치에서 호스트 창 검사나 구성 재생성이 실패하면 오류를 반환한다. 사라진 표면은 분리할 수 있고, 같은 복구를 다시 호출하면 구성 재생성을 재시도한다.

같은 프로세스에서 동일 어댑터를 사용하는 다른 D3D12 구성요소가 손실 장치의 참조를 잡고 있으면 장치 재생성이 실패할 수 있다. 호스트는 관련 객체를 정리한 뒤 복구를 재시도한다. `enable_device_loss_testing`을 명시했을 때만 `removeDeviceForTesting()`를 사용할 수 있다. [Microsoft D3D12 장치 수명 계약](https://learn.microsoft.com/en-us/windows/win32/api/d3d12/nf-d3d12-d3d12createdevice)

## DisplayList 합성과 DPI

`render(list, target, {.dpi_scale = 1.25})`로 논리 좌표 한 단위를 1.25 물리 픽셀로 그릴 수 있다. 기본값은 1이며, 양의 유한값만 받는다. 대상의 width와 height는 물리 픽셀이다. 좌표를 변환한 뒤 사각형의 왼쪽·위쪽 경계는 포함하고 오른쪽·아래쪽 경계는 제외한다. 픽셀 중심이 사각형과 모든 활성 클립 안에 있을 때 색을 기록한다. GPU scissor는 중첩 클립의 교집합을 적용하며, 같은 scissor를 쓰는 인접 명령을 원래 그리기 순서대로 제출한다.

합성 입력과 읽기 결과는 straight RGBA8이다. 사각형의 알파가 0이면 기존 픽셀에 영향이 없고, 알파가 255면 덮어쓴다. 반투명 사각형은 source-over로 합성한다. 색은 프리멀티플라이 상태로 누적한 뒤 읽기 전에 straight RGBA8로 환산한다. 투명 초기 색의 RGB는 그려지지 않은 픽셀에 그대로 남는다. 채널 값은 RGBA8 UNORM 수치로 계산한다.

고정 SDK의 기본 블렌드가 대상 알파를 덮어쓰므로 반투명 프레임은 프리멀티플라이 색, 누적 불투명도, 남은 투과율의 제곱을 GPU의 RGBA16F 대상 세 개에 함께 누적한 뒤 한 번 해석해 RGBA8을 만든다. 불투명 프레임은 RGBA8 대상에 직접 그린다. 반정밀도 중간값의 반올림은 GPU에 따라 달라질 수 있으며, 아래 픽셀 검증은 측정한 장면의 오차를 기록한다.

## 글꼴 등록과 글리프 아틀라스

Windows D3D12에서 `renderer.registerFont(1, "Segoe UI")`로 UTF-8 시스템 글꼴 패밀리를 `core::FontId`에 연결한다. 성공하면 `core::DrawText{{4, 2, 160, 24}, 1, 16, "Settings", {255, 255, 255}}`처럼 DisplayList에 글꼴 ID를 쓴다. 같은 이름과 ID의 재등록은 성공하고, 기존 ID의 변경은 오류다. 미등록 ID는 `unsupported_command`로 반환하며, 호출자가 허용한 Mock 경로에서는 원래 텍스트 명령을 기록한다. Windows 헤더와 함께 쓰는 소스에서는 Win32의 `DrawText` 매크로를 해제한 뒤 C++ 타입을 사용한다.

DirectWrite가 수평 무줄바꿈 레이아웃과 시스템 글꼴 대체로 실제 글꼴·글리프 위치를 결정한다. DPI를 적용한 크기로 정수 위치의 이진 알파 마스크를 만든다. 글리프 0은 네모 테두리로 표시한다. COLR v0 레이어는 기본 팔레트와 현재 그리기 순서를 적용한다. SVG·비트맵·COLRv1 컬러 표현과 글자 가장자리 안티앨리어싱은 별도 검증 범위다. [DirectWrite 글리프 위치](https://learn.microsoft.com/en-us/windows/win32/api/dwrite_3/nf-dwrite_3-idwritefactory4-computeglyphorigins%28dwrite_glyph_runconst_dwrite_measuring_mode_d2d1_point_2f_dwrite_matrixconst_d2d1_point_2f%29) · [DirectWrite 컬러 레이어](https://learn.microsoft.com/en-us/windows/win32/api/dwrite_3/nf-dwrite_3-idwritefactory4-translatecolorglyphrun)

렌더러는 물리 글꼴 참조, 글리프 인덱스, 물리 글자 크기와 측정 방식을 키로 마스크를 재사용한다. 아틀라스는 256×256 페이지를 세로로 최대 32개까지 붙인다. 글리프마다 가장자리에 한 픽셀을 비우며, 한 글리프에 허용되는 최대 크기는 254×254다. 새 마스크가 있으면 GPU 텍스처를 한 번 교체하고 펜스 완료 뒤 새 사본을 재사용한다. 바뀌지 않은 프레임은 기존 텍스처에서 읽는다.

Linux 선택형 PangoFT2 provider는 시스템 글꼴 검색·시각적 run·bidi/fallback/ligature·8-bit coverage atlas를 사용한다. 자동 줄바꿈 없이 기존 bounds로 clip하며 color glyph와 embedded NUL은 명시적인 미지원 오류를 반환한다. [Linux glyph 계약과 검증](P11_LINUX_GLYPH_PROVIDER.md).

`glyphAtlasStatistics()`로 페이지 수, 캐시 항목, 재사용·래스터화·누락·컬러 레이어·텍스처 업로드 누적 횟수를 조회한다. `resetGlyphAtlas()`는 CPU 마스크와 GPU 텍스처를 해제하고 글꼴 등록과 누적 횟수를 보존한다. 글꼴 등록·조회·초기화·렌더링은 렌더러 생성 스레드에서 수행한다.

## 렌더 계측과 완료 프레임 캐시

`OffscreenImage::statistics`는 프레임별 드로우, 명시적 scissor 설정, 제출 횟수와 실제 업로드·readback 바이트를 돌려준다. 드로우에는 합성 resolve가 포함되고 텍스처와 readback 바이트는 SDK 행 피치를 포함한다. `glyph_atlas_reused`는 기존 GPU 아틀라스를 실제로 바인딩할 때, `offscreen_cache_hit`는 완료 픽셀에서 결과를 복사할 때 참이다.

단색 사각형은 클립과 만나는 픽셀 경계를 정점에 반영한다. 클립에 완전히 포함된 글리프와 단색 사각형은 대상의 기본 scissor에서 이어 그린다. 잘리는 글리프에는 GPU scissor를 적용하며 모든 경로가 원래 그리기 순서를 유지한다.

렌더러는 완료 프레임 하나의 RGBA8 픽셀과 명령을 보관한다. 대상 크기·포맷·초기 색, DPI와 명령 전체가 일치하면 장치 상태를 확인하고 캐시된 픽셀을 새 반환값에 복사한다. 현재 트리 개정을 반환하며 실제 검증 옵션이 켜진 경우 현재 오류 횟수도 읽는다. 픽셀 데이터 상한은 4 MiB이고 명령 4,096개와 UTF-8 텍스트 128 KiB 이내에서 캐시한다. 글리프 아틀라스를 초기화하면 완료 프레임도 지운다. `renderGeometry()`는 매 호출 새 지오메트리를 제출한다.

## 인덱스 지오메트리와 RGBA8 텍스처

`Renderer::renderGeometry(GeometryView, OffscreenTarget)`는 좌상단 기준의 픽셀 정점과 32비트 인덱스로 된 삼각형 목록을 그린다. `selection().capabilities`의 `indexed_geometry`와 `rgba8_texture_upload`에서 지원 기능을 조회한다. 정점과 인덱스의 span은 호출이 끝날 때까지 유효해야 한다. 빈 정점·인덱스 목록은 대상을 초기 색으로 채운다. 유효한 지오메트리를 Mock에 요청하면 `unsupported_capability`를 반환한다.

```cpp
const std::array<graphics_ui::sdk::GeometryVertex, 3> vertices{{
    {1, 1}, {9, 1}, {1, 8},
}};
const std::array<std::uint32_t, 3> indices{0, 1, 2};
auto image = renderer.renderGeometry({vertices, indices, {}}, {13, 8});
```

선택한 `TextureView`는 RGBA8 크기, `row_stride_bytes`, 읽기 전용 바이트 span을 받는다. 첫 바이트는 왼쪽 위 픽셀의 R 채널이다. 행 간격은 최소 `width * 4`바이트이고 4바이트 단위다. 마지막 행의 픽셀까지 데이터가 필요하며 마지막 행 뒤의 패딩은 생략할 수 있다. UV는 0~1이고 점 샘플링을 사용한다. 이 진입점은 정점 색과 텍스처 RGBA를 곱한 값을 대상에 기록한다. DisplayList는 위의 별도 합성 계약을 따른다.

어댑터는 인덱스 범위와 개수, 정점 위치·UV, 포맷·크기·행 간격·바이트 용량을 제출 전에 확인한다. 업로드와 읽기에서는 고정 SDK가 반환한 행 피치를 사용한다. 기존 `render(DisplayList, target)`의 사각형도 같은 인덱스 제출 경로를 사용하며 기존 겹침 순서와 클립을 유지한다.

## P5-01 검증

| 실행 | 확인 결과 |
|---|---|
| Windows D3D12 WARP · Microsoft Basic Render Driver | 전체 RGBA 652픽셀 일치 |
| Windows D3D12 · NVIDIA GeForce GTX 1660 SUPER | 전체 RGBA 652픽셀 일치 |
| 같은 하드웨어에서 SDK validation 활성화 | 전체 RGBA 465픽셀 일치, validation 오류 0건 |
| Windows Release 회귀 | Core 9개, 제품 Mock 및 pin 검사 2개, 기존 SDK probe·렌더러 및 pin 검사 5개 통과 |
| Windows ASan · Core 독립 설치 | ASan Mock 1개와 설치 Core 외부 소비자·예제 4개 통과 |

첫 호스팅 실행에서 Linux·macOS의 Git 줄바꿈 기본값으로 만든 스냅샷을 고정 해시 검사가 거부했다. 안정 내보내기 명령에 기존 CRLF 설정을 적용한 뒤 LF 기본값에서 내보낸 파일 30개와 아카이브 해시가 기존 스냅샷과 일치했다. 새 사본으로 Windows Mock·WARP·pin 검사를 다시 통과했다. [내보내기 재검증 원자료](../benchmarks/results/phase5/2026-11-24/sdk-adapter-portable-export-02.json) · [수정 후 호스팅 실행](https://github.com/blackvrice/GraphicsUI/actions/runs/45385481266)

P5-01 실행은 화면 밖 사각형의 픽셀 정확성을 확인했다. Linux와 macOS의 호스팅 작업은 Mock 및 안정 pin 계약을 빌드·실행한다. Vulkan·Metal GPU 경로는 후속 검증 범위다. [P5-01 실행 원자료](../benchmarks/results/phase5/2026-11-24/sdk-adapter-01/summary.json)

## P5-02 검증

| 실행 | 확인 결과 |
|---|---|
| Windows D3D12 WARP 및 GTX 1660 SUPER | 새 지오메트리 각각 712픽셀, 기존 Core 사각형 각각 652픽셀 일치 |
| GTX 1660 SUPER · SDK validation | 새 지오메트리 712픽셀과 기존 Core 사각형 465픽셀 일치, validation 오류 0건 |
| Mock 및 각 GPU 경로 | 인덱스, 포맷, 행 간격·정렬, 용량 등 18개 잘못된 입력을 거부했고 GPU에서는 이어서 정상 출력을 확인 |
| Release · ASan · Core 설치 | Release 회귀 17개, ASan Mock·WARP 2개, SDK 없는 설치 Core 소비자·예제 4개 통과 |

텍스처 테스트는 3×2의 조밀한 행과 패딩된 행, 256바이트를 넘는 65×3 텍스처의 행 피치 경계, 마지막 행 뒤 패딩 생략과 정점 색 곱을 대조했다. 단색 삼각형과 전체 초기화 프레임도 검사했다. 첫 전체 빌드에서 MSVC가 고정 SDK 파일을 컴파일하며 C1001을 반환했다. 새 출력 폴더에서 SDK 타깃을 먼저 단독 빌드한 뒤 동일한 Release 최적화로 전체 검증을 완료했다. [P5-02 실행 원자료](../benchmarks/results/phase5/2026-11-24/sdk-geometry-01/summary.json)

## P5-03 검증

| 실행 | CPU 기준과 비교 |
|---|---|
| WARP | 1,004픽셀 중 790개 완전 일치, 나머지 최대 채널 차 1 |
| GTX 1660 SUPER | 1,004픽셀 중 895개 완전 일치, 나머지 최대 채널 차 1 |
| GTX 1660 SUPER · SDK validation | 같은 1,004픽셀과 오차 범위, validation 오류 0건 |
| Release · ASan · Core 설치 | Release 17개, ASan Mock·WARP 2개, SDK 없는 Core 설치 소비자·예제 4개 통과 |

100/125/150/200% DPI에서 조상 클립을 넘어서는 자식, 클립 종료 후 형제, 반투명·불투명 레이어와 대상 경계를 비교했다. 빈 배경과 마지막 불투명 명령의 픽셀은 모두 채널 단위로 일치했다. 0·음수·무한대·NaN DPI는 거부했다. P5-02 사각형과 텍스처 픽셀도 기존 기준과 일치했다.

최소 양의 알파 1을 1,024겹 합성한 흰색 사례의 CPU 기준 알파는 250이다. 누적 불투명도만 사용하면 WARP 223, GTX 239에서 멈췄다. 투과율의 제곱을 함께 누적해 해결한 뒤 WARP 251, GTX 250을 확인했다. 합성 비용과 실제 창 표시는 후속 작업에서 측정한다. [P5-03 실행 원자료](../benchmarks/results/phase5/2026-11-24/sdk-composition-01/summary.json)

## P5-04 검증

| 실행 | 결과 |
|---|---|
| WARP · GTX 1660 SUPER · 하드웨어 validation | 독립 DirectWrite 글리프 마스크에서 만든 기준과 각각 2,688픽셀 완전 일치. 중첩 클립과 글자 위에 칠한 사각형 포함. validation 오류 0건 |
| 글꼴·알파 처리 | 125% DPI 한글 글꼴 대체, U+0378 누락 글리프 표시, Segoe UI Emoji COLR v0 팔레트 6레이어 확인 |
| 아틀라스 수명 | 1→3페이지·170개 항목. 확장 전후 이전 글리프가 같았고 재사용 프레임의 추가 업로드는 0회. 초기화 후 등록된 ID로 동일 이미지를 재생성 |
| Release · ASan · Core 설치 | Release 회귀 17개, ASan Mock·WARP 2개, SDK와 DirectWrite 없는 Core 설치 소비자·예제 4개 통과 |

미등록·잘못된 글꼴, 다른 스레드에서의 등록·조회·초기화, 아틀라스 한 페이지보다 큰 글리프의 오류를 확인했다. [P5-04 실행 원자료](../benchmarks/results/phase5/2026-11-24/sdk-glyph-atlas-01/summary.json)

## P5-05 검증

Windows x64 MSVC Release, 동일 SDK·장치·드라이버에서 기준과 최적화 실행을 교대로 배치했다. 288×96 장면은 서로 다른 클립을 가진 타일 12개, 반투명 사각형과 텍스트로 구성했다. 장치별 4쌍의 37프레임에서 총 8,183,808픽셀이 바이트 단위로 일치했다. [기준 커밋 `eaf921d`](https://github.com/blackvrice/GraphicsUI/commit/eaf921d581ea9c88f67cd55a2ae5952fc2f5a6f4) · [실행 원자료](../benchmarks/results/phase5/2026-11-24/sdk-render-optimization-01/summary.json)

| 프레임당 작업 | 기준 | 최적화 후 다시 그린 프레임 | 최적화 후 동일 프레임 |
|---|---:|---:|---:|
| 드로우·명시적 scissor | 37·36 | 2·0 | 0·0 |
| 제출 | 1 | 1 | 0 |
| 지오메트리 업로드 | 5,052 B | 5,052 B | 0 B |
| RGBA8 readback | 122,752 B | 122,752 B | 0 B |

처음에는 두 경로가 각각 아틀라스 262,144바이트를 업로드했다. 변동 없이 다시 그린 렌더에서는 기존 아틀라스가 재사용됐다. 동일 프레임 캐시에서는 GPU 아틀라스 바인딩도 생략했다.

| 동기 렌더 호출 중앙값 | WARP 기준 → 최적화 | GTX 1660 SUPER 기준 → 최적화 |
|---|---:|---:|
| 동일 프레임 | 1.242 ms → 0.0021 ms | 2.637 ms → 0.0021 ms |
| 초기 색 변경 | 1.232 ms → 1.069 ms | 2.684 ms → 2.754 ms |
| 텍스트 변경 | 1.206 ms → 1.065 ms | 2.810 ms → 2.780 ms |

호스트 경과 시간은 동기 호출의 펜스 대기·readback 또는 캐시 복사를 포함한다. GPU 실행 시간과 실제 표시 지연은 이번 측정 범위 밖이다. Release 회귀 12개, ASan Mock·WARP 2개, Core 설치 소비자·예제 4개와 캐시 경계 14개가 통과했다. 하드웨어 validation 오류는 0건이었다.

각 소스에서 같은 SDK 스냅샷으로 Release를 구성한 뒤 프로파일 실행 파일을 빌드해 새 경로에 RGBA 스트림을 저장한다. 두 실행의 같은 순번 프레임을 바이트 단위로 대조한다.

```powershell
cmake --build out/sdk-adapter --config Release --target gui_sdk_adapter_profile
& ./out/sdk-adapter/Release/gui_sdk_adapter_profile.exe --warp ./out/warp-run.rgba
& ./out/sdk-adapter/Release/gui_sdk_adapter_profile.exe --hardware ./out/hardware-run.rgba
```

## P5-06 검증

| Windows D3D12 실행 | 기준과 일치한 픽셀 | 복구 성공 | 종료 GPU 자원 |
|---|---:|---:|---:|
| WARP 제거·복구 | 347,378 | 2회 | 0 |
| GTX 1660 SUPER validation | 171,762 | 0회 | 0 |
| GTX 1660 SUPER 제거·복구 | 272,114 | 1회 | 0 |

UI 트리와 명령을 제출 뒤 해제하고 크기·아틀라스가 다른 티켓을 역순으로 완료했다. WARP에서 실제 미완료 native 제출 2개와 0 ms 펜스 타임아웃 뒤 성공을 관찰했다. 숨긴 Win32 swapchain의 168×96에서 224×112로의 전환에서 표면 티켓을 무효화하고 화면 밖 티켓의 픽셀을 확인했다. 하드웨어 validation 오류는 0건이었다.

SDK의 명시적 장치 제거를 사용했다. 동일 어댑터의 다른 렌더러가 장치 참조를 보유하면 재생성이 `DXGI_ERROR_DEVICE_REMOVED`를 반환했다. 참조 해제 뒤 재시도는 성공했다. 사라진 호스트 창의 재생성 오류와 분리 후 재시도도 검증했다. 이전 장치 티켓은 거부했고 CPU 글리프를 새 GPU 아틀라스로 올려 같은 출력을 얻었다. [Microsoft D3D12 장치 수명 계약](https://learn.microsoft.com/en-us/windows/win32/api/d3d12/nf-d3d12-d3d12createdevice)

Release 회귀 18개, ASan 3개, Core 설치 소비자·예제 4개가 통과했다. P5-05의 WARP·GTX 픽셀 스트림 SHA-256과 배치·캐시 제출 횟수도 일치했다. [실행 원자료](../benchmarks/results/phase5/2026-11-24/sdk-frame-lifetime-01/summary.json) · [다음 작업 P5-07](ROADMAP_STATUS.md#p5-07)

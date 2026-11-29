# P11-05 Vulkan 제품 렌더러 — Windows 물리 및 Linux software 검증

**범위 (2026-11-28 기준 원래 실행):** Windows 물리 Vulkan과 독립 Linux lavapipe/XCB software Vulkan에서 공통 GPU renderer를 실행했다. 당시 Linux 물리 Vulkan 및 Linux native glyph 제공자·텍스트 시각 검증은 미완료였다. SDK 안정 pin과 Core 의존성 경계를 유지한다.

**2026-11-29 후속:** [선택형 PangoFT2 Linux glyph provider](P11_LINUX_GLYPH_PROVIDER.md)는 별도 구현·software 검증했다. 회색조 glyph 및 외부 image/표면 oracle은 통과했으나 Linux 물리 GPU/native desktop은 미실행이므로 P11-05는 여전히 차단이다. 아래의 2026-11-28 수치와 당시 미지원 scope는 변경하지 않는다. **P11-14 후속:** 실제 선택형 X11 Application Host가 제공한 Xlib-owned shared XCB 연결에서 동일 software Vulkan native BGRA8 표면 34,560/34,560 exact pixels, validation/zero-copy/lifetime 통과. [Linux Host](P11_LINUX_X11_HOST.md). 물리 Linux 수용 미완료는 유지한다.

## 1. 사용 계약

```cpp
#include <graphics-ui/sdk/renderer.hpp>
namespace ui = graphics_ui::sdk;
ui::Options options;
options.backend = ui::Backend::vulkan;
options.adapter_class = ui::AdapterClass::hardware;
options.validation = true;
// 필요 시 ui::enumerateAdapters(ui::Backend::vulkan)의 실제 AdapterId를 설정한다.
auto result = ui::Renderer::create(options);
if (!result) return; // 오류 처리
// result.value()->selection().route == ui::Route::vulkan
```

- `Backend::vulkan`은 실제 SDK Vulkan backend가 컴파일된 경우에만 장치를 조회한다. 정확한 adapter kind/id/backend를 확인하고 `Route::vulkan`으로 보고한다. 기존 `Route` enum 값과 명시적 Mock fallback 정책은 보존한다. `Metal`은 여전히 미지원이다.
- D3D12와 같은 DisplayList preparation, DPI, scissor, geometry batching, texture/viewport, RGBA16Float 3-plane source-over와 RGBA8 resolve, ticket/fence/upload/cache 경로를 사용한다. Windows에서는 기존 DirectWrite glyph atlas를 Vulkan texture로도 사용한다. 비-Windows의 native glyph atlas는 현재 미구현이며 텍스트 capability를 거짓으로 광고하지 않는다.
- `Renderer::createExternal`은 host가 공급하는 같은 backend·Device·기본 graphics queue를 검증하며 `SubmissionOwner::host`/`renderer`를 그대로 지원한다. `registerExternalImage`, `submitExternalFrame`, `submitExternalSurfaceFrame`의 native resource/fence 및 host ownership 계약이 적용된다. 외부 renderer가 host swapchain을 생성/resize/present/destroy하지 않는다.
- Vulkan에서 색상 swapchain을 sampled image로 사용하면 SDK의 `unsupported_capability`이며 D3D12의 `invalid_argument`와 구분한다. 일반 RGBA8 texture를 borrowed backbuffer로 취급하지 않는다. Windows HWND Vulkan swapchain 크기는 실제 client extent와 같아야 한다. Linux의 owned UI surface API는 Win32 handle만 받던 기존 제약 때문에 광고하지 않는다. XCB 호스트는 동일 SDK의 current native backbuffer를 넘겨 external surface 경로를 사용한다.

- Linux XCB가 native BGRA8 surface를 선택할 수 있다. `submitExternalSurfaceFrame`만 RGBA8/BGRA8 target을 수용하며, BGRA8은 현재 SDK backbuffer임을 검증한 뒤 최종 solid·opaque viewport·resolve pipeline을 native color format으로 지연 생성한다. 입력 texture와 중간 RGBA16Float 합성은 그대로다. 일반 `registerExternalImage`/`submitExternalFrame`, UI offscreen output은 기존 RGBA8만 허용한다. Host independent readback에서 native BGRA byte order를 logical RGBA로 비교하며 실제 제품 경로에 CPU swizzle/readback은 없다.

## 2. Shader ABI 및 재현

기존 HLSL 소스에서 DXC의 Vulkan 1.1 / SPIR-V 1.3 모듈 11개를 오프라인으로 생성한다. `src/sdk/vulkan_shaders.hpp`의 source SHA-256 및 모듈 SHA-256을 저장하고 `sdk_vulkan_shader_identity`가 전체 생성 헤더를 재검사한다. 실행 시 DXC/spirv-val 의존성은 없다. D3D12는 기존 DXBC HLSL compile 경로를 그대로 유지한다. 새 Vulkan shaders와 SDK layout은 set 0의 separate texture bindings 0..2, static sampler 32, stage의 float varying location 규칙을 사용한다.

SDK의 공개 Vulkan SPIR-V 입력 경계는 `Shader` capability, explicit non-depth sampled color 2D, standalone float varyings이며 fragment `FragCoord` 및 extended instruction imports/ImageQuery를 지원하지 않는다. 그 범위에 맞춘 구현은 다음과 같다.

- Vulkan fragment의 `SV_Position`을 제외하고, resolve 삼각형에 물리 pixel 좌표 varying을 부여한다. SDK의 negative-height viewport와 상단 원점이 일치한다. D3D12는 기존 `SV_Position` resolve를 유지한다.
- DXC가 non-depth color `Texture2D`를 `OpTypeImage Depth=Unknown`으로 출력하므로, **우리 shader profile의 non-array, non-MS float 2D sampled color type만** `Depth=0`으로 명시한다. 깊이 비교/배열/다른 이미지 유형, 다른 capability/확장 imports 및 깨진 instruction framing은 거부한다. 생성된 원본과 특수화된 모듈은 각각 `spirv-val --target-env vulkan1.1`로 검증한다. SDK validation을 변경하지 않는다.
- Vulkan의 `ImagePS`는 등록 때 source texture extent를 immutable 256-byte uniform buffer로 기록한다. 이는 source pixel upload가 아니며, 매 프레임 staging이나 readback을 추가하지 않는다. 같은 registry와 SDK batch가 메타데이터 및 texture 수명을 관리한다. Shader가 normalized UV를 clamp 후 실제 extent로 스케일하고 P11-04의 half-open texel 선택 및 경계 tolerance를 재사용한다. `Texture2D.Load`가 실제 texel을 읽으며 `ImageQuery`가 필요 없다.
- Vulkan shader는 `[0,1]` clamp/min과 양수 texel truncation을 비교/선택으로 표현한다. RGBA16Float transmittance 평면의 square root는 exponent seed + 4 Newton step으로 계산하며, CPU의 모든 0..1 binary16 15,361개 값 검사는 float32 참조와 최대 1 ULP 이내를 요구한다. 실제 GPU deep-opacity test와 전체 픽셀 오라클이 이 별도 shader 경로를 확인한다. D3D12 intrinsic 결과와 기존 허용 기준은 변경하지 않는다.

DXC `b106a961d` (1.8.2505.32) 및 SPIRV-Tools `0cfe9e7219148716dfd30b37f4d21753f098707a` (v2024.3), SPIRV-Headers `2acb319af38d43be3ea76bfabf3998e5281d8d12`를 사용했다. 기존 GraphicsSDK의 검토된 소스/라이브러리를 읽기 전용으로 사용하고 `spirv-val` 실행 파일만 GraphicsUI `out/`에 빌드했다. 외부 코드/라이브러리를 GraphicsUI 제품으로 복사하거나 링크하지 않았다. Shader generator는 tool revision을 확인하며 새로운 scratch에서 동작한다.

```powershell
python tools/generate_vulkan_shaders.py --dxc <pinned-dxc> --spirv-val <pinned-spirv-val> --scratch out/vulkan-shader-replay
python tools/generate_vulkan_shaders.py --check
python tests/test_vulkan_shader_profile.py
```

## 3. 검증 방법

별도 VS2022 x64 Developer PowerShell, 기존 stable pin 입력 30개 SHA-256을 검증한 뒤 새 build directory에서 수행한다. GFX_ENABLE_VULKAN은 SDK provider가 선택하며 기존 기본 D3D12 경로를 강제로 바꾸지 않는다. `GUI_TEST_VULKAN_HARDWARE`는 실제 물리 adapter 검증을 opt-in한다. `GUI_TEST_VULKAN_SOFTWARE`는 software 선택을 opt-in하며 해당 ICD 격리/validation 레이어가 있어야 한다. 두 옵션은 GPU 미검증 CI에 강요하지 않는다.

```powershell
$env:VK_LAYER_PATH = '<Khronos validation layer JSON + DLL directory>'
cmake -S . -B out/vulkan-replay -G "Ninja Multi-Config" -DGUI_BUILD_SDK_ADAPTER=ON -DBUILD_TESTING=ON `
  -DGFX_ENABLE_VULKAN=ON -DGFX_VULKAN_HEADERS=D:/source/GraphicsSDK/.deps/Vulkan-Headers `
  -DGUI_TEST_VULKAN_HARDWARE=ON
cmake --build out/vulkan-replay --config Release --parallel 6
ctest --test-dir out/vulkan-replay -C Release -V --output-log out/vulkan-replay/release.log
python tests/test_external_sdk_target.py --source . --sdk-source D:/source/GraphicsSDK `
  --scratch out/vulkan-consumer-replay --cmake (Get-Command cmake).Source `
  --generator "Ninja Multi-Config" --configuration Release --warp --context --images --surface --hardware `
  --vulkan-hardware --vulkan-headers D:/source/GraphicsSDK/.deps/Vulkan-Headers
```

직접 `gui_sdk_adapter_tests --vulkan-hardware`, `gui_sdk_external_image_tests --vulkan-hardware`, `gui_sdk_external_surface_tests --vulkan-hardware`를 실행할 수 있다. Linux software 검증은 Linux toolchain, Vulkan-Headers checkout, 지정된 lavapipe ICD (예: `VK_DRIVER_FILES`로 lvp manifest만 선택), Khronos validation이 실제 가용할 때 동일 `--vulkan-software` 및 외부 consumer의 `--images`를 사용한다. XCB 표면 fixture는 `-DGFX_VULKAN_XCB=ON`과 XCB 개발 headers, 명시적 테스트 display를 요구한다. Linux native 글꼴 제공자의 구현과 검증은 별도 필요하다.

## 4. 실패 및 실제 Windows 검증

초기 GPU 검사는 raw shader의 unsupported fragment builtin 및 HWND extent 불일치로 실패, 두 번째 시도는 Vulkan SDK의 non-depth image profile 제약 때문에 실패했다. 색상 profile을 보완한 뒤 owned 렌더·borrowed image는 통과했고 surface fixture에서 SDK의 `Unsupported` 반환을 D3D12의 `InvalidArgument`로 예상하던 테스트는 실패했다. SDK 반환 계약대로 각각 명시적 오류를 요구하도록 분리해 검증했다. 최초·중간 실패 기록을 그대로 보존한다.

Windows Vulkan runtime에서 NVIDIA GeForce GTX 1660 SUPER 및 Intel(R) UHD Graphics 770이 열거되었다. 실제 Vulkan 실행 fixture는 GTX 1660 SUPER exact ID `2603889378335162645`, `software=0`, Khronos validation layer 1.3.290이다. Intel은 열거된 장치이며 이번 데이터에서 실제 테스트 성공으로 집계하지 않는다. Stable SDK `9ae01bb7cd7d5dae23f1064b20ee6641e0117848`, SDK fingerprint `f087dfc25690055367ae4df0fbb8d3b9533b348522ce3450e5d20997d0416f5d`를 유지한다.

| GTX 실제 Vulkan 검사 (validation-on) | 결과 |
|---|---:|
| GUI 엄격 사각형 oracle / 일반 indexed geometry | 465 / 712 pixels |
| source-over composition | 1,004 pixels, exact 895, max delta 1 |
| gradient/shadow/order visual | 2,420 pixels, max delta 1 |
| 1,024 opacity layers | alpha 250, 기존 oracle 통과 |
| DirectWrite glyph reference | 2,688 pixels |
| uploaded viewport 및 실제 depth draw | 112/112 exact pixels |
| 외부 image/target | 1,131 assertions, 704/704 exact pixels, max delta 0 |
| 호스트 SwapChain | 23,847 assertions, 23,808/23,808 exact pixels, max delta 0 |
| host Present / bounded resize | 6 / 1 |
| SDK validation / zero-copy / lifetime | PASS |
| WARP D3D12 및 Vulkan 선택 회귀 | 10/10 CTest |

UI 외부 표면 테스트는 hidden HWND와 native SwapChain, 호스트 GPU scene texture, host independent readback을 사용한다. 강제 전경 사용 또는 화면 관측이 없었으며 실제 desktop 표시 latency, 다중 surface/장기 physical churn gate는 별도다. 기존 P9-06 실패를 해소했다고 주장하지 않는다.

## 5. Linux software Vulkan 및 XCB — 2026-11-28

초기 WSL 목록에는 Docker 전용 배포판만 있었다. 이후 로컬 Docker Desktop Linux engine 및 기존 검증 이미지 `graphicssdk-llgl-linux-validation-pilot:20261030` (digest `sha256:2e9e618b3c8caf84f00131363411ac013333c295aeaaead2589a986021fb3a88`) 사용 가능함을 확인했다. Ubuntu 24.04.5 LTS x86-64, GNU 13.3.0, CMake 3.28.3, Ninja, Python 3.12.3. source와 SDK dependency는 read-only bind mount, scratch/evidence만 별도 writable mount, `--network none`, `--rm`. `VK_DRIVER_FILES`와 `VK_ICD_FILENAMES`를 `/usr/share/vulkan/icd.d/lvp_icd.json`으로 지정하고 XCB 검사는 독립 Xvfb `:93`의 640×480×24 display를 사용했다. 실제 Windows 데스크톱을 조작하거나 Linux 물리 GPU를 사용하지 않았다.

첫 Linux build·Mock/셰이더 검사는 성공했으나 배포판 VVL이 SDK가 요구하는 `debug_utils`, `validation_features`, `layer_settings` 계약을 만족하지 못했다. 실패를 유지한 뒤 SDK의 기존 lock에 명시된 VVL 1.3.290, Vulkan-Headers, Vulkan-Utility-Libraries, SPIRV-Headers, SPIRV-Tools, robin-hood-hashing clean revision을 가져오지 않고 그대로 읽어 컨테이너 내부에서 별도 XCB 지원 validation runtime을 빌드했다. SDK의 원래 Linux prerequisite profile은 GCC14이나 이번 환경에서 가용한 GCC13을 사용했으며 `-O0 -DNDEBUG`, WSI XCB 활성, upstream tests/mimalloc 비활성이다. 원 manifest는 보존하고 local runtime 위치를 위한 상대 library path만 복사본에서 지정했다. SDK나 시스템 설치/드라이버/registry를 변경하지 않고 process-local `VK_LAYER_PATH`로 실행했다. `.so`는 제품에 포함하거나 Git에 배포하지 않는다. SHA-256:

- VVL library: `cf32d2d9d8b6ba9c3646c5d09d9da9803d4705fdbbd098eea7c9d76f6267f140`
- local VVL JSON: `0843fe584ffbc25015027d84936981160f39877ee1c1a295d50b2f9d3d4daf8c`

다음 Linux validation-on run에서 renderer와 일반 borrowed image는 통과했으나 native XCB BGRA8 포맷을 RGBA8로 가정한 fixture가 실패했다. 지원되는 native format final pipeline 추가 후 mixed/solid는 실행되었지만 새 opaque viewport fixture가 `renderViewport`의 보수적 불투명 flag와 맞지 않아 실패했다. 제품의 불투명 판단은 바꾸지 않고 실제 GPU depth viewport를 명시적 opaque source로 사용했다. 이후 변경하지 않은 `src/core/style.cpp`의 GCC13 `try_forward_edges` 내부 compiler error가 발생한 빌드 로그를 별도 보존했다. 동시에 진행했던 다른 빌드를 끝내고 Release `-O3 -DNDEBUG`와 source/validation을 그대로 유지하며 build parallel만 6→4로 재실행했다. 기준을 완화하거나 기존 실패를 삭제하지 않았다.

| 최종 Linux isolated lavapipe (validation-on) | 결과 |
|---|---:|
| adapter identity | llvmpipe (LLVM 20.1.2, 256 bits), ID 5892941257450743403, software=true |
| GUI opaque / indexed geometry | 465 / 712 pixels |
| source-over composition | 1,004 pixels, exact 790, max delta 1 |
| gradient/shadow/order visual | 2,420 pixels, max delta 1 |
| 1,024 opacity layers / viewport+depth | alpha 251 / 112 exact pixels |
| 외부 image/target | 1,131 assertions, 640/640 exact pixels, max delta 0 |
| native BGRA8 XCB backbuffer | 34,606 assertions, 34,560/34,560 exact pixels, max delta 0 (mixed/resize/lifetime + 2 native direct pipelines) |
| host Present / bounded resize | 8 / 1 |
| SDK validation / zero-copy / lifetime | PASS |
| CTest 선택 회귀 | 6/6 통과 |

Linux의 native glyph atlas는 명시적 미지원 상태다. Linux fixture는 글꼴 capability 미광고를 확인하고 Windows-only DirectWrite/glyph 64 image pixels와 2,688 glyph reference pixels는 실행하지 않는다. 텍스트 지원을 가정하거나 이 결과를 glyph 수용으로 집계하지 않는다. Xvfb는 실제 XCB/Vulkan SwapChain이지만 물리 화면/물리 GPU 수용은 아니다. Linux desktop의 glyph shaping/rasterization/font discovery, Linux physical Vulkan 및 platform 실기 수용을 위해 별도 실행 환경/검토가 남는다. 실제 컨테이너에서 `/dev/dri`와 `/dev/dxg`는 노출되지 않았고, `pkg-config`의 FreeType/HarfBuzz/Fontconfig 개발 패키지가 확인되지 않았다 (XCB 1.15만 가용). 기존 FreeType pin은 경쟁 후보 용도로 제한되어 있어 제품 글꼴 provider 채택 검토 없이 확장하지 않았다.

## 6. Linux 최신 SDK source/installed 소비자

현재 SDK HEAD `95967d2ea3c2412fa1b51ee21a2e8fcee0759a59`의 source 및 별도 install package에서 같은 XCB/isolated lavapipe+validation runtime으로 각각 **4/4 CTest**를 통과했다. 소비자 소스/설치 archive 분리, 동일 fingerprint `8c31153515136da38fc23ea9335fd49d20b3d9bb642c0863be74961e4df292f3`, negative 구성 11/11과 Core-only configure를 검증했다. 각각 image 1,133 assertions/640 exact pixels 및 BGRA8 surface 34,606 assertions/34,560 exact pixels, validation·zero-copy·lifetime PASS, max delta 0. SDK 사용자의 기존 테스트 수정은 건드리지 않았다.

[Linux raw evidence 및 SHA-256 manifest](../benchmarks/results/phase11/2026-11-28/vulkan-renderer-linux-01/manifest.json).

## 7. 최종 Windows 회귀 및 판정

최종 BGRA8 native surface 추가 후 Windows Release 전체 107/107 CTest (169.30초), Release ASan 10/10 (22.62초)를 다시 통과했다. 이전 Windows 107/107 (196.99초) 및 ASan 10/10 실행도 별도 보존했다. 성능 비교가 아닌 기능 회귀이며 시간 차를 최적화 결과로 해석하지 않는다. D3D12 WARP·GTX 및 Vulkan GTX의 Win32 RGBA8 surface cross-host 테스트 각각 23,808 exact pixels; GTX Vulkan owned 2,688 glyph/112 viewport+depth/기존 color·clip·alpha reference와 validation error 0이 유지됐다. 실제 SDK external texture/image test는 최종 704 exact pixels와 최대 채널 차 0을 유지했다.

최종 현재 SDK source/installed 소비자는 각각 **10/10 CTest** (Mock·WARP·D3D12 physical image/surface·Vulkan physical image/surface·borrowed context). 단일 source SDK archive/별도 installed archive와 일치 fingerprint, negative 구성 11/11 및 Core-only configure를 확인했다. Vulkan GTX 각각 image 1,133 assertions/704 exact pixels, surface 23,847 assertions/23,808 exact pixels (RGBA8), max delta 0·validation/zero-copy/lifetime PASS. 이전 Windows consumer 10/10도 초기 시점의 근거로 보존한다. ASan Release의 기존 MSVC C5072 debug symbols 경고 및 CI 결제 차단은 별도다.

[Windows raw evidence 및 SHA-256 manifest](../benchmarks/results/phase11/2026-11-28/vulkan-renderer-windows-01/manifest.json).

**P11-05 차단(부분 구현·검증 완료) — Windows 실제 물리 Vulkan 및 Linux 격리 software Vulkan/XCB 구현·검증 완료 범위.** Linux native font provider 및 실제 Linux 물리 GPU/화면 수용은 미완료다. 해당 조건을 충족하기 전 전체 ID를 완료 처리하지 않는다. 원래 P9-06/P11-09의 장기 물리 resize churn gate, 다른 platform/Metal, multi-surface/IME/접근성 및 P19-04 CI 별도 상태도 유지한다.

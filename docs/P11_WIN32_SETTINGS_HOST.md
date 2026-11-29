# P11-13 — Win32 Settings 제품 Application Host 연동

2026-11-29. [P11-12 portable Host 계약](P11_APPLICATION_HOST.md)을 실제 `gui_sdk_settings`의 제품 진입점에 연결했다. 이 작업의 범위는 Windows Settings 제품 및 기존 IMM32/DirectWrite/접근성/표면 경로의 호환성이다. Linux native window/input bridge, AppKit, 실제 시스템 IME/candidate window, 물리 모니터 이동은 P11-11/P19-05 등 별도 수용에 남아 있다.

## 소유권과 진입점

- `SettingsWindows` 하나가 `ApplicationHost`를 공유한다. `SettingsNativeSession`은 각 HWND에 대응하는 고유 `HostWindowHandle`을 열고 common context의 정확히 같은 `ComponentTree`와 `InputDispatcher`를 `Settings(HostWindowContext)`에 전달한다. 각 창은 독립 StateStore·controls·focus/capture·IME token을 갖는다. 별도의 shadow tree/dispatcher를 만들지 않는다.
- 기존 독립 headless Settings 생성자, 스냅샷·직접 model/control 테스트 및 Native Text 예제의 소유 경로는 유지한다. Win32 Settings만 common context를 빌려 사용한다. StateStore와 controls는 해당 tree/dispatcher가 유효한 동안 unmount/retire한다.
- 실제 HWND 및 SDK renderer, surface·Present/resize/fence, DirectWrite·IMM32·UI Automation·OLE drop은 native host가 갖는다. 창 닫기는 native drop/provider/tools와 composition, GPU surface retirement 후 common context를 닫는다. 단일 창 종료 뒤 다른 창의 GPU ticket과 common context는 계속 유효하다.
- `SettingsNativeSession`은 explicit close 실패를 숨기지 않으며 fallback destruction은 Settings 및 WindowInput callback target이 살아 있는 동안 context를 retire한다. 기존 독립 Settings의 `close()` 동작은 보존한다.

## 입력 및 텍스트 연결

| 기존 native 경로 | common Host 연결 |
|---|---|
| WM_KEYDOWN/UP, WM_SYSKEYDOWN/UP, 좌우 modifier | `examples/win32_input.hpp`의 canonical logical key 변환을 제품과 이전 Win32 fixture가 공유. 기존 Ctrl+S, Name edit, Tab/Shift+Tab, F9/F11/F12 tool 및 Ctrl+N window 명령 보존. 일반 문자는 WM_CHAR/IME 별도. |
| WM_LBUTTONDOWN/UP/MOUSEMOVE | physical client 좌표를 `ApplicationHost::pointer`에 전달하고 logical hit/capture route를 사용. 기존 popup dismissal·DirectWrite drag selection·inspector pick은 model 영역에서 유지. |
| WM_CAPTURECHANGED/WM_CANCELMODE, WM_SETFOCUS/KILLFOCUS | common native focus lease 및 pointer cancellation. Old capture/selection/high surrogate/IME 세션 탈락. |
| WM_SIZE/WM_DPICHANGED | 실제 GetClientRect 및 기존 native DPI rectangle 적용을 common metrics와 동기화. 최소화는 focus/capture/IME를 종결하고 복원 시 OS focus만 반영, 이전 component edit session을 복원하지 않는다. |
| WM_CHAR | UTF-16 high/low surrogate를 같은 focus lease에서 UTF-8로 조합하고 `commitText()`로 전달. direct backspace는 기존 control key 입력 route. |
| IMM32 `GCS_COMPSTR/CURSORPOS/RESULTSTR` | native payload를 UTF-8·scalar byte selection으로 바꾸어 `begin/update/commit/cancelComposition`으로 전달. 아래 순서 보존. |
| Name copy/cut/paste | 기존 TextInput edit callbacks가 common focused-window clipboard callback을 호출. 실제 제품 callback은 기존 Win32 Unicode clipboard. 테스트만 native boundary에 인메모리 UTF-16을 주입(시스템 clipboard 변경 없음). |

Settings에는 scrollable control이 없으므로 새로운 wheel 기능은 만들지 않았다. Portable scroll 계약은 P11-12 그대로이며 Linux/AppKit 및 scrollable 제품 진입점의 입력은 후속 범위다.

### IMM32 순서 및 수명

기존 NameIme model의 TextInput 포커스 identity, 원문 값·선택 snapshot, preview/grapheme clamp·candidate rectangle과 undo 경계는 유지한다. 이제 common Host가 이 local 상태 앞에서 정확한 window와 composition token을 검증한다.

- START에서 focus된 Name에 common token이 발급된다. Update는 provisional preview/커서만 갱신한다. UTF-16 surrogate 내부의 cursor는 기존처럼 scalar 앞 경계로 보정한다.
- RESULT는 common token을 소비하고 성공한 단일 model edit로 확정된다. 같은 메시지에 새로운 preedit가 오거나 END까지 native session이 유지되면 새로운 common token을 발급해 새 caret/선택을 snapshot 한다. 이전 token update 및 result는 stale_handle이다. 기존 END-before-result queue 처리 및 WM_IME_CHAR 중복 방지 유지.
- 값·선택·focus 변경은 preview를 취소한다. 길이 한계를 초과한 result는 기존 model 계약에 맞게 preedit를 비우고 원본/undo를 변경하지 않으며, 다음 native valid update를 받을 수 있도록 현재 token을 유지한다. Malformed UTF-16은 native boundary에서 거부한다.
- Native capture, focus 이동, minimized/close는 이전 common session을 폐기한다. 이후 결과는 새 창 또는 새 focus에 게시하지 않는다.

## 검증 및 재현

```powershell
cmake -S . -B out/settings-host -DBUILD_TESTING=ON -DGUI_BUILD_CORE_EXAMPLES=ON -DGUI_BUILD_SDK_ADAPTER=ON
cmake --build out/settings-host --config Release --target gui_sdk_settings gui_win32_application_host_tests
ctest --test-dir out/settings-host -C Release -V -R '^(sdk_settings_.*|application_host_win32_contracts)$'
# Release 실행 파일에서 각각 WARP 및 hardware validation-on
# gui_sdk_settings --verify-ime --warp --validation
# gui_sdk_settings --verify-platform --validation
```

검증은 실제 SettingsHost의 shared application/context identity, HWND 2개, 세 DPI와 실제 GPU readback extent/pixel, 기존 IME fixtures, 새 token·stale·minimize/restore, native OLE drop·clipboard 경로, UIA와 inspector를 확인한다. Native foreground/실제 다국어 IME 입력 및 사용자의 실제 clipboard를 조작하지 않는다. Linux는 이 변경의 standalone headless 회귀만 실행한다. 이전 benchmark 기준과 SDK pin은 변경하지 않으며 성능 개선을 주장하지 않는다.

## 실제 실행 결과

안정 SDK commit 9ae01bb7cd7d5dae23f1064b20ee6641e0117848, manifest SHA-256 02086f5212a09856d2714645f796a0367da74791c5dd8eb0e94acb07160fa07a, renderer fingerprint f087dfc25690055367ae4df0fbb8d3b9533b348522ce3450e5d20997d0416f5d를 그대로 사용했다. Windows MSVC 19.44.35228.0 Release, D3D12 ON/Vulkan OFF, GUI_BUILD_CORE_EXAMPLES=ON, CTest 전체 및 독립 SDK consumer 포함. GPU 실행은 직렬이며 검증용 창은 숨김 또는 별도 desktop이다.

| 실행 | 결과 |
|---|---|
| Windows 첫 선택 테스트 | 9/9 |
| Windows 최종 전체 Release CTest | **116/116** |
| Linux standalone Headless Settings/Inspector/Host (GCC 13.3.0 default O3) | 14/14 |
| D3D12 validation-on WARP | viewport, text, IME, platform 4/4 |
| D3D12 validation-on NVIDIA GeForce GTX 1660 SUPER | viewport, text, IME, platform, profiler, theme 6/6 |
| Windows ASan 최종 선택 회귀 | 21/21 |
| Windows ASan WARP validation-on IME/platform 추가 실행 | 2/2 |

IMEs 세 언어 주입: 한국어·일본어·중국어, 100/125/200% DPI와 26회 candidate geometry 위치 갱신, native candidate rectangle roundtrip, 235개 변경 픽셀 모두 입력 영역 안. UTF-16 surrogate cursor와 combined-result+next-preedit의 새 token/old token 거부, oversize result 원복 및 token 유지, 선택·focus 변경 뒤 result 거부, END-before-result, single undo boundary를 대조했다. 실제 로드 IMM layout은 ko=true, ja/zh=false이며 foreground 실제 키·후보창 관측은 수행하지 않았다.

WARP와 GTX의 텍스트 검사 각각 grapheme hit probes 145, changed pixels 929. 두 HWND의 shared application 및 실제 Context identity, 384×236 / 480×295 / 768×472 실제 client extents, validation-on GPU pixel/old ticket retirement, native capture transfer, focus/IME token/surrogate isolation, minimize/restore protocol, OLE drop과 common clipboard 경계를 확인했다. 실제 화면 모니터 이동·사용자 시스템 clipboard는 미실행. UIA native client, native inspector, WARP 및 GTX profiler/theme도 통과했으며 GTX profiler unchanged pixels 122,720, theme reset pixels 122,720. WARP product baseline smoke는 6프레임 736,320픽셀 대조 및 close 통과. 검증 결과가 제공하는 validation error 카운터는 모두 0이었다.

Linux는 별도 Docker 이미지의 read-only source/SDK 미연결, --network none에서 기존 headless 독립 소유 경로의 회귀를 실행했다. Linux native window/IME 또는 macOS AppKit 실행 결과를 주장하지 않는다.

ASan 최초 선택 21개 중 실행한 20개는 통과했으나 core_settings_fixture_contracts의 executable gui_core_screens를 초기 build target에 넣지 않아 Not Run이었다. 누락 target을 실제 빌드하고 동일 21개 테스트를 다시 실행해 모두 통과했다. ASan과 validation을 끄거나 테스트를 제거하지 않았으며 최초/최종 로그 및 추가 validation-on WARP 결과를 함께 보존했다.

[원자료 및 SHA-256 manifest](../benchmarks/results/phase11/2026-11-29/win32-settings-application-host-01/manifest.json) · [개발 상태](DEVELOPMENT_STATUS.md). **P11-13 완료 (Windows Settings 제품/fixture 범위)**. P11-11 전체는 Linux native bridge와 AppKit 공통 protocol fixture 수용이 아직 남아 있다.

# P11-12 — 공통 Application Host portable 계약 및 Win32 protocol fixture

2026-11-29. P11-05 물리 Linux 수용과 P11-06 Metal 장비가 필요한 조건을 우회해 완료로 처리하지 않고, 선행 조건이 충족된 P11-11의 OS 독립 기반을 독립 ID P11-12로 분리했다. 이 항목은 portable Core 계약 및 숨김 Win32 protocol fixture까지만 수용한다. 당시 Linux native window/IME(실제 디스플레이 protocol), AppKit, Windows product host/IMM32 연결 및 실제 IME·다중 모니터는 P11-11/후속 P19-05 범위였다. **후속 P11-13**에서 실제 Windows Settings product/IMM32 연결을 검증했다. [제품 연동과 검증](P11_WIN32_SETTINGS_HOST.md). 후속 P11-14는 선택형 Linux X11/XCB native Host 및 local XIM UTF-8 commit·clipboard/실제 software surface를 검증했다. [Linux Host](P11_LINUX_X11_HOST.md). 외부 IME inline preedit와 macOS AppKit은 후속 범위다.

## 공개 API와 소유권

`<graphics-ui/core/application_host.hpp>`, C++23 `GraphicsUI::Core`:

- `ApplicationHost::openWindow`가 각 논리 창마다 독립 `ComponentTree`와 `InputDispatcher`를 소유한다. `HostWindowHandle`은 프로세스 내 고유 generation이며 다른 앱 host와 재생성 창이 기존 token을 재사용하지 않는다. `context()`는 해당 창의 빌린 tree/input 참조를 반환한다. 직접 닫지 말고 `closeWindow()`를 사용한다.
- 실제 native window/GPU/queue/swapchain 생성·destroy·present·OS input method는 platform adapter의 책임이다. Core에는 HWND, XCB, AppKit, SDK, GPU 용어·header·link 의존성이 없다. 한 UI 스레드에서만 owner 작업을 수행하며 타 스레드는 wrong_thread, 닫힌 host는 closed, 제거/foreign handle은 stale_handle을 반환한다.
- 창 callback과 dispatch는 동기 실행한다. callback이 host를 파괴하거나 예외를 던지지 않는다. 일반 재진입 변경은 busy. clipboard만 기존 TextInput key 처리에서 동기 접근 가능하도록 하되 recursive clipboard 요청은 busy다.
- 명시 close는 native 포커스·capture·composition을 종료하고 tree/dispatcher 수명을 폐기한다. 종료 중 callback이 실패해도 old session/tokens는 소멸하고 최초 오류를 전달한다. 소멸자는 callback을 호출하지 않고 내부 lease를 파괴한다.

## 입력과 좌표

| 계약 | 동작 |
|---|---|
| `LogicalKey` / `keyCode()` | 기존 control key 숫자 및 ASCII uppercase shortcut 값 보존. 고정 special key·digits/letters/F1~F24·punctuation logical ID. OEM/native platform 숫자를 직접 전달하지 않는다. Shift/Control/Alt/Meta 기존 bitmask, down/up/repeat 분리. |
| `key()` | native focus 창만 전달. 기존 InputDispatcher의 capture/target/bubble 및 shortcut 재사용. 처리되지 않은 최초 Tab / Shift+Tab은 focus traversal; handler가 기본 동작을 막으려면 handled 반환. IME session active 동안 native adapter는 IME에 우선 전달하고 일반 key/text는 busy. |
| `HostWindowMetrics` / `toLogical()` | physical client extent와 DPI scale, minimized, monotonic revision(동등 metrics no-op). finite 양수 scale; non-minimized 0 extent·비정상 좌표 거부. 좌표는 physical / scale, 음수 client 좌표(Capture)를 보존. |
| `pointer()` | host hit-test callback에 logical point 제공; stale/foreign hit 거부, 숨김 대상 제외. 기존 pointer capture lease와 route를 그대로 사용. Native capture loss·focus loss·minimize 또는 close 때 `cancelPointers()`가 원래 lease만 cancel delivery 후 잔여/재획득 lease도 해제한다. |
| `scroll()` | 물리 position → logical; pixel delta도 동일 scale로 변환. line/page delta는 플랫폼에서 정한 step을 그대로 유지. hit-test는 Core가 검증하여 callback에 제공한다. 기존 InputEvent variant를 확장하여 기존 key/pointer handler를 깨뜨리지 않는다. |
| `setFocused()` | 한 host의 native focus 창은 하나. 전환/blur/minimize는 이전 Core 포커스·캡처·IME를 제거하며 callback 오류가 있어도 OS 창 전환을 반영한다. 다시 focus된 창의 component 선택은 host 또는 Tab 순서가 설정. |
| `readClipboard()/writeClipboard()` | 현재 native focus 창의 callback에만 요청하며 UTF-8/NUL 검증. 외부 OS clipboard를 임의로 초기화하지 않는다. |
| `now()` | `std::chrono::steady_clock` 기반 monotonic host clock. |

## 텍스트 프로토콜

`commitText()`는 native 문자 input에서 UTF-8을 현재 focus component에 보내며 기존 TextInput/다중 편집 모델에 연결할 수 있다. `beginComposition()`은 그 시점의 component generation과 InputDispatcher focus identity에 묶인 독립 token을 반환한다. `updateComposition()`은 preview 및 그 문자열 안의 UTF-8 scalar 경계 anchor/caret만 전달한다. model change는 `commitComposition()`(성공한 한 번)에서만 수행한다. 정상 취소는 `cancelComposition()`이다.

UTF-8 malformed, embedded NUL, interior byte offset는 전달 전에 거부한다. 콜백은 commit 실패에 committed model을 바꾸지 않는 계약을 지켜야 하며 같은 token으로 retry 가능하다. 포커스 변경, 숨김/제거, blur/refocus, 최소화, close는 old token을 무효화한다. Core context에서 직접 tree/focus 변경했으면 다음 frame 전에 `synchronizeInput()` 호출로 invalid preview를 취소할 수 있다; 다음 host ingress도 확인한다. Native result들의 token이 누락되거나 새 token과 다르면 stale_handle이다. IME 주변 문서 range/clauses/candidate geometry, 실제 시스템 IME와 복잡한 multi-line editor는 P11-11/P13-06의 확장 수용 조건이다.

## 사용 예 (Core만 링크)

```cpp
#include <graphics-ui/core/application_host.hpp>
using namespace graphics_ui::core;

auto application = ApplicationHost::create().value();
HostWindowCallbacks callbacks;
callbacks.hit_test = [](LayoutPoint p) -> std::optional<ComponentHandle> {
    // 현재 LayoutFrame에서 logical client 위치를 hitTest한다.
    return {};
};
auto window = application->openWindow({1200, 800, 1.5, false}, std::move(callbacks)).value();
auto context = application->context(window).value();
// context.tree.commit(...), context.input.setHandler(...)
// Native WM_SETFOCUS adapter 예: application->setFocused(window, true)
// Native pointer adapter 예: application->pointer(window, {PointerAction::move, 1, 300, 120})
// Native WM_NCDESTROY adapter 예: application->closeWindow(window)
```

실제 독립 설치 소비자는 `tests/core-consumer/main.cpp`에 포함된다. 이 예는 public Core library를 사용하는 방식이며 OS window 생성이나 별도 GPU backend를 제공하지 않는다.

## 검증 방식 및 실패 보존

- `tests/core_application_host_tests.cpp`: 2개 logical 창과 별도 host, 실제 ComponentTree/InputDispatcher/TextInput/Button, legacy key/shortcut와 Tab, 물리 DPI 2/1.25/1.5, pointer capture/scroll, UTF-8 surrogate 결과, Korean preview/commit/retry, stale/foreign/window close·recreate, nested clipboard, 잘못된 값/offset/입력 thread, native focus transfer 및 실패하더라도 terminal cleanup. 원래 lease와 callback 재획득 충돌을 검증한다.
- `tests/win32_application_host_tests.cpp`: 실제 숨김 HWND 2개를 생성해 서로 다른 DPI 및 extent, Win32 key/repeat/OEM/UTF-16 surrogate, WM_CAPTURECHANGED/WM_KILLFOCUS/WM_SIZE/WM_DPICHANGED, screen-to-client wheel, WM_IME_START/COMPOSITION/END/CHAR와 늦은 result, WM_NCDESTROY 메시지를 실행한다. foreground에 창을 띄우지 않으며 IME payload/clipboard/modifiers는 결정론적 fixture 주입(실제 시스템 IME나 clipboard 쓰기/후보창 및 물리 입력 관찰 아님). 실제 새 native 제품 adapter의 완성으로 취급하지 않는다.
- 초기 Windows 선택 검증 2/2 및 기존 Core 43/43은 통과했으나 설치 consumer의 새 예제 local 변수 `root`가 기존 변수명과 충돌했다. scope 분리 후 설치 소비자를 검증했고 초기 실패를 보존한다.
- 첫 Linux GCC 13.3.0 기본 Release -O3 전체 빌드는 변경하지 않은 `tests/core_controls_tests.cpp:136`에서 GCC 내부 오류 `try_forward_edges, cfgcleanup.cc:580`로 중단했다. 테스트와 원 코드 변경/제외 없이 새 Host/Input/Text를 동일 O3로 별도 검증하고 전체 regression을 명시적인 O2 Release profile로 구분했다. 이전 자료를 삭제하지 않았고 Linux 전체 -O3 성공으로 기록하지 않는다.

| 실제 검증 | 결과 |
|---|---|
| Windows 최종 MSVC 19.44.35228.0 Release Core/기존 headless·숨김 Win32 | 43/43; 공통 Host 47 assertions, native HWND fixture 25 assertions |
| Windows 최종 독립 Core 설치 소비자 | 1/1; dumpbin에서 MSVC/CRT/KERNEL32 이외 OS UI/GPU/SDK 링크 없음 |
| Windows 최종 Release ASan | 6/6 (Host/Native/Input/Text/Controls/Lifecycle) |
| Linux GCC 13.3.0 default Release O3 | 신규 Host/Input/Text 3/3 |
| Linux GCC 13.3.0 명시적 Release O2 | 기존 Core/headless 포함 38/38 |
| Linux 독립 Core 설치 소비자 | 1/1; ldd에서 C++ 표준 런타임·C 런타임 외 OS UI/GPU/SDK 링크 없음 |

Linux는 Ubuntu 24.04.5, Docker Desktop isolated image `graphicssdk-llgl-linux-validation-pilot:20261030`, sha256:2e9e618b3c8caf84f00131363411ac013333c295aeaaead2589a986021fb3a88, `--network none` 및 read-only source bind로 검증했다. GPU나 Linux native display/input은 실행하지 않았다. Windows도 실제 사용자 foreground/IME/clipboard를 조작하지 않았다. Linux full O3 ICE, Windows 초기 consumer build 실패 및 모든 최종 logs를 보존한다. 성능 결과는 측정하지 않았다.

## 재현

```sh
cmake -S . -B out/host-core -DBUILD_TESTING=ON -DGUI_BUILD_SDK_ADAPTER=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build out/host-core --config Release --target gui_core_application_host_tests gui_core_input_tests gui_core_text_tests
ctest --test-dir out/host-core -C Release -V -R '^core_(application_host|input|text)_contracts$'
# Windows에서 추가:
cmake --build out/host-core --config Release --target gui_win32_application_host_tests
ctest --test-dir out/host-core -C Release -V -R '^application_host_win32_contracts$'
```

[원자료 SHA-256 manifest](../benchmarks/results/phase11/2026-11-29/application-host-portable-01/manifest.json) — raw configure/test logs, build logs archive, 설치 consumer 및 실행 재현 script. [개발 상태](DEVELOPMENT_STATUS.md). P11-12 완료 범위는 portable Core와 Windows protocol fixture이며 P11-11 전체는 여전히 미완료다.

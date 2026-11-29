# P11-14 — Linux X11 Application Host 및 XIM UTF-8 commit

> 이 문서는 P11-14 당시 commit-only profile의 역사적 구현/증거다. 이후 P11-15 외부 XIM callback-style 추가 구현과 새 증거는 [Linux 외부 XIM](P11_LINUX_XIM_INLINE.md)을 참조한다.

2026-11-29. [P11-12 공통 Host 계약](P11_APPLICATION_HOST.md)과 [P11-13 Windows Settings 연결](P11_WIN32_SETTINGS_HOST.md) 후 Linux 제품 기반의 독립 native adapter를 추가했다. P11-14의 수용 범위는 **X11 native 창/input/clipboard, local XIM commit 및 SDK XCB software surface**다. P11-11 전체와 P11-05 물리 Linux GPU 수용은 별도 미완료다.

## 선택형 빌드 및 API

`GUI_BUILD_X11_HOST=ON`은 Linux에서만 허용하며 기본 OFF다. 선택 target `GraphicsUI::X11Host`는 C++23 `GraphicsUI::Core`를 링크하고 내부 Xlib/Xlib-XCB/XCB를 사용한다. 공개 플랫폼 header는 `<graphics-ui/platform/x11_host.hpp>`이다. Core 공개 API/export 및 설치 component에는 X11, XTest, Pango, SDK 의존성을 추가하지 않는다. 현재 별도 X11Host target은 source/add_subdirectory 소비 범위이며 설치 플랫폼 패키지/배포 검토는 P19 후속이다.

```cmake
set(GUI_BUILD_X11_HOST ON CACHE BOOL "Build Linux native host")
add_subdirectory(path/to/GraphicsUI graphicsui)
target_link_libraries(my_app PRIVATE GraphicsUI::X11Host)
```

```cpp
#include <graphics-ui/platform/x11_host.hpp>
using namespace graphics_ui;
auto host = x11::Host::create().value();
auto window = host->openWindow({"GraphicsUI", 800, 600, 0, 0, 1.0}).value();
auto context = host->application().context(window).value();
// context.tree + context.input: mount components and register handlers.
// nativeSurface(window): borrowed XCB connection/XID for SDK SurfaceKind::Xcb.
// dispatchNext(timeout): process native input/window/selection events.
// On close_requested: retire GPU resources, then host->closeWindow(window).
```

- 한 owner thread가 X11 Display, XCB connection, XIM/XIC 및 common ApplicationHost를 관리한다. 실제 XID당 고유 common window handle을 발급한다. Xlib 이벤트 큐를 단독으로 소유하고 SDK는 같은 연결의 borrowed XCB surface 식별자만 받는다. 별도 event polling/XCB disconnect를 하지 않는다. [X.Org Xlib-XCB 공유 연결](https://www.x.org/guide/xlib-and-xcb/).
- Native 창 생성/Map/Configure/Focus/Unmap/Destroy/WM_DELETE_WINDOW을 common metrics/generation/lifetime에 연결한다. WM_DELETE_WINDOW은 close_requested event이며 GPU retire 전 자동 destroy하지 않는다. 외부 DestroyNotify 및 explicit close는 native/common session을 폐기한다.
- 공개 NativeSurface는 연결/XID를 빌리는 값이다. 창 close 전 SDK GPU/swapchain을 detach해야 한다. X server I/O disconnect recovery 및 clipboard-manager persistence는 현재 계약이 아니다.
- 물리 extent는 actual ConfigureNotify, DPI scale은 explicit per-window host policy를 사용한다. 유한 양수 검사 및 Core 좌표 변환, native window Unmap 구간 focus/capture/session 무효화. 실제 모니터별 자동 DPI 감지/Wayland는 별도다.

## 실제 입력과 clipboard

| 범위 | 구현 |
|---|---|
| XKB logical key | 현재 group의 기준 key symbol을 canonical LogicalKey로 변환. ASCII shortcut 값 및 Shift/Ctrl/Alt/Meta, OEM punctuation·navigation·F keys. ModifierMap을 조회하고 MappingNotify에서 갱신. Detectable repeat 협상, 미지원 시 같은 timestamp release/press pair 처리; per-window pressed bitset. |
| X11 pointer | native client pixel 좌표를 Core에 전달. Button1/2/3/8/9, move/up/down; XGrabPointer를 Core capture와 동기화하고 focus/unmap/close 및 terminal release에서 해제. Grab 실패는 Core cancel과 오류로 처리. |
| scroll | X11 wheel buttons 4~7을 line 단위 vertical/horizontal 변환; Core callback의 logical coordinates 및 hit verification. |
| text | XFilterEvent로 XIM 우선 처리, XIC의 Xutf8LookupString으로 UTF-8 commit; 기존 routed key/shortcut가 처리한 경우 일반 text 중복 방지. 텍스트가 아닌 focus target 또는 model validation의 정상 거부는 unhandled receipt. XIC 부재 fallback은 ASCII 범위이고 capability false. |
| XIM profile | 지원하는 XIMPreeditNothing/StatusNothing 또는 PreeditNone/StatusNone만 선택. `require_xim`이 필요하면 미지원 생성은 실패. 앱이 locale/locale modifiers를 설정하며 Host는 프로세스 전역 locale을 수정하지 않는다. Native focus transfer/Unmap 시 XIC reset 문자열은 폐기. Local XIM compose를 실제 테스트. |
| IME session | native X11 창에 묶인 common token은 실제 FocusOut/Unmap으로 무효화된다. Korean preedit는 common protocol deterministic fixture이며 XIM inline callback으로 실행한 것이 아님. `inline_preedit=false`를 명시적으로 반환. 외부 IME inline preedit/clauses/candidate geometry는 후속. [X.Org XIM protocol](https://www.x.org/releases/X11R7.7-RC1/doc/libX11/XIM/xim.pdf) |
| clipboard | common Host의 focused-window read/write callback을 X11 CLIPBOARD selection으로 제공(호출자가 전달한 clipboard callback 대신 native 구현 사용). UTF8_STRING 및 TARGETS 기본 변환, 별도 peer에서 보낸 실제 UTF-8 및 property/selection notify 회수. 64 KiB, 기본 250ms bounded wait, 별도 requestor XID로 late reply 격리, arbitrary UI event 재진입 없음. 미지원 target/encoding/INCR/oversize 및 timeout 명시 오류. Owner 창 종료 시 selection도 잃는다. TIMESTAMP/MULTIPLE, INCR, PRIMARY, clipboard manager persistence 등 완전한 ICCCM target set은 이 범위가 아니다. [ICCCM selection](https://www.x.org/docs/ICCCM/icccm.pdf). |

직접 common text callback과 native event callback이 다시 close/resize할 때 native mutation을 거부하며 Core의 close가 busy로 거부되면 native resource를 먼저 삭제하지 않는다. 직접 routed handler의 close/close-host 거부, native focus 이동 시 capture 및 pending XIM prefix, unmap/remap과 외부 DestroyNotify를 검사했다.

## 의존성과 환경

검증 이미지 `graphicsui-linux-host-validation:20261129`, ID `sha256:530995c6f8d74393fd40c3824be800d30166d37be3bb268497e17b2adbda2df7`. 이전 Pango 검증 이미지에 Ubuntu 24.04.5의 libx11-xcb-dev 및 libxtst-dev를 새 이미지 내부에만 공식 apt로 설치했다. 호스트 시스템 패키지나 드라이버/정책은 변경하지 않았다. Native 실행은 network none 및 read-only source bind, private Xvfb. XTest fixture는 CTest의 xvfb-run -a와 xauth, 별도 800×600×24 display에서만 실행(명시 isolation env 확인); 실제 호스트 desktop에 synthetic input을 보내지 않는다. GPU는 독립 640×480×24 Xvfb 및 process-local pinned VVL 1.3.290/lavapipe를 사용했다.

| 입력 | 실제 패키지 |
|---|---|
| Xlib/Xlib-XCB | libx11-dev, libx11-xcb-dev 2:1.8.7-1ubuntu0.1 |
| XCB | libxcb1-dev 1.15-1ubuntu2 |
| XTest (테스트 전용) | libxtst-dev 2:1.2.3-1.1ubuntu0.1 |
| Xvfb (테스트 전용) | 2:21.1.12-1ubuntu1.9 |

X.Org/MIT-style 및 각 구성요소의 배포판 copyright/license 원문을 증거 ZIP에 보존했다. 자체 소스는 공개 API만 호출하며 upstream 소스·공유 라이브러리·글꼴을 복제·배포하지 않는다. 사용 버전과 역할은 dependencies.lock.json에 기록했다. [공식 Xlib 레퍼런스](https://www.x.org/releases/X11R7.6/doc/libX11/specs/libX11/libX11.html).

## 검증 및 재현

Linux에서 Xlib/Xlib-XCB/XCB 개발 패키지가 필요하고 BUILD_TESTING=ON이면 XTest, xvfb-run, xauth도 필요하다.

```sh
cmake -S . -B out/x11-host -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DBUILD_TESTING=ON -DGUI_BUILD_X11_HOST=ON -DGUI_BUILD_SDK_ADAPTER=OFF
cmake --build out/x11-host --target gui_x11_host_tests gui_core_application_host_tests
ctest --test-dir out/x11-host -V -R '^(x11_host_contracts|core_application_host_contracts)$'
```

SDK 조합에서는 GUI_BUILD_SDK_ADAPTER=ON, GUI_ENABLE_LINUX_GLYPHS=ON, GFX_ENABLE_VULKAN=ON, GFX_VULKAN_XCB=ON, GUI_TEST_VULKAN_SOFTWARE=ON 및 reviewed Vulkan-Headers/ICD/VVL을 적용한다. 기존 외부 native surface fixture는 선택형 Host의 실제 Xlib/XCB 연결과 XID로 swapchain을 생성·present·resize한다. 실제 test receipt는 host_window=x11_application_host로 분리한다.

초기 run에서 기존 Core 테스트 11/11은 통과했으나 새 X11 test는 non-text button focus에 ordinary character를 전달할 때 model invalid_argument로 종료했다. 분리 stage/line 진단 후 예상 가능한 commit 거부를 unhandled receipt로 전환했고 137 검사 1/1을 확인했다. native capture focus-out/외부 DestroyNotify 추가 후 145 검사, 마지막 직접 Core callback/host close 재진입 경계 보강 후 147 검사까지 원래 실패·중간 실행을 별도 보존했다.

| 최종 실제 실행 | 결과 |
|---|---|
| Linux X11 native, XTest, local XIM, independent XCB clipboard peer | 147 assertions, 실제 mapped windows 2, shared XCB connection, native capture/focus/scroll/DPI, Unicode Compose/clipboard, common token retirement, bounded clipboard timeout/oversize/malformed, native close/DestroyNotify PASS |
| Linux stable SDK+X11+Pango CTest | 19/19; software Vulkan validation-on |
| X11Host native BGRA8 surface | 34,560/34,560 exact pixels, max delta 0, 8 host Presents, 1 host resize, validation/zero-copy/lifetime PASS |
| 기존 external image/glyph 회귀 | 704 exact image pixels; 368,640/368,640 exact glyph pixels, max delta 0 |
| Linux installed Core with host ON | 1/1, ldd no X11/XCB/XTest/Pango/SDK |
| Linux SDK OFF ASan/LeakSanitizer | 2/2 (native 147 checks 및 common 47 checks), sanitizer error 없음 |
| Windows default OFF | 12/12, non-Linux ON 명시적 configure 거부 |
| X11-XCB 개발 패키지 없는 기존 Linux 이미지 default OFF | 1/1, ldd no optional native dependency; ON missing dependency 명시 거부 |

안정 SDK fingerprint f087dfc25690055367ae4df0fbb8d3b9533b348522ce3450e5d20997d0416f5d와 원 pin 유지. GPU software adapter llvmpipe (LLVM 20.1.2, 256 bits), ID 5892941257450743403. 새 X11 연결을 software GPU surface에서 검증했으나 물리 GPU/native desktop 화면이나 실제 시스템 다국어 IME를 검증한 것은 아니다. 성능 benchmark는 별도이며 결과를 성능 향상으로 해석하지 않는다.

[원자료 SHA-256 manifest](../benchmarks/results/phase11/2026-11-29/linux-x11-application-host-01/manifest.json) · [개발 상태](DEVELOPMENT_STATUS.md).

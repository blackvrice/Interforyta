# P11-16 — Linux X11 XIM 후보 위치(spot) 전달

> 후속 공통 preedit feedback span 및 Settings 표시, 순수 XIM no-string의 libX11 한계는 [P11-17/P11-18](P11_IME_FEEDBACK_STYLE.md)을 참고한다. 이 문서의 검증 결과는 P11-16 실행 당시의 기록이다.

## 범위

P11-15의 외부 XIM callback-style XIC에 현재 caret baseline을 전달하는 선택형 native API를 연결한다.
이 ID는 실제 XIM 서버에서 XIC별 client-relative 좌표의 수신을 검증한다. IME 서버가 후보창을 실제로 그리는지, 어느 모니터에 배치하는지, 특정 언어 엔진이 hint를 따르는지는 해당 ID의 수용 범위가 아니다.

## API 및 수명 계약

```cpp
const auto capabilities = host.capabilities(window);
if (capabilities && capabilities->ime_spot_request) {
    const auto sent = host.setImeSpot(window, focusedTextComponent,
        {caretLogicalX, caretLogicalBaselineY});
    // 오류를 소비자에게 전달한다.
}
```

- logical client 좌표는 창의 현재 DPI scale을 곱하고 가까운 정수 pixel(정확히 절반인 경우 0에서 멀어지는 방향)로 반올림한다. x는 다음 문자가 시작하는 위치, y는 현재 줄의 baseline이다. native focus window는 client window와 동일하므로 root/screen 좌표를 더하지 않는다.
- XIM wire XPoint의 signed 16-bit 범위(-32768~32767)를 반올림한 결과에 적용한다. 음수도 표현 가능한 client-relative 값으로 허용하며 임의 정규화나 화면 좌표 clamp를 하지 않는다.
- text-enabled callback-style XIC 및 build-time Xlib 1.8.2 이상에서만 요청 가능하다. 기존 local Compose commit-only profile 및 이전 버전은 spot capability false, 요청 거부. Xlib의 수정은 [배포판 libX11 1.8.2 upstream release history](https://salsa.debian.org/xorg-team/lib/libx11/-/tree/libx11-2_1.8.3-3)를 참고했다. 원래 [Xlib 명세의 spot baseline 계약](https://www.x.org/releases/X11R7.6/doc/libX11/specs/libX11/libX11.pdf)은 over-the-spot style에 대한 것이므로 callback profile의 실제 전송은 아래 server fixture로 확인한다.
- `ime_spot_request`는 build/profile eligibility이며 IME 제품별 후보 UI 표시 보장이 아니다. `XVaCreateNestedList`와 `XSetICValues(XNPreeditAttributes, ..., XNSpotLocation)`를 통해 native IC에 전달한다. Xlib가 거부하면 평가 오류. 성공은 Xlib의 요청 수락이며 remote UI 관측의 대체가 아니다.
- 현재 native focus와 common Host window focus, Core component handle의 정확한 현재 focus를 모두 검사한 뒤 native 요청을 보낸다. ID가 오래되거나 다른 tree/target인 경우 거부. 콜백 재진입 및 외부 스레드 호출은 기존 owner-thread 계약대로 거부한다.
- 같은 XIC의 동일한 rounded pixel spot은 최근 성공 요청과 비교하여 추가 native 요청을 건너뛴다. FocusOut, Unmap, 다른 native 창으로 focus 이전, close 등에서 cache가 폐기된다. 거부는 cache에 반영하지 않는다.
- 소비자가 현재 caret/baseline 위치를 알고 있으므로 layout, scroll, DPI 또는 focus가 바뀌면 현재 frame의 좌표를 다시 제출한다. API가 자동으로 caret를 계산하거나 오래된 layout snapshot의 위치를 재사용하지 않는다. XIM transport에 자체 focus generation ID나 후보 UI acknowledgement는 없다.

| 조건 | 결과 |
|---|---|
| 미지원 build/profile 또는 NaN/Infinity/정수 범위 초과 | invalid_argument |
| Native foreground focus 없음, minimized 또는 callback 재진입 | busy |
| 폐기된 window 또는 현재 focus와 일치하지 않는 target | stale_handle |
| host 종료, 다른 thread | closed, wrong_thread |
| Xlib attribute 거부 또는 nested-list 할당 실패 | evaluation_failed, out_of_memory |

공개 Core 및 GraphicsSDK 의존성은 변경하지 않았다. 기존 X11/XCB만 제품에 사용한다. 기존 xcb-imdkit 1.0.6의 test-only server는 별도 native XCB 연결에서 실제 IC update receipt와 XID를 기록한다.

## 재현

P11-15에서 승인된 Docker image graphicsui-x11-xim-validation:20261129 (sha256:1a3a606a1de260c9afa381894ec26a574cee074d0c55e8fe3ef091c31fa9733f), Ubuntu 24.04.5 LTS / libX11 1.8.7 / GCC 13.3 / xcb-imdkit 1.0.6-1을 재사용했다. 새 시스템 패키지나 SDK revision 변경 없음. 별도 Xvfb/xauth, network none, read-only source mount이며 PC 전경 창을 조작하지 않는다.

```sh
cmake -S . -B out/xim-spot -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DBUILD_TESTING=ON -DGUI_BUILD_X11_HOST=ON -DGUI_TEST_X11_EXTERNAL_XIM=ON
cmake --build out/xim-spot --target gui_x11_host_tests gui_x11_xim_tests gui_core_application_host_tests
ctest --test-dir out/xim-spot -V -R '^(x11_host_contracts|x11_external_xim_contracts|core_application_host_contracts)$'
```

## 실제 spot 수신 확인

두 실제 XID의 window origin은 (80,100), (320,220)으로 다르게 설정했다. 서버에서 반환한 spot은 root 좌표를 더하지 않은 physical client 좌표다.

| # | XIC | logical spot | DPI | 기대/실제 physical spot |
|---:|---|---|---:|---|
| 1 | 첫 창 | (17.4, 21.6) | 1.0 | (17,22) |
| 2 | 첫 창 | (-0.5,-1.5) | 1.0 | (-1,-2) |
| 3 | 첫 창 | (-32768,32767) | 1.0 | (-32768,32767) |
| 4 | 첫 창 | (17.4,21.6) | 1.5 | (26,32) |
| 5 | 첫 창, preedit active | (40,30) | 1.5 | (60,45) |
| 6 | 두 번째 창 | (12.25,18.25) | 2.0 | (25,37) |
| 7 | 첫 창, native refocus | (40,30) | 1.5 | (60,45) |
| 8 | 첫 창, unmap/remap 후 refocus | (40,30) | 1.5 | (60,45) |

동일 physical spot 재요청, 다른 창/target, focus 없음, 잘못된 좌표 및 DPI 곱 overflow, callback 재진입, 잘못된 thread, unmap/retired generation을 검사했다. 취소·조합·커밋 및 TextInput undo/redo 기존 검사도 유지했다.

## 검증 결과

| 실행 | 결과 |
|---|---|
| 첫 Linux Release O3 | 3/3, 외부 XIM 62 / spot receipt 8 / local 149 / common 47 checks |
| 최종 Linux Release O3 | 3/3, 외부 XIM 65 / spot receipt 8 / local 149 / common 47 checks |
| ASan/LeakSanitizer O3, SDK OFF | 3/3, 동일 65/8/149/47 |
| fixture 미설치 기존 이미지 | 1/1, local 149; ON-without-host 및 ON-without-package 구성 거부 2/2 |
| 초기 full stable SDK O3 | GCC 13 ICE: 변경하지 않은 examples/headless/settings_fixture.cpp에서 `try_forward_edges` (settings.hpp:600), build 실패·CTest 미실행. 로그 보존. |

| 별도 stable SDK O3 (Settings/screen 제외 분리) | 10/10, 설치 Core 1/1; 실제 X11, 외부 XIM, Mock, shader, lavapipe image/glyph/surface 검사 |
| 전체 stable SDK O2 (-O2 -DNDEBUG) | 20/20, 설치 Core 1/1; 동일 20개 정확성 검증 기준 유지, O3 성공으로 재귀속하지 않음 |
| O3 분리 및 O2 각각의 GPU oracle | BGRA8 shared X11Host surface 34,560/34,560 exact, external image 704 exact, Linux glyph 368,640/368,640 exact, max delta 0; validation/zero-copy/lifetime PASS |
| 설치 의존성 및 fixture 경계 | 각 설치 Core ldd: X11/XCB/imdkit/Pango/SDK/Vulkan 없음; 일반 X11 Host에 imdkit 링크 없음 |

최초 full O3는 실패한 상태로 기록하며 Settings/screen은 O2 전체 경로에서 실행했다. 실패 지점의 두 source Git blob은 시작 revision과 동일함을 확인했다. 테스트 제외를 O3 full 통과로 표현하지 않는다. CPU/GPU latency 및 spot 요청 시간은 측정하지 않았다. 실제 실행·초기 실패·원자료 해시는 [manifest](../benchmarks/results/phase11/2026-11-29/linux-x11-ime-spot-01/manifest.json)를 참고한다.

## 수용하지 않은 범위

실제 IME의 후보창 UI 표시/positioning, mixed-monitor DPI, actual multilingual system input, Core preview feedback clauses/시각 스타일, Wayland, macOS AppKit, physical Linux Vulkan은 미검증이다. libX11 1.8.2 이전 버전의 실제 라이브러리 실기, 서버별 XSetICValues 거부/동적 라이브러리 불일치 또한 별도 환경 검증이 필요하다. 본 ID는 XIM 후보점 전달 계약으로 한정하며 P11-11 전체를 완료로 승격하지 않는다.

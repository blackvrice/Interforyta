# P11-15 — Linux X11 외부 XIM 인라인 조합 입력

> 이 문서는 P11-15 당시의 외부 XIM inline protocol 기록이다. 후속 후보 위치 전달 계약은 [P11-16](P11_LINUX_XIM_SPOT.md)을 참고한다. 기존 결과/한계는 해당 실행 당시의 근거로 보존한다.

## 범위와 완료 기준

P11-14의 X11 ApplicationHost에 선택 가능한 callback style을 추가했다.
실제 X server의 XIM transport에서 별도 XCB IMDKit 서버가 전송한 START/DRAW/CARET/DONE/COMMIT을 Xlib가 dispatch하도록 했다.
이 작업은 **외부 XIM 프로토콜과 Core TextInput 입력 계약**의 수용이며, 물리 Linux desktop의 실제 Fcitx/IBus 언어 엔진이나 candidate popup 배치의 수용은 아니다.

| 경계 | 계약 |
|---|---|
| XIC profile | 텍스트 callback이 있는 창은 서버가 지원하는 XIMPreeditCallbacks + XIMStatusNothing/None을 우선 시도한다. 비지원/생성 실패 시 기존 commit-only profile을 사용한다. Options::require_inline_preedit는 host profile 부재 및 text-enabled XIC 생성 실패를 명시적으로 거부한다. |
| capability | WindowCapabilities::inline_preedit는 실제 callback-style XIC를 만들었을 때만 true다. local Compose의 commit-only XIC는 false다. |
| 조합 | START에서 현재 창/포커스에 묶인 Core HostCompositionHandle을 발급한다. DRAW의 변경 구간은 XIM 문자 인덱스이며 locale multibyte/wchar 문자열을 Unicode scalar로 변환한다. 증분 삽입·교체·삭제를 적용하고 CARET은 UTF-8 바이트 offset으로 전달한다. 64 KiB 제한, 잘못된 구간/문자/모델 거부에서 pending token을 취소한다. Null 문자열의 feedback-only 갱신은 텍스트를 변경하지 않는다. |
| 확정 | DONE에서 preview를 지우되 다음 synthetic COMMIT을 위해 token을 유지한다. COMMIT before DONE 및 DONE before COMMIT 모두 한 번의 Core commit으로 처리한다. 일반 키가 Core에 도달하거나 새 START/포커스 상실·unmap·close가 발생하면 pending token을 폐기한다. |
| 포커스 | Native reset 중 발생한 callback과 reset 문자열을 무시한다. 취소 후에 도착한 orphan commit은 새로운 START 또는 새로운 native key까지 거부한다. XIM에는 Core token ID가 전송되지 않아 새 native key/START 이후 orphan을 무조건 구별하는 보장은 없다. |
| 이벤트 | XFilterEvent가 처리한 preview 변경에도 input receipt를 반환해 소비자가 repaint할 수 있다. C callback 경계 바깥으로 C++ 예외를 던지지 않는다. 기존 native reentry 금지/Core 독립성 유지. |

제품 빌드에서 추가로 요구하는 라이브러리는 없다. Linux Host는 기존 Xlib/Xlib-XCB/XCB를 사용하며 Core의 OS 독립 공개 API 및 설치 export는 변경하지 않는다.
XIM START 콜백은 Xlib의 일반 XIMProc(void result) 등록 형식과 달리 명세상 int 최대 길이를 반환하므로 해당 지점의 ABI cast가 필요하며 GCC -Wcast-function-type 경고를 기록했다.
참고: [Xlib callback contract](https://www.x.org/releases/X11R7.6/doc/libX11/specs/libX11/libX11.html), [XIM wire protocol](https://www.x.org/releases/X11R7.7-RC1/doc/libX11/XIM/xim.pdf).

## 격리 검증 환경과 재현

Linux Docker image graphicsui-x11-xim-validation:20261129 (sha256:1a3a606a1de260c9afa381894ec26a574cee074d0c55e8fe3ef091c31fa9733f), base graphicsui-linux-host-validation:20261129. Ubuntu 24.04.5 LTS, GCC 13.3, Xlib 1.8.7, 별도 XCB 연결의 xcb-imdkit 1.0.6 (Ubuntu libxcb-imdkit-dev/libxcb-imdkit1 1.0.6-1).
[공개 xcb-imdkit API](https://github.com/fcitx/xcb-imdkit)를 이용한 **test-only** 동적 링크이다. 제품 Host, 설치 Core 및 고정 SDK는 fixture를 요구하지 않는다. 소스/패키지를 bundle하지 않고 Ubuntu 배포판 copyright 원문 및 이미지 생성 로그를 증거에 보존한다 (LGPL-2.1/LGPL-2.1+, ISC 및 BSD-1-Clause 등 구성별 고지).

```sh
cmake -S . -B out/xim-tests -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DBUILD_TESTING=ON -DGUI_BUILD_X11_HOST=ON -DGUI_TEST_X11_EXTERNAL_XIM=ON
cmake --build out/xim-tests --target gui_x11_host_tests gui_x11_xim_tests gui_core_application_host_tests
ctest --test-dir out/xim-tests -V -R '^(x11_host_contracts|x11_external_xim_contracts|core_application_host_contracts)$'
```

GUI_TEST_X11_EXTERNAL_XIM 기본 OFF. ON은 Linux GUI_BUILD_X11_HOST 및 BUILD_TESTING과 xcb-imdkit 개발 패키지를 필요로 한다. fixture CTest는 명시적인 isolation env 및 xvfb-run -a/xauth (800×600×24, TCP disabled)를 사용한다. 제품 desktop에 synthetic key를 보내지 않는다. 서버는 실제 XIM IC profile/focus를 협상하고 별도 XCB event loop에서 protocol 메시지를 발행하며 Host callback을 직접 호출하지 않는다.
테스트는 C.UTF-8 locale의 COMPOUND_TEXT 혼합 ASCII/Japanese preedit와 3-byte multibyte 문자 위치, incremental edit, caret, delete, commit 두 순서, preview/model 분리, 실제 TextInput undo/redo, two native windows focus/late commit, invalid change rejection/recovery 및 재진입 차단을 확인한다.

## 실제 검증

| 실행 | 결과 |
|---|---|
| 첫 Linux Release | 3/3 (external 28, local 147, common 47 checks) |
| 최종 Linux Release | 3/3 (external 33, local 148, common 47 checks) |
| Linux ASan/LeakSanitizer, SDK OFF | 3/3, sanitizer 오류 없음 |
| 고정 SDK + software Vulkan + Pango + X11 + external XIM | 20/20, validation-on lavapipe |
| X11Host shared XCB BGRA8 surface | 34,560/34,560 exact pixels, max delta 0; host Present 8 / resize 1, validation/zero-copy/lifetime PASS |
| external image / glyph | 704 exact image pixels (max delta 0), 368,640/368,640 exact glyph pixels (max delta 0) |
| 설치 Core 독립 소비자 | 1/1; ldd에 X11/XCB/imdkit/Pango/SDK/Vulkan 없음. 기존 native Host 실행물에도 imdkit 링크 없음. |
| fixture 미설치 기존 Linux 이미지 | 기존 local X11 Host 1/1 (148 checks), ON-without-host 및 ON-without-package 구성 거부. 첫 boundary 스크립트 마지막 행의 shell syntax 오류는 별도 원자료로 보존하고 LF 파일로 재실행. |

[검증 manifest](../benchmarks/results/phase11/2026-11-29/linux-x11-inline-xim-01/manifest.json)의 raw log/script/package notices/archive와 해시를 참고한다.
모든 실행은 별도 경로, network none 및 source read-only mount에서 수행했다. 고정 GraphicsSDK revision은 변경하지 않았다.

## 남은 범위

- 실제 시스템 IME의 multilingual composition/candidate UX (Fcitx/IBus 등), candidate geometry/spot negotiation, feedback clause/visual style(APIs에는 caret만 전달), 실제 IME UI 표시, physical monitor·GPU, Wayland 및 macOS AppKit. Word/visual-line CARET 이동은 current caret 유지이며 문자/절대/line start/end 이동만 구현했다.
- C.UTF-8 외 legacy multibyte locale 및 wchar callback 분기, feedback-only UI styling, XIM server restart/recovery는 본 외부 fixture에서 별도로 실기 확인하지 않았다.
- DONE-only는 preview clear 후 다음 Core key/START/focus transition까지 token을 유지한다. Native protocol이 조합 DONE과 standalone commit을 의미적으로 구분하지 못하는 경계로, 본 검증에서 단독 취소/일반 입력 전환의 실제 언어 엔진 동작까지 수용하지 않는다.
- P11-11은 P11-15만으로 완료하지 않는다. AppKit integration/candidate profile 및 P19-05 실제 시스템 IME 수용을 계속 추적한다.

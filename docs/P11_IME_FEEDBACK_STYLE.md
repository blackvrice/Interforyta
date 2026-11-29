# P11-17 — 공통 IME preedit feedback 구간과 Settings 표시

## 제품 계약

공통 Core에 OS 타입 없이 문자 조합의 presentation hint를 전달하는 `TextFeedbackStyle`, `TextFeedbackSpan`, `HostTextEvent::feedback`을 추가했다. 기존 `ApplicationHost::updateComposition(window, token, utf8, selection)` overload는 빈 feedback을 전달한다. 신규 overload는 feedback span을 받으며 모든 전달이 같은 focus-bound composition token을 사용한다. 초기 start/commit/cancel에는 feedback이 없다. Span은 callback 기간에만 빌린다.

- UTF-8 **scalar byte offset**의 half-open [begin,end), 정렬되고 겹치지 않는 nonempty span. 지정하지 않은 gap은 style 없음. zero style/unknown bits, 범위 초과, 역순/겹침, UTF-8 continuation 내부 boundary 및 잘못된 UTF-8은 callback 전에 거부한다.
- underline/reverse/highlight/primary/secondary/tertiary 독립 조합 flag를 지원한다. selection/caret와 feedback은 별개이며 committed text나 undo history에 영향을 주지 않는다.
- `projectTextFeedback(projected, preedit_start, preedit_bytes, feedback)`는 full preview의 grapheme 렌더링 경계로 확장한다. 서로 다른 scalar style이 한 grapheme을 공유할 때 OR로 합치고 인접 동일 style을 coalesce한다. 앞뒤 기존 문자열의 결합문자와 합쳐지는 경우에도 glyph 분할을 피한다.
- 개발 스냅샷 0.0.1의 public callback aggregate에 trailing span이 추가됐으므로 Core와 소비자를 함께 재빌드한다. 기존 호출 source 호환성과 빈 feedback 기본 표시를 유지한다.

## Linux XIM bridge와 경계

외부 XIM callback은 문자별 style vector를 UTF-32 preview와 동일 길이로 유지하되 public 이벤트에는 UTF-8 byte span으로 변환한다. 삽입·교체·삭제·caret/clear 시 스타일도 staging 후 동일 token으로 전달한다. 인접 동일 flag는 묶는다. XIM의 visual flags 6개만 portable flag로 매핑하고 XIMVisibleTo* visibility hints를 시각 style로 간주하지 않는다. Native feedback pointer가 없는 **문자 재전송**은 교체 구간만 neutral 처리하고 다른 구간은 보존한다. Focus/invalid update/commit/done/close 등에서 이전 style vector를 폐기한다.

Xlib API 명세에는 문자열 포인터가 null이고 feedback 배열이 있는 feedback-only callback이 정의되어 있다. 구현은 해당 형태에서 지정된 기존 문자 구간의 style만 바꿀 수 있다. 그러나 실제 Ubuntu libX11 1.8.7은 XIM_PREEDIT_DRAW의 **no-string wire bit**을 처리할 때 callback text 자체를 null로 내보내어 feedback 배열을 전달하지 않는다. 이는 일반 삭제 callback과 동일한 모양이므로 공개 Xlib callback만 사용하는 Host는 잃어버린 style을 복원할 수 없다. 첫 외부 fixture의 순수 feedback-only 시도가 실패했고, upstream libX11의 현재 `imCallbk.c` source에서도 no-string 분기에서 배열을 해석하기 전에 종료하는 동작이 확인된다. [Xlib callback specification](https://xorg.freedesktop.org/archive/X11R7.6/doc/libX11/specs/libX11/libX11.html#Preedit_Draw_Callback), [XIM wire specification](https://xorg.freedesktop.org/releases/X11R7.6/doc/libX11/specs/XIM/xim.html), [libX11 source mirror](https://github.com/mirror/libX11/blob/master/modules/im/ximcp/imCallbk.c).

실제 fixture에서 다음을 구분해 검증했다.

| 서버 메시지 | 실제 결과 |
|---|---|
| A + 일본어 あ + B에 mixed styles | bytes [0,1), [1,4), [4,5) 정확히 매핑 |
| 3-byte 漢 교체 | 교체 style만 갱신, 양쪽 보존 |
| 동일 문자열 재전송 + 스타일 변경 | 본문·token 그대로, 3개 인접 underline coalesce |
| no-feedback 문자열 교체 | 교체 범위 neutral, 다른 style 유지 |
| CARET 및 DRAW deletion | caret만 변경/삭제된 style만 해제 |
| DONE/COMMIT, focus cancellation, invalid draw | preview/styles 해제, committed text/undo 보존 |
| 순수 no-string wire | libX11에서 style 손실; 테스트의 불가능한 caret 조건은 안전하게 취소, 늦은 commit 거부. 이 경우 성공으로 기록하지 않음. |

No-string callback이 정상적인 deletion caret를 포함하면 Host는 삭제와 구별할 수 없으므로 preview 정확성을 보장하지 않는다. 이 미수용 wire 계약은 독립 ID **P11-18**로 분리했다. Xlib queue/transport 내부 가로채기, 비공개 parser 재구현, 시스템 라이브러리 패치·강제 업그레이드는 하지 않았다.

## 실제 표시

공통 Settings `NameComposition`에 projected grapheme style spans를 저장하고, `NameCompositionSession`과 Win32 `NameIme::accept`가 preview를 작성할 때 projection을 적용한다. 기존 `DecorateName` shaped rectangle 경계를 재사용하며 조합 feedback을 입력 영역 clip 안의 DrawCommand로 기록한다.

- primary/highlight/reverse: sample selection accent background. **reverse는 semantic flag로 보존하지만 이 sample은 문자 foreground를 정확히 반전하지 않고 강조 배경으로 나타낸다.**
- underline: 1.5 logical units; secondary: 2.5; tertiary: 0.75. 복합 style은 강조와 밑줄 함께.
- 미지정 gap은 별도 explicit style 없음, 모든 feedback이 없는 legacy preview는 기존 전체 composition underline 그대로.
- Core projection 테스트에서 combining-mark가 같은 grapheme에 합쳐질 때 style OR, 기존 본문과 결합하는 경계, 잘못된 UTF-8 구간을 확인. Settings headless의 deterministic range geometry oracle로 실제 display list의 배경 1/밑줄 2 draw rect를 정확히 확인하고 plain preview 복귀 및 undo를 검증했다.
- Windows 숨김 HWND의 실제 WARP D3D12 validation-on + DirectWrite layout에서는 portable feedback event를 기존 NameIme에 입력해 스타일 유무의 framebuffer를 대조했다. **193 changed pixels**, 모두 username clip 내부, 기존 조합 235 changed pixels, validation errors 0. 이는 실제 GPU draw 경로의 샘플 검증이며, Windows IMM32 GCS_COMPATTR 수집이나 실제 다국어 시스템 IME/UI 실기의 결과가 아니다.

## 검증·재현

Linux private Xvfb, GCC 13.3, Ubuntu 24.04.5, libX11 1.8.7 및 기존 xcb-imdkit 1.0.6-1 이미지 재사용. Windows MSVC 19.44.35228.0, 고정 SDK WARP validation. SDK snapshot과 제품 의존성은 변경 없음. 기존 P11-16 full O3 GCC ICE 때문에 전체 Linux SDK 경로는 처음부터 O2로 실행하며 O3 전체의 성공을 주장하지 않는다.

| 실제 실행 | 결과 |
|---|---|
| 첫 Linux O3 | 3/4; XIM no-string style-only receipt 실패 (원자료 보존) |
| 최종 Linux O3 native/Core/Unicode | 4/4; external XIM 77 / local X11 149 / Core Host 56 checks / Unicode 17 corpus 766 |
| Linux O2 stable SDK+Vulkan+Settings/Core | 21/21; Settings feedback projection 및 DrawCommand oracle 3개 |
| Linux O2 ASan/LeakSanitizer | 5/5, sanitizer 문제 없음 |
| Software Vulkan BGRA8 surface/image/glyph | 34,560 / 704 / 368,640 exact pixels, max delta 0, validation/zero-copy/lifetime pass |
| Windows MSVC Release | Core/Unicode/Settings/숨김 Win32 4/4 (Win32 25 checks) |
| Windows WARP D3D12 DirectWrite | IME/feedback 235/193 changed pixels, validation 0 |
| 설치 Core Linux (통합 run) | 1/1, X11/SDK/fixture 계층 전파 없음 |
| 첫 Windows 설치 Core consumer | compile 실패 C4819/C2001, 시스템 CP949에서 테스트 소스의 UTF-8 literal 해석 실패. 원자료 보존. |
| 최종 Windows 설치 Core consumer | 1/1, 테스트 UTF-8 바이트를 소스 코드페이지와 독립된 hex literal로 수정 (제품 API/UTF-8 값 동일) |
| 최종 Linux independent installed Core | 1/1, Host/SDK/fixture OFF의 최종 같은 consumer 소스 |

재현 스크립트와 원자료는 [검증 manifest](../benchmarks/results/phase11/2026-11-29/ime-feedback-style-01/manifest.json)에 보존했다. 전경 desktop을 조작하지 않았고 생성된 Core/SDK package의 별도 consumer를 실행했다. 성능/latency는 측정하지 않았다.

## 남은 수용

P11-18의 실제 no-string feedback-only transport, macOS AppKit native Host fixture, 실제 language IME, candidate popup 관측, Windows IMM32 native feedback-attribute 수집, Linux Wayland/physical desktop 및 IME별 시각 정책은 본 작업의 완료로 간주하지 않는다.

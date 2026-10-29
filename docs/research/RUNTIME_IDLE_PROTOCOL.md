# R3 사전 등록 — 유휴 상태의 process 자원과 GUI 활동

등록일 2026-10-28 · Asia/Seoul. 기준 기능 commit `3cc74ca`.
등록 과제는 `fixtures/runtime-idle.json`이다. 대상은 원래 native host의 unchanged M1 Dashboard다.
R1 입력/binding preflight와 capture를 완료하고 setup timer를 정지한 뒤 idle을 측정한다.
Qt/Slint에 측정용 heartbeat/timer를 추가하지 않는다. ImGui/RmlUi의 원래 frame loop와 pacing은 유지한다.

각 framework에 fresh process 3개, process마다 foreground/background/minimized를 30초씩 측정한다.
상태 순서는 회차마다 좌회전하여 각 상태가 각 위치에 한 번씩 온다. framework 순서도 회차마다 회전한다.
합계 12 process, 36 window, 명목 1,080초다. window 전 settle 2초는 통계에서 제외한다.
먼저 pilot 4 process/12 window에서 2초와 settle 0.5초로 계측을 확인하고 본 통계에서 제외한다.
실패 상태/timeout은 보존하며 자동 대체 표본을 추가하지 않는다.

상태는 controller의 별도 소유 focus anchor와 target HWND로 구분한다.

- foreground: target visible, non-minimized, GetForegroundWindow==target.
- background: target visible/non-minimized, controller anchor가 foreground.
- minimized: target IsIconic=true, controller anchor가 foreground.

target은 spawned PID의 window만 사용하고 focus anchor도 controller가 만든 창만 조작한다.
Win32 foreground 전환이 거부되거나 측정 중 상태가 바뀌면 실패/invalid로 남긴다.
상태를 100ms마다 실제 조회하며, 샘플링 사이의 짧은 상태 변화까지 입증하지 않는다.
focus/restore/minimize, capture, 인코딩과 종료 비용은 CPU 측정 window에서 제외한다.
pilot-01은 counter/CPU 수집 후에도 Windows foreground 전환이 거부되어 12개 상태 window가 실패했다.
본 실행 전 controller의 첫 anchor에 정상적인 mouse-up 입력을 받는 setup gate(최대 90초)를 추가했다.
소유한 창에 대한 Computer Use activation/click으로 이 gate를 확인한다. window/state 판정은 바꾸지 않는다.
후속 anchor는 실제 활성화가 가능한 경우에만 기존 controller 권한을 사용하고, 거부되면 입력을 다시 기다린다.
foreground lock/security 설정이나 다른 앱의 input queue를 변경하지 않는다. gate와 focus 조작은 timing 밖이다.
모든 조건을 유지하려면 다른 앱으로 포커스를 옮기는 사용자 입력이 없는 desktop 구간이 필요하다.
pilot-05에서는 초기 target 관찰 후 anchor로 돌아오는 상태 이탈을 세 host에서 기록했다.
본 실행 전 transition 준비를 보강한다: 5초 안에서 소유 창의 정상 활성화 요청을 최대 세 번 수행하고,
100ms 본 관찰을 시작하기 전에 준비 poll에서 1초 연속 상태 일치를 요구한다(준비 poll 50ms).
이후 기존 settle과 30초 window를 유지한다. 측정 window 안에서는 활성화를 재요청하지 않는다.
실패 pilot은 유지하고 새로운 pilot 전체를 통과한 뒤 본 실행을 시작한다.
Windows의 cross-thread 활성화는 비동기일 수 있다([공식 설명](https://devblogs.microsoft.com/oldnewthing/20161118-00/?p=94745)).
이번 이탈의 직접 원인을 비동기 처리라고 확정한 것은 아니다.
pilot-06 전체 통과 후 matrix-01은 상태 이탈과 target 조기 종료/setup timeout으로 실패했다.
2026-10-29 보강에서는 중간 종료/관찰 예외도 start와 이미 읽은 state poll을 보존하고,
가능한 경우 end 자원도 남긴다. 불완전 window는 실패이며 뒤의 상태를 시도하지 않는다.
exit code 0만으로 관찰 성공을 판정하지 않는다. native preflight/30초·상태·정상 종료 조건은 유지한다.
보강 후 새 pilot과 새 matrix를 사용하며 matrix-01 표본을 채워 넣거나 대체하지 않는다.

CPU는 GetProcessTimes의 kernel+user 누적 100ns 값의 차이로 구한다.
CPU%는 한 logical CPU=100%인 값과 active logical processors로 나눈 system-capacity 값을 따로 기록한다.
0은 CPU accounting granularity 아래일 수 있다. system/DWM/GPU 전체 사용량이 아니다.
working set 경계값과 lifetime peak working set을 구분하며 peak를 해당 상태의 평균/증가량으로 쓰지 않는다.

동일한 thread-local WH_GETMESSAGE hook으로 GUI thread의 PM_REMOVE 메시지 수를 관찰한다.
메시지를 읽거나 바꾸지 않고 counter만 증가시키며 CallNextHookEx를 유지한다. global hook은 사용하지 않는다.
이 수는 OS thread wakeup/전체 process event 수가 아니다. OS thread wakeups는 null이다.
Qt GUI dispatcher awake만 별도 관찰하고 다른 대상은 동등 hook이 없으면 null이다.
Qt frameSwapped, Slint BeforeRendering(지원 시), ImGui backend draw 호출과 RmlUi Render 호출은
서로 다른 범위의 counter다. GPU 완료 frame/성능 순위로 합치지 않는다.
Slint notifier가 unsupported이면 렌더 counter는 null이며 CPU/메시지 표본을 0으로 위장하지 않는다.

counter는 Windows named shared memory에 aligned lock-free 64-bit atomics로 게시한다.
parent가 읽기만 하므로 child에 polling timer/IPC heartbeat를 넣지 않는다. hook/atomic 계측 오버헤드는 존재한다.
controller polling은 측정 process 밖에서 수행하고 boundary query의 미세한 비동기성도 명시한다.
코드/규약/source/binary를 고정하고 전체 correctness 후 pilot과 본 실행을 수행한다.
수집 중 source/binary 변경, counter 역행, 잘못된 PID/thread, 상태 이탈, 부족한 30초 구간,
실패 exit/누락된 preflight/capture/metadata는 합격시키지 않는다.

공식 의미: [GetProcessTimes](https://learn.microsoft.com/en-us/windows/win32/api/processthreadsapi/nf-processthreadsapi-getprocesstimes),
[GetProcessMemoryInfo](https://learn.microsoft.com/en-us/windows/win32/api/psapi/nf-psapi-getprocessmemoryinfo),
[GetMsgProc](https://learn.microsoft.com/en-us/windows/win32/winmsg/getmsgproc),
[SetForegroundWindow](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-setforegroundwindow).
고정 Qt/Slint header에서 signal/notifier API도 확인한다. 최신 문서만으로 고정 pin의 지원을 추정하지 않는다.

P1-12/13/14에 제한된 근거를 추가하며 IDLE의 모든 OS wakeup/GPU/전력/다른 플랫폼이나 G1 완료는 아니다.
다음 작업은 CREATE/LAYOUT/STATE의 native 처리 구간과 renderer/backend 관찰 범위를 보강하는 것이다.

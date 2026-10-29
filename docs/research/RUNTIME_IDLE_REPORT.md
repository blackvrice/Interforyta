# R3 유휴 상태 계측 구현과 미완료 본 실행

기록일 **2026-10-29 · Asia/Seoul**. 수집일은 2026-10-28~29다.
[규약](RUNTIME_IDLE_PROTOCOL.md)과 [고정 과제](../../fixtures/runtime-idle.json)를 먼저 등록했다.
native 계측은 `55edd27`, 상태 준비 보강은 `56ce9a5`, 조기 종료 기록 보강은 `5a1cc73`이다.
**계측 구현과 pilot 검증은 확보했으나 30초×세 회차 본 비교는 미완료다.**
2026-10-29 사용자가 PC 사용을 계속하고 전경이 필요 없는 개발을 먼저 진행하도록 선택해 재측정을 보류했다.
성공한 일부 표본을 합쳐 전체 실험 완료나 framework 순위로 제시하지 않는다.

## 계측 범위

각 host의 unchanged M1 Dashboard(1440×900/dark/body 18/100k 논리 행)를 사용한다.
R1과 같은 실제 버튼 입력으로 C++ Latency 42와 관찰 card 42, bounded rows와 capture를 확인한다.
Qt/Slint의 준비 timer는 idle 시작 전에 정지한다. 측정용 heartbeat/timer는 추가하지 않는다.
ImGui의 기존 Sleep(8)과 RmlUi backend의 기본 continuous loop/power_save=false는 유지한다.
따라서 pacing을 통일한 제품 성능 비교가 아니다.

CPU는 GetProcessTimes의 kernel+user 차이를 경과 시간으로 나눈다. 한 logical CPU=100%와
active logical processors로 나눈 system-capacity 값을 따로 남긴다. accounting 0이 정확한 무작업을
증명하지는 않는다. working set은 경계의 현재 값이며 lifetime peak를 해당 상태의 평균으로 쓰지 않는다.
할당량·누수·GPU 메모리·전력은 측정하지 않았다.

GUI thread-local WH_GETMESSAGE/HC_ACTION/PM_REMOVE hook은 dequeue 수만 증가시키며
CallNextHookEx를 유지한다. GUI counter는 aligned 64-bit atomic과 named mapping으로 게시한다.
parent는 대상 process 밖에서 Win32 자원과 mapping을 읽는다. hook/atomic 관찰 비용과 경계 query의
미세한 비동기성은 남는다. 시스템/DWM/다른 process의 CPU를 합산하지 않는다.

| 지표 | 관찰 범위 | 한계 |
|---|---|---|
| GUI message dequeues | 대상 GUI thread의 제거 메시지 | OS wakeup/전체 process event 수가 아님 |
| Qt GUI awake | QAbstractEventDispatcher awake | 다른 대상은 동등 hook이 없어 null |
| Qt render hook | frameSwapped callback | display/GPU 완료 증명이 아님 |
| Slint render hook | 지원 시 BeforeRendering | 등록 성공과 callback count를 구분; 0을 GPU frame 0으로 해석하지 않음 |
| ImGui render hook | OpenGL backend RenderDrawData 호출 | framework 내부 CPU/GPU frame과 다름 |
| RmlUi render hook | Context Render 호출 | backend present/GPU 완료와 다름 |

OS thread wakeups/GPU/input-to-display/실제 renderer 관찰은 null, VSYNC는 unknown이다.
서로 다른 render hook을 공통 FPS로 합치지 않는다.

## 실제 창 상태와 준비 절차

foreground는 target HWND가 실제 전경, background는 target visible/non-minimized와 소유 anchor 전경,
minimized는 target IsIconic=true와 anchor 전경이다. spawned PID와 GUI thread도 100ms마다 조회한다.
샘플 사이의 짧은 상태 변화까지 입증하지 않으며 anchor가 target 일부를 가릴 수 있다. rect를 기록한다.
다른 앱이나 foreground lock/security 설정, 다른 앱의 input queue는 변경하지 않는다.

첫 anchor에 정상 입력을 받는 setup gate와 준비 상태 안정화(5초 안에서 소유 창 요청 최대 세 번,
1초 연속 상태 일치), 기존 settle을 CPU 구간 밖에서 수행한다. 측정 중 재활성화는 하지 않는다.
상태 이탈, 부족한 시간, source/binary 변경, 잘못된 PID/thread, preflight/capture/정상 종료 누락은 실패다.
native exit 0은 preflight 완료를 뜻할 수 있으므로 30초 관찰 완료와 같다고 보지 않는다.

## 보존한 실행 기록

2026-10-28의 [원시 자료](../../benchmarks/results/runtime-idle/2026-10-28):

- pilot-01: foreground 확보 실패, 12개 window 실패. 자원 값은 상태가 유효한 통계로 쓰지 않았다.
- pilot-02: ctypes MSG 필드 이름 오류로 native 실행 전에 실패. `hWnd`로 수정하고 회귀 검사를 추가했다.
- pilot-03: Qt/Slint 상태 실패, ImGui gate timeout, RmlUi 세 상태 통과. 부분 성공을 본 통계에 합치지 않았다.
- pilot-04: Escape 중단. zero-byte controller receipt와 Qt 세 실패 window를 보존했다.
  최초 수동 메모의 gate 이전이라는 설명은 [추가 감사](../../benchmarks/results/runtime-idle/2026-10-28/pilot-04-interruption-audit.json)에서 정정했다. 빈 파일을 유효 JSON receipt로 취급하지 않는다.
- pilot-05: Qt 세 상태 통과, 나머지 foreground에서 target→anchor 이탈. 준비 상태 안정화를 보강했다.
- [pilot-06](../../benchmarks/results/runtime-idle/2026-10-28/pilot-06/summary.json): **4/4 process, 12/12 window 통과**. 2초 pilot으로 본 통계에서 제외했다.
- [matrix-01](../../benchmarks/results/runtime-idle/2026-10-28/matrix-01/summary.json): **전체 실패**.
  12개 계획 process 중 6개 native process가 시작됐고 나머지 6개는 gate timeout이었다.
  Qt 1회차의 세 window와 Slint 1회차 foreground/background, 총 5개 window만 상태/시간 검증을 통과했다.
  Slint minimized는 중간 상태 이탈, 이후 일부 target은 관찰 중 exit 0으로 종료했다.
  세 회차를 갖춘 framework/state 조합은 **0개**다. 조기 종료의 직접 원인은 확정하지 않았다.

2026-10-29의 [원시 자료](../../benchmarks/results/runtime-idle/2026-10-29):

- 수집기 보강: 중간 종료/관찰 예외의 start와 이미 읽은 poll을 보존하고 가능한 경우 end도 기록한다.
  end 자원을 읽지 못하면 별도 오류를 남긴다. 불완전 window는 실패이고 뒤 상태를 시도하지 않는다.
  이전 matrix의 사라진 중간 poll을 사후 복원한 것으로 주장하지 않는다.
- pilot-07: 제어 창 활성화 오류와 전경 확보 실패를 기록했다. PC 사용을 계속한다는 사용자 선택에 따라
  자체 controller tree를 종료했다. [중단 기록](../../benchmarks/results/runtime-idle/2026-10-29/pilot-07-interruption.json)을 보존하며 완료 pilot으로 취급하지 않는다.
  중단으로 남은 빈 controller JSON도 불완전 파일로 보존하며 유효 receipt로 읽지 않는다.

Windows cross-thread 활성화는 비동기일 수 있으나 pilot 이탈의 직접 원인이라고 단정하지 않는다.
실패 파일은 덮어쓰지 않았고 자동 대체 표본을 추가하지 않았다. 본 비교 CPU/메모리 중앙값 표는 발행하지 않는다.

## 검증과 남은 작업

source `5a1cc73`에서 [전체 CTest 12/12](../../benchmarks/results/runtime-idle/2026-10-29/contracts-01.json),
Python 89개, 기존 UI **304개**가 통과했다. R3 방어 검사는 15개다.
[보관 manifest](../../benchmarks/results/runtime-idle/2026-10-29/correctness-archive.json)는
Settings/Dashboard/Editor/M1의 JSON/PNG 112개와 캡처 72장을 byte hash와 함께 보존한다.
후속 R4 변경의 최신 headless 검증은 [별도 보고서](RUNTIME_COMPONENTS_REPORT.md)에서 구분한다.

native build/dependency/source/binary/protocol 및 기존 장비 inventory hash를 각 receipt에 남긴다.
공식 배포물·font·PPM은 Git에 넣지 않는다. 저장된 절대 경로는 실행 당시 값이다.
성능 실험은 CTest에서 자동 실행하지 않는다.

재개 시 코드 변경을 먼저 commit하고 새 pilot 전체를 통과한 뒤 새 ID의 12-process/36-window 본 실행을
수행한다. 약 20분 동안 전경을 유지하는 desktop 구간이 필요하다. 다른 창 사용 중에는 실행하지 않는다.
기존 실패 run에 표본을 채우지 않는다. 전체 상태/정상 종료·hash/통계 재계산과 representative 화면 검토 후
보고서를 확정한다. OS wakeup/GPU/전력/다른 플랫폼과 G1은 계속 별도 범위다.

```powershell
python tools/runtime_idle.py --build out/settings-contract --qt-prefix .deps/Qt/6.8.3/msvc2022_64 --output benchmarks/results/runtime-idle/my-new-pilot --pilot
python tools/runtime_idle.py --build out/settings-contract --qt-prefix .deps/Qt/6.8.3/msvc2022_64 --output benchmarks/results/runtime-idle/my-new-matrix
```

공식 의미: [CPU 시간](https://learn.microsoft.com/en-us/windows/win32/api/processthreadsapi/nf-processthreadsapi-getprocesstimes),
[process memory](https://learn.microsoft.com/en-us/windows/win32/api/psapi/nf-psapi-getprocessmemoryinfo),
[GetMsgProc](https://learn.microsoft.com/en-us/windows/win32/winmsg/getmsgproc),
[foreground](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-setforegroundwindow),
[비동기 활성화](https://devblogs.microsoft.com/oldnewthing/20161118-00/?p=94745).

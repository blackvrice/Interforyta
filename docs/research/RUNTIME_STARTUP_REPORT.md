# R1 시작→값 갱신 관찰 구간 측정

실행일 **2026-10-28 · Asia/Seoul**. P1-11의 시작 구간과 P1-14의 수집/통계 기반을 구현했다.
네 프레임워크에서 새 process **10회씩, 총 40개 표본**이 통과했다. 계측 점검용 pilot 4개는 별도 보존하고
본 통계에서 제외했다. P1-11~15 전체/G1 또는 최종 아키텍처 선정은 아직 완료하지 않았다.

## 구현과 관찰 기준

[사전 규약](RUNTIME_STARTUP_PROTOCOL.md)과 [fixture](../../fixtures/runtime-startup.json)를 먼저 등록했다.
규약 최초 commit은 `dc3bbe4`, pilot 규칙과 계측 구현을 포함한 실행 source는 `ea50a7d`다.
전체 build와 기존 correctness를 통과시킨 뒤 pilot과 본 실행을 수행했다.

각 host에 `--runtime-startup <새 prefix>`를 추가했다. M1 Dashboard 1440×900/dark/body 18/100k
logical rows에서 자기 process의 visible native window를 확인하고 실제 framework 입력 API로
ready 버튼과 Update latency 버튼을 누른다. 초기 24ms가 C++ 상태/adapter 관찰 카드 모두 42ms로
바뀌고, 네 card·20px gap·4열·bounded list 조건을 만족해야 고유 stdout marker를 flush한다.
marker 이후 capture를 수행하므로 readback/PNG 인코딩은 ready 구간에 넣지 않았다.
정상 exit와 host JSON, capture 크기/색상까지 확인해야 표본을 통과시킨다.

| 지표 | 측정 시작/끝 | 포함 범위 |
|---|---|---|
| parent launch→관찰 marker | Python Popen 호출 직전 → stdout reader thread의 정확한 marker line 수신 | loader, host 초기화, 실제 scripted 입력, event/frame scheduling, adapter 조회, pipe/thread 지연 |
| host main entry→관찰 완료 | C++ main 첫 줄 → model/card 42 확인 직후 | loader 제외; 초기화·입력·adapter 관찰과 scheduling 포함 |
| process wall | process 시작 → 종료와 pipe 수집 완료 | capture/readback/종료도 포함; 별도 raw metadata |

이 값은 **TTFI, first pixel, input-to-display, GPU time 또는 UI CPU frame cost가 아니다**.
native window의 visibility는 확인했으나 OS foreground 상태나 display scanout은 계측하지 않았다.
실제 UI 화면은 marker 뒤의 캡처로 별도 확인했다.

## 결과

회차마다 [Qt,Slint,ImGui,RmlUi]를 round mod 4만큼 좌회전했다. framework별 10/10, 전체 40/40 통과,
실패/제외/대체 표본은 0이다. process warmup 제외 없이 10개 모두 사용했다.
pilot 이후 실행이므로 fresh process를 cold OS/cache/driver start로 부르지 않는다.

단위는 ms이며 아래는 소수 셋째 자리 반올림이다. 행 순서는 등록 순서이며 순위가 아니다.

| 대상 | n | parent P50 | parent min–max | host P50 |
|---|---:|---:|---:|---:|
| Qt Quick | 10 | 1177.485 | 849.346–1544.262 | 1133.630 |
| Slint | 10 | 280.486 | 258.772–421.496 | 239.646 |
| Dear ImGui | 10 | 450.322 | 401.880–517.150 | 416.101 |
| RmlUi | 10 | 361.108 | 287.298–572.106 | 324.328 |

raw observations, mean, 표본 표준편차, min/max와 nearest-rank P50/P95/P99를
[종합 JSON](../../benchmarks/results/runtime-startup/2026-10-28/matrix-01/summary.json)에 보존했다.
10개 표본의 P95/P99는 최대값이므로 tail 분포/신뢰구간을 입증하지 않는다.
[CSV](../../benchmarks/results/runtime-startup/2026-10-28/matrix-01/observations.csv)는 개별 시간,
tick/row 관찰값, receipt 경로와 hash를 제공한다.
[pilot](../../benchmarks/results/runtime-startup/2026-10-28/pilot-01/summary.json)은 본 실행과 분리했다.

각 sample은 source/실행 파일/fixture/protocol/host JSON/capture hash, 실제 command와 exit,
marker 개수와 수신 시각, 원시 stdout/stderr를 담는다. 실행 중 source/binary 변경은 없었고,
대상별 10회에 같은 실행 파일을 사용했다. 44개 캡처의 크기와 공통 배경/surface/accent를 검증했다.
pilot과 본 실행 마지막 회차의 네 대상, 총 8장은 직접 시각 검토해 42ms 표시를 확인했다.

| 대상 | 본 실행 10회차 캡처 | 상태 관찰 tick 수 / 행 수 (10회 범위) |
|---|---|---|
| Qt | [캡처](../../benchmarks/results/runtime-startup/2026-10-28/matrix-01/round-10/qt/qt-ready.png) | 3 / 13 |
| Slint | [캡처](../../benchmarks/results/runtime-startup/2026-10-28/matrix-01/round-10/slint/slint-ready.png) | 3 / 12 |
| ImGui | [캡처](../../benchmarks/results/runtime-startup/2026-10-28/matrix-01/round-10/imgui/imgui-ready.png) | 6 / 10 |
| RmlUi | [캡처](../../benchmarks/results/runtime-startup/2026-10-28/matrix-01/round-10/rmlui/rmlui-ready.png) | 3 / 12 |

## 비교의 한계

같은 endpoint를 확인했지만 내부 비용은 같지 않다. Qt는 QML property/visual tree를 조회하고,
Slint는 generated public model/layout 입력을 읽으며, ImGui는 제출 label과 counters,
RmlUi는 DOM/computed values를 읽는다. 특히 Slint는 private rendered Text를 직접 조회하지 않는다.
adapter 조회 자체의 오버헤드도 시간에 포함되며 별도 보정하지 않았다.
Qt delegate/cache, Slint/RmlUi custom bounded row 입력과 ImGui submitted row 수는 같은 객체 수가 아니다.

Qt/Slint는 16ms timer, ImGui/RmlUi는 기존 frame loop를 사용했다. ImGui 입력 queue의 press/release가
여러 frame에 걸쳐 전달되어 관찰 tick 수가 다르다. 기존 acceptance의 250ms/12-frame 대기는 적용하지 않았다.
QML/Slint component 생성 방식과 hidden 화면 초기화, glyph/cache/backend 생성 비용도 각 host의 일부다.
본문 명목 크기는 18px이지만 native skin/glyph metric/anti-aliasing은 별도 variant다.

VSYNC, 실제 renderer/monitor/driver state와 active foreground 여부는 미관찰/unknown이다.
한 장비의 interactive desktop에서 순차 실행했으며 10-round 회전은 완전한 균형 배치가 아니다.
Qt/Slint와 OpenGL competitor의 backend가 통일되지 않았다. cache flush나 reboot는 하지 않았다.
따라서 위 차이를 일반적인 framework 성능 우열, CPU/GPU 비용 또는 가중 평가 점수로 환산하지 않는다.
각 고정 host의 후속 변경에서 동일한 관찰 workload를 재실행할 기반으로 사용한다.

## 검증과 재현

전체 build 성공, **CTest 10/10**, Python 도구 검사 **64개**, 기존 **UI 검사 304개**를 통과했다.
marker 수집/검증/nearest-rank/실패 제외 방어 검사 10개를 새로 추가했다.
성공 exit만 있는 process, marker 누락/중복, 잘못된 binding/창 크기/행 수,
비유한 시간, 비현실적인 시간 순서, source/binary 변경과 누락 metadata를 거부한다.
실제 subprocess의 marker 수신이 종료보다 먼저 기록되는지도 확인했다.

- [build receipt](../../benchmarks/results/runtime-startup/2026-10-28/build-01.json)
- [CTest receipt](../../benchmarks/results/runtime-startup/2026-10-28/contracts-01.json), [로그](../../benchmarks/results/runtime-startup/2026-10-28/contracts-01.log)
- [Settings](../../benchmarks/results/runtime-startup/2026-10-28/correctness-settings-01/summary.json), [Dashboard](../../benchmarks/results/runtime-startup/2026-10-28/correctness-dashboard-01/summary.json), [Editor](../../benchmarks/results/runtime-startup/2026-10-28/correctness-editor-01/summary.json), [M1](../../benchmarks/results/runtime-startup/2026-10-28/correctness-m1-01/summary.json)

실행 source는 `ea50a7d`이며 build receipt는 commit 직전의 동일 source manifest를 기록한다.
장비는 [기존 inventory](../../benchmarks/results/environments/windows-2026-10-27-hardware.json)를 참조한다.
compiler/configuration은 Windows Release/MSVC 19.44 선언 정보와 build 로그로 연결한다.
문서의 기존 사용자 수정과 새 결과 때문에 dirty 표시가 있어도 source manifest는 별도로 검증했다.
receipt 경로는 실행 당시 절대 경로이며 clone에서는 새 output으로 실행한다.
JSON/CSV/PNG는 바이트를 보존하고 PPM/외부 설치물/시스템 font는 Git에서 제외한다.

고정 dependencies와 Malgun Gothic을 준비한 interactive Windows desktop에서 source를 commit한 뒤 실행한다.

```powershell
cmake --build out/competitors --config Release --parallel 2
ctest --test-dir out/competitors -C Release --output-on-failure
python tools/runtime_startup.py --build out/competitors --qt-prefix .deps/Qt/6.8.3/msvc2022_64 --output benchmarks/results/runtime-startup/my-pilot --pilot
python tools/runtime_startup.py --build out/competitors --qt-prefix .deps/Qt/6.8.3/msvc2022_64 --output benchmarks/results/runtime-startup/my-new-run
```

wrapper는 새 경로만 사용하며, source가 미커밋이면 수집을 거부한다. CTest는 tool correctness를 검증하고
40-process 성능 실험 자체를 자동 실행하지 않는다. 새 run에서 실패한 표본도 보존하고 누락 개수를 보고한다.

다음은 **LIST의 10k/100k 요청→state/layout 관찰 workload**를 먼저 등록하는 일이다.
이후 foreground/background/minimized IDLE 30초×3회의 CPU/wakeup 구간을 구현한다.
CREATE/LAYOUT/STATE/ANIM, GPU/메모리/실제 표시 지연과 다른 플랫폼은 남아 있다.
GraphicsSDK 원본과 기존 사용자 수정은 보존했다.

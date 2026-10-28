# R1 사전 등록 — 새 process에서 갱신된 UI 상태 관찰까지

등록일 2026-10-28 · Asia/Seoul. 기능 기준선 `9770f3e`.
기계 판독 규약은 `fixtures/runtime-startup.json`이다. START workload의 제한된 첫 실행이며
CREATE/LAYOUT/STATE/LIST/ANIM/IDLE 전체 또는 P1-11~15/G1 완료를 뜻하지 않는다.

M1 Dashboard 1440×900/dark/body 18/100k logical rows를 사용한다.
같은 process 소유의 visible native window를 확인하고 loading→ready 실제 버튼 입력,
초기 카드 24ms, Update latency 실제 입력, C++/adapter 관찰 card 42ms를 순서대로 확인한다.
정해진 관찰 endpoint에 도달할 때 고유 stdout line을 flush한다. 이후 capture/readback을 수행한다.
marker만 내고 잘못 종료하거나 screenshot/검사 결과가 없는 process는 표본에서 통과시키지 않는다.

두 구간을 구분한다.

- parent launch→marker 수신: Popen 호출 직전부터 stdout reader thread가 정확한 marker line을 받은 시점.
  loader, 초기화, 입력, native event/frame scheduling과 pipe/thread 전달을 포함한다.
- host main entry→관찰 완료: main 첫 줄부터 C++/adapter card 42와 window/fixture 확인까지.
  loader와 parent pipe 지연은 포함하지 않는다.

이 값은 TTFI/first pixel/input-to-display/GPU 시간이나 UI CPU frame cost가 아니다.
Slint의 card 관찰은 public model 입력이며 private rendered Text 직접 조회가 아니다.
Qt/RmlUi property/element, ImGui 제출 label과 Slint model의 관찰 차이를 기록한다.
표시는 screenshot으로 별도 확인하지만 marker 시점의 display scanout을 입증하지 않는다.

각 framework를 fresh process **10회**, process warmup 제외 없이 측정한다.
본 실행 전 1회씩의 pilot으로 계측 기능을 점검한다. pilot은 별도 경로에 보존하고 통계에서 제외한다.
round마다 [Qt,Slint,ImGui,RmlUi]를 round mod 4만큼 좌회전해 순서를 바꾼다.
10회는 완전한 균형 배치가 아니며 cache flush/cold reboot/driver 초기화는 하지 않는다.
fresh process를 cold start로 부르지 않는다. 모든 attempt/실패/timeout을 보존하고 자동 대체 표본을 추가하지 않는다.
native timeout은 main 기준 15초, parent timeout은 30초다.

Qt/Slint는 관찰 timer 16ms, ImGui/RmlUi는 원래 backend frame loop에서 관찰한다.
기존 acceptance의 250ms 지연/12-frame 대기는 이번 모드에 적용하지 않는다.
초기 driver view가 아직 만들어지지 않았으면 deadline 내 재관찰한다. 0개나 20개 초과 행은 합격시키지 않는다.
서로 다른 event/frame/VSYNC/backend 비용을 포함하므로 내부 비용이 같은 구간으로 해석하지 않는다.
VSYNC/renderer/monitor 등 관찰하지 않은 값은 unknown/null이며 backend 선택 선언과 실제 관찰을 구분한다.

실험 source와 이 규약을 commit하고 전체 build/기존 correctness를 통과한 뒤 실행한다.
source/executable 변경, marker 누락/중복, 비유한/음수 시간, 잘못된 width/font/model/card,
캡처 크기/색상 오류, 실패 exit와 timeout은 무효/실패로 기록한다. pass 개수와 누락 사유를 보고한다.
P50/P95/P99는 nearest-rank, 표본 표준편차·min/max·raw observations를 함께 보존한다.
10개에서는 P95/P99가 최대값이므로 tail 분포를 입증하지 않는다. 순위나 가중 점수로 환산하지 않는다.

이번 산출물은 재사용 가능한 marker 수집/검증·통계 도구와 최초 R1 실행 근거다.
기존 Settings/Dashboard/Editor/M1과 SDK 원본/사용자 수정은 보존한다.
다음은 LIST의 요청→state/layout 관찰 구간, 이어서 foreground/background/minimized IDLE의
30초×3회 CPU/event wakeup을 별도 규약과 계측으로 구현하는 일이다.

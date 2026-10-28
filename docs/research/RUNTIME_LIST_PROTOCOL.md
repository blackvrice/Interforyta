# R2 사전 등록 — 10k/100k 목록 요청→관찰

등록일 2026-10-28 · Asia/Seoul. 기능 기준선 `1de5c66`.
기계 판독 규약은 `fixtures/runtime-list.json`이다. P1-12/14의 제한된 LIST 실험이며 IDLE/GPU/전체 G1은 별도다.

M1 Dashboard 1440×900/dark/body 18, 고정 행 40px와 viewport 400px를 사용한다.
논리 모델 크기를 10,000/100,000으로 각각 초기화하고 항상 bounded 1~20행만 관찰한다.
Qt/ImGui native virtualization과 Slint/RmlUi custom bounded window는 별도 variant로 유지한다.

각 cycle의 다섯 실제 framework pointer 요청:

1. Top/선택 0에서 End 버튼 → scroll offset과 마지막 행의 viewport 내부 bounds를 관찰.
2. 마지막 행 pointer 선택 → selected=count−1을 관찰. 이전 선택은 0이므로 no-op이 아니다.
3. Update selected 버튼 → C++ version 증가 및 `Updated Item {count−1} #{version}`을 관찰.
   모든 cycle에서 version이 달라야 한다. 첫 갱신만 확인한 뒤 남은 요청을 성공시키지 않는다.
4. Top 버튼 → offset 0과 첫 행 0을 관찰.
5. 첫 행 pointer 선택 → selected=0을 관찰. 이전 선택은 마지막 행이므로 no-op이 아니다.

초기 ready/선택 0과 종료 후 최종 갱신 확인/capture는 timing에서 제외한다.
pilot-01의 Qt 100k 준비 timeout 후, 본 측정 전에 setup 진단/실패 캡처와 재시도를 보강했다.
독립 진단 실행은 통과하여 최초 실패의 직접 원인은 확정하지 못했다. 준비 중 실제 ready/첫 행 입력만
100ms 간격으로 재시도하고 횟수를 기록한다. 준비 deadline 15초와 모든 timed predicate/5초 제한은 유지한다.
측정 대상 다섯 요청은 재시도하지 않으며 실패 run/sample을 대체하지 않는다.
warmup **30 cycle**의 원시 값도 남기고 통계에서 제외한다. 이후 **300 cycle**, operation당 300개 표본을 수집한다.
대상/크기마다 fresh process **3회**, 합계 24 process다. pooled sample은 상관된 연속 관찰이며
독립 process 900회로 간주하지 않는다. run별 통계와 pooled 설명 통계를 함께 제공한다.
framework 순서는 round mod 4만큼 좌회전하고 count 순서는 매 round 뒤집는다.
본 실행 전 warmup 2/sample 3/round 1의 pilot 8개를 별도 경로에서 실행하고 통계에서 제외한다.
실패/timeout은 보존하며 자동 대체 sample/run을 만들지 않는다.

각 요청의 두 구간은 steady clock으로 측정한다.

- request dispatch: input API 호출 직전→반환. adapter 조회/queueing/synchronous 처리가 포함된다.
- request→observed: 같은 시작점→다음 callback/frame의 검증된 state/scroll/row 관찰 완료.
  dispatch와 event/frame scheduling, layout/row realization, 관찰 코드의 비용이 함께 포함된다.

Qt/Slint는 16ms timer, ImGui/RmlUi는 기존 frame loop에서 관찰한다.
관찰 이전의 view 조회 비용은 그 시점의 측정에 포함된다. ImGui press/release queue와 backend present 대기는
다른 host의 직접 dispatch와 다르다. 이를 CPU layout 시간, frame/GPU/input-to-display 시간으로 부르지 않는다.
Slint의 bounds/label은 public layout/model 입력이며 private renderer를 직접 읽지 않는다.
native/cache/model input/submitted row 수는 서로 다른 관찰 방식이다. 내부 객체/할당 수로 동일시하지 않는다.

새 mode는 실제 논리 count와 row version을 지원하되 원래 100k baseline/정적 update label은 유지한다.
Scroll offset과 완전히 보이는 마지막 행을 함께 확인하여 cache의 offscreen delegate만으로 완료시키지 않는다.
offset/viewport bounds에는 2px 오차를 허용한다. 요청마다 5초 deadline, 전체 process 180초 제한이다.
명시한 순서/개수/선택/고유 version/row text/기하와 finite 양수 시간, source/binary 고정을 검증한다.
종료 시 top 및 final updated end 캡처를 timing 밖에서 보존하고 크기/색상과 representative 화면을 검토한다.

도구/source/protocol을 commit하고 전체 build/정확성 검증 후 pilot과 본 실행을 수행한다.
P50/P95/P99는 nearest-rank, min/max/mean/표본 표준편차와 raw JSON/CSV를 보존한다.
VSYNC/실제 backend/foreground/driver/cache를 통제한 동등 성능 순위가 아니며 점수로 환산하지 않는다.
다음 단계는 foreground/background/minimized IDLE 30초×3회의 CPU/wakeup 계측이다.

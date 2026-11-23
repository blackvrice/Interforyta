# R2 목록 요청→상태·기하 관찰

[P1-12 후속 ANIM](RUNTIME_ANIMATION_REPORT.md)에서 같은 논리 목록 크기의 연속 스크롤·표식 이동·투명도를 화면 밖에서 검증했다.

실행일 **2026-10-28 · Asia/Seoul**. [사전 규약](RUNTIME_LIST_PROTOCOL.md)과
[기계 판독 과제](../../fixtures/runtime-list.json)를 먼저 등록했다. 기능 기준선은 `1de5c66`,
규약 최초 commit은 `3fd6395`, 초기 계측 구현은 `428dceb`, 준비 진단 보강 후 source는 `99d9b49`다.
P1-12/14의 제한된 LIST 과제이며 IDLE/전체 runtime/G1 또는 최종 아키텍처 선정을 뜻하지 않는다.

## 구현과 공통 과제

네 host에 `--runtime-list <새 prefix> <10000|100000>` 모드를 추가했다.
Qt model rowCount, Slint Flickable/model count, ImGuiListClipper count, RmlUi virtual canvas/range를
실제 논리 크기로 초기화한다. 숫자만 결과 metadata에서 바꾸는 방식은 사용하지 않았다.
명목 100k개는 implicit label/ID를 가진 논리 행이며 100k개 UI 객체나 저장 레코드를 생성한 것은 아니다.

M1 1440×900/dark/body 18, 고정 40px 행과 400px viewport를 사용한다.
Top/선택 0에서 End 버튼 → 마지막 행 pointer 선택 → Update selected 버튼 → Top 버튼 → 첫 행 pointer
선택을 반복한다. 매 cycle은 실제 선택을 0→count−1→0으로 바꾸고 갱신 version을 한 번 증가시킨다.
`Updated Item {count−1} #{version}`의 관찰값이 매번 달라야 한다.
Slint/RmlUi의 bounded window cache도 version을 추적하도록 보강했다.
원래 기본 mode의 100k count와 `Updated Item n` label 형식은 유지했다.

스크롤 완료는 ID만으로 판정하지 않는다. End는 offset≈count×40−400과 마지막 행이 viewport 내부에
완전히 들어온 bounds를 함께 검사한다. Top은 offset≈0과 first=0을 요구한다. 오차는 등록한 2px다.
cache의 화면 밖 마지막 delegate만으로 성공시키거나 선택/갱신이 이미 끝난 이전 상태를 재사용하지 않는다.

각 요청의 input API 직전→반환을 dispatch, 같은 시작점→검증된 state/geometry 조회 완료를 observed로
측정한다. 후자는 dispatch, native event/frame scheduling, row/layout 처리와 adapter 조회 비용을 포함한다.
두 시간을 더하는 지표가 아니다. 각각의 원시 값은 별도로 보존한다.

## 반복과 진단 기록

대상/크기 조합마다 fresh process 3회다. 한 process에서 warmup 30 cycle과 측정 300 cycle을 수행하며
cycle당 다섯 요청을 기록한다. 본 실행 계획은 24 process, 측정 36,000개와 warmup 3,600개다.
따뜻해지는 process 내부의 연속 관찰은 상관되어 있고 독립 process 900회가 아니다.
run별 분포와 pooled 설명 통계를 분리한다. framework 순서를 회전하고 크기 순서는 회차마다 뒤집는다.

첫 [pilot-01](../../benchmarks/results/runtime-list/2026-10-28/pilot-01/summary.json)은 8개 중 7개 통과,
Qt 100k가 준비 단계 15초 deadline에서 실패했다. 0개 timing sample이 기록됐으므로 본 통계에 넣지 않았다.
실패 당시 단계별 view 기록은 충분하지 않아 직접 원인을 확정하지 못했다.
[독립 진단 실행](../../benchmarks/results/runtime-list/2026-10-28/qt-diagnostic-01/process.json)은 통과했다.

이후 실패 시 view snapshot/화면과 setup retry 수를 남기도록 했고, timing 밖의 ready/첫 행 선택 준비
입력만 100ms 간격으로 재시도하도록 보강했다. 준비 deadline 15초, 측정 요청 5초 제한과 완료 predicate는
유지했다. 측정 중인 다섯 요청은 재시도하지 않는다. 준비 실패를 성능 성공 표본으로 대체한 것이 아니다.
변경 전 pilot/diagnostic과 변경 후 pilot/본 실행의 source/결과를 구분해 보존했다.

## 본 실행 결과와 검증

[본 matrix](../../benchmarks/results/runtime-list/2026-10-28/matrix-01/summary.json)의 **24/24 process**가 통과했다.
네 대상×두 크기×세 process round다. 준비 **3,600개**와 측정 **36,000개** 요청 관찰을 분리해 보존했다.
각 run은 고유 version 330까지 도달했고 source/binary 변경이 없었으며 대상별 모든 run에 동일 바이너리를 사용했다.
본 실행의 setup retry는 전부 0회다. 실패/제외/대체 run은 0개다.
보강 후 [pilot-02](../../benchmarks/results/runtime-list/2026-10-28/pilot-02/summary.json)도 8/8 통과했다.

아래는 request→observed ms의 **세 run별 P50의 중앙값**이다. pooled P50과 구분하며 행 순서는 등록 순서다.

| 대상 | 논리 행 | End | 마지막 행 선택 | 갱신 | Top | 첫 행 선택 |
|---|---:|---:|---:|---:|---:|---:|
| qt-quick | 10000 | 15.540 | 15.572 | 15.533 | 15.667 | 15.275 |
| qt-quick | 100000 | 15.542 | 15.546 | 15.536 | 15.668 | 15.323 |
| slint | 10000 | 16.695 | 16.605 | 16.716 | 16.606 | 16.572 |
| slint | 100000 | 16.657 | 16.549 | 16.578 | 16.528 | 16.626 |
| dear-imgui | 10000 | 46.504 | 31.010 | 31.004 | 46.509 | 31.012 |
| dear-imgui | 100000 | 46.511 | 31.014 | 31.006 | 46.512 | 31.015 |
| rmlui | 10000 | 7.032 | 6.850 | 7.034 | 6.929 | 6.869 |
| rmlui | 100000 | 7.034 | 6.862 | 7.027 | 6.924 | 6.858 |

[run 통계 CSV](../../benchmarks/results/runtime-list/2026-10-28/matrix-01/run-statistics.csv)에 각 run의
P50/P95/P99와 dispatch P50을 담았다. 각 evidence에는 run별 min/max/mean/표본 표준편차와
원시 JSON/CSV hash가 있으며 종합 JSON에는 operation당 900개 pooled 설명 통계도 있다.
평균/중앙값의 차이를 framework 순위로 바꾸지 않는다.

관찰 행은 Qt 10~13, Slint 12, ImGui 10, RmlUi 12개였다. 관찰 tick은 Qt/Slint/RmlUi 1회,
ImGui 2~3회로, 특히 observed 값에는 timer/frame/queue 간격이 크게 반영된다.
10k/100k가 비슷한 수치라는 사실만으로 full-model 생성/할당 비용이나 대규모 앱 성능이 같다고 결론내리지 않는다.

본 실행 top/end **48장**의 크기/색상을 검증했다. 마지막 round의 100k top/end 8장과 Qt 10k end 1장,
pilot-02의 대상별 100k end 4장, 총 13장을 시각 검토했다. 최종 end 문구는 각각
`Updated Item 9999 #330` / `Updated Item 99999 #330`, top의 선택은 0이다.

| 대상 | 100k 최종 end | 100k top |
|---|---|---|
| Qt | [end](../../benchmarks/results/runtime-list/2026-10-28/matrix-01/round-03/qt/100000/qt-end.png) | [top](../../benchmarks/results/runtime-list/2026-10-28/matrix-01/round-03/qt/100000/qt-top.png) |
| Slint | [end](../../benchmarks/results/runtime-list/2026-10-28/matrix-01/round-03/slint/100000/slint-end.png) | [top](../../benchmarks/results/runtime-list/2026-10-28/matrix-01/round-03/slint/100000/slint-top.png) |
| ImGui | [end](../../benchmarks/results/runtime-list/2026-10-28/matrix-01/round-03/imgui/100000/imgui-end.png) | [top](../../benchmarks/results/runtime-list/2026-10-28/matrix-01/round-03/imgui/100000/imgui-top.png) |
| RmlUi | [end](../../benchmarks/results/runtime-list/2026-10-28/matrix-01/round-03/rmlui/100000/rmlui-end.png) | [top](../../benchmarks/results/runtime-list/2026-10-28/matrix-01/round-03/rmlui/100000/rmlui-top.png) |

원시 값/통계를 다시 계산해 대조했고 모든 process/source/protocol/data/CSV/image hash를 검증했다.
전체 build 및 **CTest 11/11**, Python **74개**, 기존 UI **304개**가 통과했다.
[R1 시작 모드 회귀](../../benchmarks/results/runtime-list/2026-10-28/startup-regression-01/summary.json) 4개도 통과했다.
이번 R2용 Python 방어 검사 10개와 C++ baseline/version label 회귀를 추가했다.

- [최종 build](../../benchmarks/results/runtime-list/2026-10-28/build-03.json)
- [최종 CTest](../../benchmarks/results/runtime-list/2026-10-28/contracts-02.json), [로그](../../benchmarks/results/runtime-list/2026-10-28/contracts-02.log)
- [Settings](../../benchmarks/results/runtime-list/2026-10-28/correctness-settings-01/summary.json), [Dashboard](../../benchmarks/results/runtime-list/2026-10-28/correctness-dashboard-01/summary.json), [Editor](../../benchmarks/results/runtime-list/2026-10-28/correctness-editor-01/summary.json), [M1](../../benchmarks/results/runtime-list/2026-10-28/correctness-m1-01/summary.json)

## 해석의 범위

Qt native delegate/cache, Slint custom bounded repeater model, ImGui native clipper가 제출한 행,
RmlUi custom bounded DOM은 서로 다른 variant다. 행 관찰 수를 같은 객체 수/할당 수로 해석하지 않는다.
Slint의 label/bounds는 public model/layout 입력이며 private rendered Text 직접 계측이 아니다.
Qt는 scene item/property, RmlUi는 DOM/box/scroll, ImGui는 해당 frame 제출 값으로 관찰한다.

Qt/Slint는 16ms timer, ImGui/RmlUi는 기존 frame loop다. ImGui press/release queue와 backend present 대기,
각 adapter의 view 탐색/검증 오버헤드가 observed 시간에 포함된다.
이는 순수한 layout/CPU frame cost, GPU time 또는 input-to-display가 아니다. VSYNC, 실제 renderer,
foreground 상태와 driver/cache는 통제/관찰하지 않았으므로 unknown/null로 둔다.
일반 desktop에서 시스템/도구 부하를 격리하지 않았다. 첫 Slint 10k run 중 회귀 증거 보관 작업이
겹쳤고 그 run을 삭제/대체하지 않았다. 이를 수치 차이의 확정 원인으로 단정하지 않으며, 부하를 통제한
성능 비교는 후속이다.
end/top jump 과제이며 wheel/fling/연속 animation, 가변 높이/삽입/삭제와 full-model 메모리 비용은 별도다.
backend/observer 비용을 통일하지 않은 결과를 일반 framework 순위나 점수로 변환하지 않는다.

기본 통계는 nearest-rank P50/P95/P99, min/max/mean/표본 표준편차다.
warmup은 JSON/CSV에 유지하되 통계에서 제외하고 실패 run도 보존한다.
timing 뒤 top 및 최종 version의 end 캡처를 별도로 수행한다. capture/JSON/CSV 인코딩은 표본 구간에 넣지 않는다.
캡처는 크기/공통 색상과 representative 화면을 검토하며 전체 pixel equality/OCR 판정은 아니다.

## 재현과 남은 작업

고정 dependency와 시스템 Malgun Gothic을 준비한 interactive Windows desktop의 Release/MSVC 19.44 환경이다.
[기존 장비 inventory](../../benchmarks/results/environments/windows-2026-10-27-hardware.json)를 참조한다.
receipt는 source/binary/fixture/protocol 해시, 실행 시 commit/dirty 상태, actual command와 종료 결과를 남긴다.
raw JSON/CSV/PNG는 바이트를 보존한다. PPM/외부 설치물/font는 Git에 넣지 않는다.
실행 당시 절대 경로를 담으므로 clone에서는 새 output 경로를 사용한다.

```powershell
cmake --build out/competitors --config Release --parallel 2
ctest --test-dir out/competitors -C Release --output-on-failure
python tools/runtime_list.py --build out/competitors --qt-prefix .deps/Qt/6.8.3/msvc2022_64 --output benchmarks/results/runtime-list/my-pilot --pilot
python tools/runtime_list.py --build out/competitors --qt-prefix .deps/Qt/6.8.3/msvc2022_64 --output benchmarks/results/runtime-list/my-new-run
```

수집 전 source를 commit해야 하고 기존 output을 덮어쓰지 않는다. CTest에는 tool 검증을 등록했으며
24-process 성능 실험은 자동 실행하지 않는다. 이전 R1 전체 통계를 현재 바이너리의 값으로 재사용하지 않는다.
다음은 foreground/background/minimized **IDLE 30초×3회 CPU/wakeup** 계측이다.
CREATE/LAYOUT/ANIM, GPU/메모리/실제 표시 지연, OS IME/접근성과 다른 플랫폼은 계속 남는다.
GraphicsSDK 원본과 기존 사용자 수정은 보존한다.

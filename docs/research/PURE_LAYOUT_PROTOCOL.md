# P2-12 순수 layout·전체/증분 대안 규약

등록일: **2026-11-18 · Asia/Seoul**. 상태: **등록 범위 검증·반복 pilot 완료**. [실제 결과](PURE_LAYOUT_REPORT.md).
중첩 state6경로의 전체 회귀 후 [기계 입력](../../fixtures/pure-layout.json)과 독립 reference/native 대안을 고정했다.
기존 후보의 `prepare`에는 composition/state/schema/paint가 섞여 있다. 이 실험은 그것을
순수 layout 시간으로 바꾸지 않고, 별도 headless layout 연구 대상에서 measure/place를 분리한다.

## 범위와 두 실행 대안

정수 논리 픽셀의 Column/Row/Grid와 leaf의 고정 font-unit intrinsic width·줄바꿈 높이를 사용한다.
padding/gap·균등 slot 분배·남는 픽셀의 앞 순서 배분·min/max를 명시한다. 보이지 않는 branch는
배치에서 제외한다. 실제 글꼴 shaping, CSS/Flex 전체 규격, clipping/scroll/GPU는 포함하지 않는다.
동일 source tree와 event에서 모든 visible box의 stable ID·순서·bounds가 독립 Python reference와
정확히 일치해야 한다. shared recording은 관찰 DTO이며 candidate UI 엔진에 layout을 넣지 않는다.

| 대안 | 구현 | 검증할 비용/위험 |
|---|---|---|
| 전체 재계산 | 매 layout 요청에 모든 참여 subtree를 새로 measure하고 전체 box를 place | 단순성·항상 전체 measure·메모리 보존 없음 |
| immutable subtree cache | 수정 path만 새 node version을 만들고 node version/가용 width/metric 조건으로 measurement를 재사용 | 정확한 resize/내용/style/구조 무효화·cache lookup/prune·retained measurement 비용 |

place는 두 대안 모두 전체 box를 출력한다. cache hit가 있다고 전체 layout/Frame이 O(1)이라고
표시하지 않는다. immutable source staging·cache prune·measure·place의 구간을 나누고 cache가
필요한 추가 자료구조와 실패 rollback/수명을 검사한다. cache의 숫자상 entry 수를 heap bytes로
표시하지 않는다. 관측 계수와 시간 target을 별도 컴파일한다.

## 입력·실행 계획

목록 규모8/32/128, root viewport/반응형 column 수·동일 nested card/leaf 구성을 사용한다.
초기·같은 입력 반복·한 leaf 내용 변경·branch hide/show·순서 변경·narrow resize·narrow 반복·
gap/padding 변경·넓은 폭 복귀·잘못된 수정 거부·새 card 추가/제거·owner/cache 종료의14event를 고정한다.
구체 좌표/높이·행/열 수와 기대 결과를 기계 입력/독립 oracle에서 재현 가능하게 남긴다.

정확성/계수는 별도 프로세스에서 전체 event의 원본 tree와 전체 box를 기록한다. 시간 실행은
계수 없는 바이너리에서 warmup 후 동일 작업을 반복하며 source staging/measure/place를 나눈다.
전체/증분·규모·회차의 순서를 사전 고정해 교차 실행한다. 반복3회 이상의 새 프로세스와 원시
sample을 남기고 median/IQR·최소/최대·실패를 같은 정의로 집계한다. source/binary/protocol/생성
입력·명령/exit code와 실제 경로를 process receipt로 연결한다. 출력 덮어쓰기를 허용하지 않는다.

사용자가 다른 PC 작업을 할 수 있으므로 scheduler/cache·전력/온도·동시 작업의 완전 통제는
성립하지 않는다. 실행기 자체의 affinity와 순서는 가능한 범위에서 기록하고, 이 조건의 관찰 비용과
회차 간 분산을 보고한다. 통계적 우열·제품 workload의 보편적 성능이나 GPU 결과를 주장하지 않는다.
전체 회귀와 반복 pilot·원시/통계 감사가 완료되기 전 정식 측정 완료로 처리하지 않는다.

## 결정적 배치와 등록된 행동

root는 Grid(padding12/gap10), 각 card는 Column(padding8/gap6)이다. card는 title leaf와
Row(gap5)의 value/button 두 leaf를 가진다. 총5N+1개 node이며 leaf padding4·glyph unit8·line height18이다.
leaf text는 `Card i 한글`, `Value i`, `Open`이고 button은 wrap=false다. 최소 폭20/최대4096을 쓴다.
effective width는 입력 slot 폭을 min/max로 clamp한 값이다. inner width는 max(1,width−2padding),
wrap leaf의 line 수는 max(1,ceil(Unicode scalar 수×8/inner width)), 높이는2padding+line 수×18이다.
이 glyph unit은 실제 font 측정이 아니다. min width가 slot보다 크면 overflow를 허용하며 clip하지 않는다.

Column은1열, Row는 visible child 수의 열, Grid는 effective width600 이상3열/미만1열이다.
공간 max(columns,inner−gap×(columns−1))를 정수 나누고 나머지1px을 앞 열부터 배분한다.
각 행 높이는 child 최대 높이, 다음 행 y는 그 높이+gap이다. 빈 container 높이는2padding이다.
place는 source의 visible 순서와 측정한 relative offset을 사용해 모든 box를 absolute 좌표로 복사한다.

| 순서 | event | 행동 |
|---:|---|---|
| 0 / 1 | initial / idle | 폭900·초기 / 같은 입력 재요청 |
| 2 | change_title | 마지막 title을 기계 입력의 긴 UTF-8 문자열로 변경 |
| 3 / 4 | hide / show | item-2 subtree 배치 제외 / 복귀 |
| 5 | reverse | root card 순서 반전·identity 유지 |
| 6 / 7 | narrow / narrow_idle | 폭400·1열 / 같은 narrow 입력 |
| 8 | change_gap | root gap14 |
| 9 | change_padding | item-0 padding12 |
| 10 | wide | 폭900 복귀 |
| 11 | reject_gap | gap−1의 staged 변경을 거부하고 source/version/cache 유효성 보존 |
| 12 / 13 | append / erase | item-added와 그4child 추가 / 제거 |

## 측정·검사 분리

`gui_pure_layout_{full,cached}_{counts,timing}` 네 target을 별도 컴파일한다. counts target은
`--check` 외 pilot 실행을 거부한다. timing에는 요청/measure/hit/prune/place 계수를 넣지 않는다.
한 cycle은 새 immutable tree/cache로 시작해14event를 실행한 뒤 종료한다. 각 sample은 immutable
source 변경+검증, cache prune, measure, 전체 place를 따로 기록한다. construct/teardown도 원시
cycle에 보관한다. JSON/fingerprint·witness·검증·weak-source 확인은 구간 밖이며 cache에 영향을 줄 수 있다.

12process gate(두 대안×세 크기×counts/timing control)는168개 전체 tree/box witness를 대조한다.
동일 source/binary의 gate가 없으면 pilot은 시작하지 않는다. 이후 timing 전용18process(2×3×3),
각 warmup3/sample10 cycle을 순차 실행한다. 첫 cycle의14개 전체 witness와 매 cycle의 box 수/FNV-1a64를
검사한다. 전체234cycle/3,276event 중 warmup54cycle/756event를 빼고180cycle/2,520event를 집계한다.
process별 중앙값을 먼저 구하고 독립 process3개의 중앙값/min/max/IQR을 계산해 process에 같은 가중치를 준다.
같은 구간/같은 조건만 비교하며 여러 event나 크기를 한 표본 군으로 합치지 않는다.

실행기 자신만 Windows의 현재 허용 mask 중 가장 낮은 CPU 하나에 고정하고 전/후 mask를 기록한다.
OS/사용자 전체 affinity는 변경하지 않는다. source 종료와 cache clear 뒤 weak root 만료와 최종 entry0을
확인한다. unit에서는 cache를 유지한 채 모든 subtree source의 weak 만료도 확인한다. weak control block
해제와 측정 결과/witness 저장 비용은 teardown 측정 밖이다. source staging의 전체 검증·cache prune와
place의 전체 탐색 비용은 그대로 남으며 계수 감소가 항상 총 시간 개선을 뜻하지 않는다.

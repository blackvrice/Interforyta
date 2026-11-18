# P2-12 순수 layout·전체/캐시 대안 비교 결과

> 후속 완료: [P2-12 종합 비교·최종 감사](P2_12_COMPARISON_REPORT.md)를 완료했다. 아래 다음 단계 설명은 이 실험 당시 상태다.

실행일: **2026-11-18 · Asia/Seoul**. 소스: `b61f52d`.
독립 Python reference에 **두 대안×세 크기×계수/비계측 control=12process·168개 전체 tree/box witness**가
일치했다. 동일 binary/source의 gate 후 **비계측18process·234cycle·252개 전체 witness**를 순차 실행했다.
warmup54cycle을 제외한 **180cycle·2,520event sample**, process별 중앙값252개와 조건별3회 통계를 보존했다.
전체 **CTest123개·Python418개**가 통과했다.
[사전 규약](PURE_LAYOUT_PROTOCOL.md) · [기계 입력](../../fixtures/pure-layout.json) ·
[출처 감사](../../benchmarks/results/authoring-prototypes/2026-11-18/pure-layout-audit-01.json)

## 실제 구현과 구간

[별도 layout 연구 코드](../../prototypes/pure-layout/layout.hpp)는 immutable Column/Row/Grid와
font-unit leaf의 wrap·정수 min/max·padding/gap·균등 slot/remainder를 구현한다. 기존 Builder/DSL/Hybrid
엔진에 이 layout을 공유하지 않는다. 전체/캐시 대안은 같은 bounded 배치 규칙의 cache 적용 전/후이며,
두 개의 독립 UI 작성 후보라고 세지 않는다. 기대 좌표는 별도의 Python 재귀 reference가 계산한다.

cached target만 immutable node ID/version·available width 및 실제 weak source identity로 measurement를
재사용한다. 수정 path/ancestor는 새 node version을 만들고 나머지 subtree는 같은 source를 공유한다.
측정 결과는 source를 소유하지 않는다. resize/내용/숨김/순서/gap/padding·삽입/삭제를 모두 검증했다.
모든 event의 원본 tree/version·모든 visible box ID/순서/좌표가 oracle과 일치한다.

구간은 source staging+전체 검증, cache prune, measure, 전체 place로 나뉜다. `layout_ms`는 각 sample의
prune+measure+place를 먼저 합산한다. source staging·원본 생성/종료는 별도 값이다. JSON/FNV-1a64·
witness 보존/검사와 weak lifetime 확인은 구간 밖이다. source/cache 종료 뒤 root weak 만료와 cache entry0을
매 cycle 확인했다. native unit은 cache를 유지한 상태에서도 모든 subtree source가 만료됨을 추가 검사했다.
weak control block/witness 해제는 teardown 측정 밖이다. heap bytes는 측정하지 않았다.

## 실제 재계산 계수 — 128card

128card는 총641개 node다. 아래 계수는 별도 counts 바이너리의 실제 관찰값이며 독립 expected counter
model과 전체 box를 함께 대조했다. full과 cached 모두 같은 수의 box를 place했다.

| event | full measure | cached measure | cached hit | cached prune | 전체 place |
|---|---:|---:|---:|---:|---:|
| initial | 641 | 641 | 0 | 0 | 641 |
| idle | 641 | 0 | 1 | 0 | 641 |
| change_title | 641 | 3 | 128 | 3 | 641 |
| hide | 636 | 337 | 127 | 2 | 636 |
| narrow | 641 | 641 | 0 | 0 | 641 |
| change_gap | 641 | 1 | 128 | 2 | 641 |
| change_padding | 641 | 6 | 127 | 4 | 641 |
| append | 646 | 6 | 128 | 2 | 646 |
| erase | 641 | 1 | 128 | 6 | 641 |

idle의 measure0은 전체 layout이 상수 시간이라는 뜻이 아니다. cache prune와 전체 place, source 검증은
남는다. 한 leaf의 변경은 해당 path만 새로 measure했지만 narrow resize는 가용 width를 바꿔 대부분
또는 전체 subtree 재계산이 필요하다. cache entry 수와 요청/해제 count를 heap bytes로 해석하지 않는다.
hide는 visible slot의 순서를 바꾸어 남는1px의 배분도 달라졌다. 이 사례에서 숨긴 branch 이외의
여러 subtree 폭도 바뀌어 cached measure가337회였다. 변경 subtree 하나만으로 무효화 범위를 정할 수 없다.

## 비계측 구간 관찰 — 128card

단위는 **ms**. 각 process의 warmup3을 빼고 sample10 중앙값을 먼저 구한 후 독립 process3개의 중앙값을
아래에 표시했다. IQR/min/max·회차별 값과 모든 event/크기8/32/128은 원시 자료에 있다.

| event | 대안 | staging | prune | measure | place | layout 합 |
|---|---|---:|---:|---:|---:|---:|
| initial | full | 0.087150 | 0.000000 | 0.057050 | 0.052350 | 0.108250 |
| initial | cached | 0.092250 | 0.000000 | 0.199550 | 0.053650 | 0.254500 |
| idle | full | 0.094500 | 0.000000 | 0.057350 | 0.048550 | 0.108100 |
| idle | cached | 0.092450 | 0.003400 | 0.000200 | 0.041600 | 0.045050 |
| change_title | full | 0.105700 | 0.000000 | 0.054800 | 0.051550 | 0.109100 |
| change_title | cached | 0.099000 | 0.004200 | 0.021400 | 0.041750 | 0.066950 |
| narrow | full | 0.095700 | 0.000000 | 0.057650 | 0.042950 | 0.101000 |
| narrow | cached | 0.095500 | 0.004600 | 0.213450 | 0.038000 | 0.257650 |
| change_gap | full | 0.092500 | 0.000000 | 0.055600 | 0.041650 | 0.100000 |
| change_gap | cached | 0.095600 | 0.009200 | 0.020100 | 0.031750 | 0.061200 |
| change_padding | full | 0.102950 | 0.000000 | 0.055750 | 0.041450 | 0.100350 |
| change_padding | cached | 0.101450 | 0.008850 | 0.021250 | 0.031800 | 0.062200 |
| wide | full | 0.096300 | 0.000000 | 0.057500 | 0.044500 | 0.104400 |
| wide | cached | 0.093600 | 0.007500 | 0.235200 | 0.040500 | 0.281500 |

cache는 일부 재계산을 줄이는 대신 lookup/map/measurement 보존과 prune를 추가한다. 초기 측정·전역 폭
변경·idle/부분 변경의 비용은 달라질 수 있다. 계수 감소만으로 총 시간 개선을 결론 내리지 않는다.
place는 source child 검색과 전체 box 복사를 수행한다. 결과는 이 bounded 구현/조건의 관찰이며,
일반 UI·제품 layout·CSS/Flex 적합성·실제 글꼴/GPU 성능이나 아키텍처 순위가 아니다.

## 출처·재현·통제 범위

Windows x64·MSVC19.44.35228.0·Release·parallel2, SDK/경쟁 framework OFF. 전체 CTest를 끝낸 후
timing18process를 다른 assistant build/benchmark와 겹치지 않고 순차 실행했다. 첫/셋째 회차의
size/mode 순서를 둘째 회차에 뒤집었다. 각 native process만 현재 허용 mask 중 가장 낮은 CPU 하나에
고정했고 이전/실제 mask를 기록했다. 사용자/OS affinity는 바꾸지 않았다.

다른 PC 작업·OS cache·scheduler·전력/온도는 완전히 통제하지 않았다. 작은 구간의 clock/분산·검사
활동의 cache 영향이 남는다. process wall time이나 계수 바이너리 시간은 layout 통계로 쓰지 않았다.
counts/timing 네 Release target의 실제 preprocessor 정의를 검사해 계측 분리를 확인했다.

[Release 정의](../../benchmarks/results/authoring-prototypes/2026-11-18/pure-layout-build-definitions-01.json) ·
[구성](../../benchmarks/results/authoring-prototypes/2026-11-18/pure-layout-configure-01.json) ·
[빌드](../../benchmarks/results/authoring-prototypes/2026-11-18/pure-layout-build-01.json) ·
[전체 회귀](../../benchmarks/results/authoring-prototypes/2026-11-18/pure-layout-contracts-01.json) ·
[정확성 gate](../../benchmarks/results/authoring-prototypes/2026-11-18/pure-layout-gate-01/summary.json) ·
[pilot 전체 통계](../../benchmarks/results/authoring-prototypes/2026-11-18/pure-layout-pilot-01/summary.json) ·
[event sample CSV](../../benchmarks/results/authoring-prototypes/2026-11-18/pure-layout-pilot-01/samples.csv) ·
[process 중앙값 CSV](../../benchmarks/results/authoring-prototypes/2026-11-18/pure-layout-pilot-01/process-medians.csv) ·
[실행/보관 연결](../../benchmarks/results/authoring-prototypes/2026-11-18/pure-layout-execution-01.json) ·
[소스 경계 검토](../../benchmarks/results/authoring-prototypes/2026-11-18/pure-layout-source-review-01.json)

gate는 CTest 결과를 bytes 그대로 보관했으며 재실행하지 않았다. pilot 전에 그 gate의 source/binary/
명령·profile/검증 hash를 모두 다시 확인했다. 계수/shape·copy/shared 오표기·틀린 tree/좌표/타입·변조
fingerprint·NaN/음수 timing·잘못된 affinity·수명/출력 덮어쓰기를 거부하는14개 Python 검사도 통과했다.
모든 CSV/통계를 raw profile에서 재계산하고 archive bytes·source manifest와 실제 exe SHA를 연결했다.

## 다음 자동 진행

등록한 순수 layout·대안 비교를 완료했다. 다음은 [C2 같은 변경·진단 통제 trial](CONTROLLED_CHANGE_PROTOCOL.md)이다.
원인과 patch를 아는 자동 실행의 build/검증 경과·진단 stage·수정량을 비교하며, 사람군/blind TTD나
인간 생산성으로 바꾸지 않는다. 이 trial과 종합 비교/감사가 남아 **P2-12는 계속 진행중**이다.
[완료까지 자동 진행](P2_12_COMPLETION_PLAN.md) · [상세 상태](../ROADMAP_STATUS.md#p2-12)

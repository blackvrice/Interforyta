# P2-12 전체/공유 모델 counter-free 비용 비교 결과

실행일: **2026-11-17 · Asia/Seoul**. 구현 소스: `b28609d`.
같은 whole/shared 모델에서 복사 관찰자와 과거 root history를 제외하고 실제 구간 비용을 측정했다.
전체 **CTest91개·Python308개**가 통과했다. 본 pilot은 **새 process36개·468 cycle·2,340 frame**이며
warmup 제외 **360 cycle·1,800 frame**을 집계했다. 별도 check12 process·120 frame과 구조 회귀12 process·
252 trace frame을 보존했다. 구조 회귀의 별도 teardown probe12 frame·style ownership unit2개는 위 trace에 더하지 않았다.
[규약·명령](HYBRID_ROW_COST_PROTOCOL.md) · [기계 규약](../../fixtures/hybrid-row-cost.json) ·
[출처 감사](../../benchmarks/results/authoring-prototypes/2026-11-17/hybrid-cost-audit-01.json)

## 측정 경로와 동등성

[전용 host](../../prototypes/common/row_cost_main.cpp)는 copy/scope counter flag가 있으면 컴파일을
거부한다. 두 cost target의 generated Release 정의에서도 해당 flag가 없음을 확인했다.
이전 identity/history/rollback host와 root_snapshot/model 조회 사본을 만들지 않는다. 첫 cycle의
witness는 JSON 문자열만 보존한다. 모델 내부 staging/root 공유와 참조 연산은 실제 business 비용이다.

value는 초기→마지막 ID 실제 callback→updated→idle이며 마지막 N개 row를 종료한다.
structure는 초기→added 삽입→reverse→added 삭제→clear→item-0 값2로 재삽입→idle이고 마지막1개 row를
종료한다. 크기는8/32/128이며 모든 화면 밖 row도 생성한다. 모든 cycle의 UTF-8 wire bytes/FNV-1a64·row 수,
실제 native frame/style 실행과 종료 뒤 handle 거부를 검사했다. process 첫 cycle의180개 전체 witness가
oracle과 일치했다. GPU/pixel/가상화·실제 입력 성능을 의미하지 않는다.

style 준비와 모델 생성을 나누기 위해 새 List overload로 준비된 style의 소유권을 이동한다. 일반
생성자 경로는 유지한다. native unit 두 정책에서 준비 style의 이동·마지막 owner 뒤 해제·null 거부를
확인했다. style은 cycle마다 새 파일 읽기/parse/preflight이며 OS cold cache를 강제하지 않았다.
[소유권 whole unit](../../benchmarks/results/authoring-prototypes/2026-11-17/hybrid-cost-style-ownership-whole-01.json) ·
[소유권 shared unit](../../benchmarks/results/authoring-prototypes/2026-11-17/hybrid-cost-style-ownership-shared-01.json)

## 관찰한 값 변경 비용

아래 단위는 **ms**다. process마다 warmup3을 빼고 sample10개의 중앙값을 구한 뒤 process 중앙값3개의
중앙값을 표시했다. prepare+record는 sample에서 먼저 합산했다. 같은 구간의 로컬 예비 측정값이며
아키텍처/프레임워크의 일반 순위나 최종 정책 선정은 아니다.

| row 수 | 방식 | 모델 생성 | 값 갱신 | 갱신 prepare+record | owner 종료 |
|---:|---|---:|---:|---:|---:|
| 8 | whole | 0.00310 | 0.00175 | 0.02180 | 0.00400 |
| 8 | shared | 0.00360 | 0.00215 | 0.02470 | 0.00605 |
| 32 | whole | 0.00980 | 0.00520 | 0.10655 | 0.01040 |
| 32 | shared | 0.01430 | 0.00630 | 0.11035 | 0.01285 |
| 128 | whole | 0.04080 | 0.02745 | 0.45410 | 0.04980 |
| 128 | shared | 0.03840 | 0.02600 | 0.45510 | 0.05690 |

8/32개에서 shared의 값 갱신은 whole보다 높게 나왔고128개에서는0.02600 대0.02745ms로 조금 낮았다.
128개 값 갱신의 process 중앙값 min/max는 whole0.02695~0.04270, shared0.02545~0.02610ms였다.
128개 frame 산출은 whole0.45410/shared0.45510ms로 가까웠다. value의 owner 종료는 세 크기 모두
shared가 높았다. 행 copy N→1이 전체 경로의 일관된 속도 개선을 뜻하지 않았다는 관찰이다.

## 관찰한 구조 갱신 비용

| row 수 | 방식 | 삽입 | reverse | 삭제 | clear | 재삽입 |
|---:|---|---:|---:|---:|---:|---:|
| 8 | whole | 0.00175 | 0.00145 | 0.00130 | 0.00045 | 0.00040 |
| 8 | shared | 0.00195 | 0.00130 | 0.00130 | 0.00055 | 0.00045 |
| 32 | whole | 0.00755 | 0.00625 | 0.00575 | 0.00090 | 0.00060 |
| 32 | shared | 0.00520 | 0.00545 | 0.00480 | 0.00135 | 0.00060 |
| 128 | whole | 0.03360 | 0.03080 | 0.02810 | 0.00660 | 0.00175 |
| 128 | shared | 0.02345 | 0.02680 | 0.02585 | 0.00485 | 0.00125 |

128개 삽입은 whole0.03360/shared0.02345ms였다. shared는 유지 행을 복사하지 않지만 포인터 목록/
참조 카운트·전체 검증과 초기 행별 객체 구성/해제가 남는다. 이 구현 차이가 비용에 관여할 수 있다는
해석은 추론이며, 각 원인의 비중은 이번 혼합 구간으로 분해하지 않았다.

128개의 recorded_work_ms 중앙값은 value whole5.13770/shared5.35255, structure whole7.07405/shared7.01355ms였다.
이는 기록한 구간의 합이며 전체 cycle wall time이 아니다. 같은 style 입력의 그룹별 style_ms 중앙값도
0.25735~0.66180ms로 달랐다. allocator/cache·scheduler·다른 PC 작업을 분리 통제하지 않은 상태이므로
차이를 storage 정책만의 원인으로 확정하거나 과거 binary의 timing과 합치지 않는다.
[모든 sample CSV](../../benchmarks/results/authoring-prototypes/2026-11-17/hybrid-cost-pilot-01/samples.csv) ·
[process 중앙값 CSV](../../benchmarks/results/authoring-prototypes/2026-11-17/hybrid-cost-pilot-01/process-medians.csv) ·
[모든 구간·회차 통계](../../benchmarks/results/authoring-prototypes/2026-11-17/hybrid-cost-pilot-01/summary.json)

## 구간·해제·미계측 경계

| 구간/필드 | 실제 의미 |
|---|---|
| style_ms / model_ms | 새 외부 style 준비 / 입력·모델·View 구성과 검증. 스타일 소유권은 List로 이동 |
| mutate_ms | 실제 callback 조회/입력 또는 구조 event 생성·staging·검사·게시·이전 모델 해제 |
| prepare / record | 전체 composition/검증·node/paint·handler/snapshot 설치 / caller Frame 복사 |
| serialize / release | Frame JSON 생성 / caller Frame과 wire 해제. fingerprint/witness 검사는 시간 밖 |
| teardown / handle_release | owner/model/frame/style 종료 / 종료 확인용 weak handle·마지막 control block 해제 |
| construct / recorded_work | sample별 style+model / 기록한 모든 구간의 합. clock/map·hash·profile/file I/O는 제외 |
| layout / allocation / retained_root_cost | 모두 null. 순수 layout·할당/peak memory·보존 root 비용은 별도 미계측 |

structure의 clear는 기존 N개 모델 해제를 포함하고, 최종 owner 종료는1개 row다. value의 N개 종료와
동일 크기로 비교하지 않는다. owner의 이전 prepared snapshot/handler 해제는 다음 prepare 안에 포함된다.
종료 검사용 weak handle은 모델을 보유하지 않지만 control block이 남으므로 별도 해제 구간도 기록했다.
검사를 시간 밖에 두어도 cache 등에 영향을 줄 수 있다. 보존 root·긴 문자열/큰 record·다른 갱신 빈도와
heap/peak memory는 이 실행에서 검증하지 않았다. 기본 모델/제품 API는 승격하지 않았다.

## 재현·회귀와 다음 작업

세 회차의 size/scenario/policy 쌍을 순차 실행하고 짝수 회차에 순서를 뒤집었다. 전체 build/CTest와
별도 정확성/구조 회귀를 마친 뒤 pilot을 실행했으며 동시에 다른 benchmark를 실행하지 않았다.
실제 MSVC19.44.35228.0·Windows·Release·parallel2, SDK/경쟁 framework OFF이며 전경 창을 쓰지 않았다.
source/명령·size/scenario·exe/프로필/receipt SHA-256을 연결하고 모든 통계/CSV를 재계산했다.
기존 구조 회귀도 whole Row copy1,884/shared9·fresh 각180·rollback/stale 각48회를 유지했다.
[빌드 분리](../../benchmarks/results/authoring-prototypes/2026-11-17/hybrid-cost-build-separation-01.json) ·
[별도 check](../../benchmarks/results/authoring-prototypes/2026-11-17/hybrid-cost-check-01/summary.json) ·
[구조 회귀](../../benchmarks/results/authoring-prototypes/2026-11-17/hybrid-cost-structure-regression-01/summary.json) ·
[전체 회귀](../../benchmarks/results/authoring-prototypes/2026-11-17/hybrid-cost-contracts-01.json) ·
[구성](../../benchmarks/results/authoring-prototypes/2026-11-17/hybrid-cost-configure-01.json) ·
[빌드](../../benchmarks/results/authoring-prototypes/2026-11-17/hybrid-cost-build-01.json)

[상세 로드맵](../ROADMAP_STATUS.md#p2-12)에 이번 counter-free 비용 pilot을 **완료**로 표시했다.
다음은 **공유 모델 보존 root 비용 규약·pilot — 착수대기**다. 현재 제외한 history 보존 수준과 생성/
캡처/갱신/해제 경계를 고정해 같은 데이터·수명/출력 조건으로 비교한다. 실제 메모리 계측·일반 중첩
수명·State/Layout/Rendering 대안과 통제 작성성/진단이 남아 P2-12/G2/제품 Core는 계속 미완료다.

# P2-12 후보 정확성·비용·변경 종합 비교 — 완료

완료일: **2026-11-18 · Asia/Seoul**. 최종 실행 소스 `f8471ab`.
**등록한 headless 연구 비교의 P2-12를 완료**했다. 세 독립 작성 후보 Builder·DSL·Hybrid에서 같은
기능/상태/수명·변경 요구를 검증하고 실행 대안·비용/메모리·순수 layout·C2 수정/진단을 비교했다.
최신 **CTest124개·Python430개**가 통과했다. source별 감사10개에 기재된 **2,418개 파일 hash 항목**을
재검사하고 최신 후보/연구 source bytes와 실제 실행·독립 검증·통계를 연결했다.
[기계 완료 감사](../../benchmarks/results/authoring-prototypes/2026-11-18/p2-12-completion-audit-01.json) ·
[완료한 실행 계획](P2_12_COMPLETION_PLAN.md) · [로드맵](../ROADMAP.md)

## 완료 기준과 확보한 근거

| 비교 축 | 실제 확보 결과 | 근거와 한계 |
|---|---|---|
| 독립 작성 후보 | Builder 자체 retained State/View, DSL parser/checker/AST/AOT, Hybrid typed Model/View·외부 style | domain/DTO/writer·oracle 외 state/reconcile/binding/layout 엔진을 공유하지 않음 |
| 같은 기능/변경 | 기준17·C1 18·동적14·local21단계, 세 후보 실제 model/callback·전체 node/paint 검증 | bounded mock/recording. 실제 OS 입력/GPU는 이 과제 밖 |
| 중첩 state/lifecycle | 6경로×40checkpoint/76action·76Frame=456Frame, 각 logical47/47/live0·owner3 해제·과거 Frame 불변 | explicit native-host private state. 일반 자동 state/effect/async API 미선정 |
| 생성/갱신/기록 비용 | 네 경로8/32/128·36process 규모 pilot, 구간별 원시/통계/CSV | prepare를 순수 layout으로 비교하지 않음. 과거 source의 독립 실행군 |
| state/evaluation 대안 | DSL copy/shared, input preflight, whole/shared immutable row·구조/보존 history 대안 | copy 감소가 전체 시간/메모리 우열을 자동 뜻하지 않음 |
| 모델 메모리 | 72조건×3회216process의 요청 bytes/event/profile·최종0수지 | C++ requested bytes. process RSS/allocator overhead/전체 UI heap footprint가 아님 |
| 순수 layout 대안 | 전체/cached·12process tree/box/counter gate와 비계측18process·2,520 sample event | 별도 bounded Column/Row/Grid/font-unit 모델. 기존 후보 prepare와 합치지 않음 |
| 같은 변경/진단/build | C2 새12snapshot/60build·48recording/864Frame·예상 compile9/startup3거부·복구/원본 복귀 | source 수정량/빌드/자동 cycle/거부 위치 비교. 사람군 TTM/blind TTD는 null |
| source/통계 감사 | 최신124/430 회귀, 열 개 source별 감사의 hash·선택 source bytes·C2 전체 의미/CSV 재검사 | 서로 다른 버전/과제의 표본을 합산해 n을 늘리지 않음 |

AST/AOT와 copy/shared는 한 DSL 작성 후보의 실행 대안이다. 여섯 경로를 여섯 독립 작성 후보로 세지
않는다. 같은 node/paint 출력을 냈다는 이유만으로 내부 engine/state/layout이 같은 것도 아니다.
[중첩6경로의 구현 경계와 실행](NESTED_STATE_COMPARISON_REPORT.md)

## 실제 engine/state 대안에서 확인한 차이

Builder는 dirty description의 retained View를 갱신한다. 중첩 과제에서 prepare98회 중 rebuild43회였다.
DSL/Hybrid는 prepare98회마다 AST/생성 renderer/typed composer를 평가해 새 snapshot을 만든다.
checkpoint Frame은 모두76회였다. common 연구 lease가 owner/path/generation을 확인한 뒤 현재 native
binding으로 보내므로 서로 다른 raw handle의 epoch/generation 계약을 변경하지 않았다.

DSL AST/AOT copy 경로는 중첩 평가에서 Environment deep copy1,829회를 관찰했고 shared는0이었다.
이 계수는 평가 scope이며 transaction staging copy나 heap bytes가 아니다. 과거 scope/모델 비용 자료도
구간을 분리했다. whole/shared 모델은 일부 copy를 줄였으나 포인터 목록·검증·참조 수지·snapshot/
해제 비용이 남았다. 해당 대안을 범용 state/architecture 기본 정책으로 무조건 승격하지 않았다.
[scope](DSL_SCOPE_REPORT.md) · [모델 복사](MODEL_TRANSACTION_COPY_REPORT.md) ·
[input preflight](HYBRID_INPUT_PREFLIGHT_REPORT.md) · [모델 비용](HYBRID_ROW_COST_REPORT.md) ·
[보존 root 비용](HYBRID_ROW_HISTORY_REPORT.md)

## 구간 비용을 같은 의미로 읽기

아래는 과거 네 경로 규모 pilot의128row process 중앙값3개에 대한 중앙값(ms)이다.
소스 `2783d67`의 별도 실행군이며 새 C2/layout 시간과 같은 통계에 합치지 않았다.

| 경로 | construct | dispatch | 갱신 prepare+record | idle prepare+record |
|---|---:|---:|---:|---:|
| Builder | 0.01725 | 0.00850 | 0.50270 | 0.15475 |
| DSL AST(shared) | 0.22100 | 0.07570 | 0.63260 | 0.57760 |
| DSL AOT(shared) | 0.15040 | 0.05945 | 0.55885 | 0.59370 |
| Hybrid | 0.45410 | 0.03545 | 0.51380 | 0.44255 |

construct에는 각 후보 model/frontend/style 파일 읽기·parse/preflight 등의 서로 다른 책임이 들어간다.
dispatch는 callback·staging·검색/검증을 포함한다. prepare/record도 Builder의 description/layout/reconcile/
paint 생성과 DSL/Hybrid의 snapshot 평가/복사라는 경계가 다르다. 이 값을 pure layout·GPU·사용자 체감
입력 시간으로 바꾸지 않는다. 이 규모/구현에서의 관찰이 전체 framework 순위는 아니다.
[전체 raw/구간/분산](HYBRID_SCALE_REPORT.md)

순수 layout은 새 별도 모델에서 확인했다.128card·641node의 idle에서 full measure641/cached0이어도
두 대안 모두641box를 place했다. 한 leaf 변경은 cached measure3이었지만 hide 후 slot remainder 폭이
바뀌어337개를 다시 measure했다. 새 폭이나 초기 cache 구성은 더 많은 일을 요구했다. cache prune·
전체 place·immutable staging 검증이 남는다. 실제 시간/3회 min/max/IQR과 소스/계수·비계측 정의는
[layout 결과](PURE_LAYOUT_REPORT.md)에 분리했다. 이 모델을 후보 engine에 공유한 것은 아니다.

## 메모리와 소유권

과거 소스 `199eef0`의 요청 바이트3회 pilot은72/72조건에서 통계/event/profile이 동일했고 모든216process가
최종 target live0이었다. shared가 session 전체 누적 요청/peak는36/36짝에서 낮았지만 owner_construct
구간의 추가 요청은36/36짝에서 whole이 낮았다. 예를 들어8row/short-ascii/history0의 생성 요청은
whole576/shared872bytes였다. 한 구간의 비용과 전체 task의 비용을 다르게 읽어야 한다.
보존 history/검증 임시 객체·문자열·참조 제어 비용도 scope에 따라 남는다.
[72조건/원시 metrics·수지·지원 경계](MODEL_MEMORY_PILOT_REPORT.md)

중첩 과제의 logical47개와 Builder retained View92개 해제는 identity/화면 객체의 계수다. heap bytes가 아니다.
DSL/Hybrid Owner/Styles 약한 참조와 과거 Frame의 실제 수명, layout source/cache의 약한 참조도 확인했지만
그 계수를 전체 process 메모리로 합치지 않았다.

## 변경량·진단과 생산성 해석

C2는 Builder1파일3행 교체, DSL1파일2행 교체, Hybrid2파일4행 교체였다. 같은 요구라도 C++ component,
DSL component/view, C++ 문구와 외부 style이라는 수정 경계가 달랐다. DSL의 한 행에 layout/text가 함께
있으므로 줄 수만으로 복잡도/학습 비용을 판정하지 않는다. 생성 산출물은 수동 변경량에 넣지 않았다.

missing field의 보고 위치는 모두 실제 수정 source로 이어졌지만 검출 stage가 다르다. Builder/Hybrid는
C++ build, AOT는 생성 checker/build, AST는 성공 build 후 startup checker에서 거부했다. AOT는 실패가
마지막 유효 산출물을 덮어쓰지 않아 동일 소스로 복구 시 native 재컴파일을 생략할 수 있었다.
실제3회 build/진단 원문·원본 복귀와 자동 cycle 경과는 [C2 결과](CONTROLLED_CHANGE_REPORT.md)에 있다.

corpus는 한 AI가 답을 알고 작성한 것이다. 반복 patch 적용 시간을 새 작성 TTM이나 blind TTD로 만들지
않았다. 사람군·실제 개발자의 일반 생산성·자연 발생 bug 탐색 시간은 아직 없다. 이 결측은 P1-08~10의
별도 조건이며 완료한 C2의 기능/수정 표면/빌드/진단 자료와 구분한다.

## 최종 판정과 후속 경계

P2-12는 등록한 후보 정확성·비용·변경 **연구 비교**의 완료다. 결과가 각 대안의 조건/비용을 드러내고,
어떤 자료로 무엇을 판단할 수 없는지도 명시했다. 이것으로 특정 문법/최종 Core를 채택하거나 G2/전체
Phase2·제품 GraphicsUI 완료를 선언하지 않는다. runtime/UI/glyph/GPU·cross-platform와 실제 사람군,
일반 state/async·Flex/진짜 font intrinsic·rendering/platform 대안·SDK geometry/text는 해당 후속 과제에 남는다.

P2-08은 이 bounded layout 연구로 **미진행→진행중**으로 정정했다. 전체 Flex/grow/shrink·실제 폰트·
더 넓은 제약/부분 무효화 과제는 아직 남는다. P2-06은 nested 정확성은 확보했으나 일반 수명/동시성·
중첩 구조 event별 공통 비용 비교를 계속 구분한다. phase 전체를 완료로 올리지 않는다.

최종 [완료 감사](../../benchmarks/results/authoring-prototypes/2026-11-18/p2-12-completion-audit-01.json)는
`p2_12_complete:true`, `g2_complete:false`, `architecture_selected:false`, `ranking_allowed:false`다.
단계별 이전 감사의 미완료 label은 그 기록 당시 상태이며 수정하지 않았다. 원시 기록은 source/버전별로
보존했고 기존 데이터를 다시 실행하거나 새 표본으로 합산하지 않았다. GraphicsSDK/Sandbox는 수정하지 않았다.

후속 P2-06에서 공통 컴포넌트 상태·구독·작업자 효과와 retained/immediate 구조 이벤트 비용을 각각 검증했다. [P2-06 후속 결과](LIFECYCLE_STUDY_REPORT.md)

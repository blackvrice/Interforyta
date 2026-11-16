# P2-06 컴포넌트 local state 최소 실험 결과

실행일: **2026-11-16 · Asia/Seoul**. 구현 소스: `db5b00e`.
Builder와 DSL에 **명시적 native host 소유 local state**를 구현했다. stable key·scope에 따른
유지/폐기·초기화·event 수명을 다섯 경로의 **새 process5개·105 frame**으로 검증했다.
전체 회귀 **CTest 63개·Python 241개**가 통과했다.
[공통 규약·명령](AUTHORING_LOCAL_STATE_PROTOCOL.md) · [출처 감사](../../benchmarks/results/authoring-prototypes/2026-11-16/local-state-audit-01.json)

## 구현 경계

Builder는 typed `State<Model>`의 domain props와 `(scope,key)` cell map을 분리했다.
DSL은 Session의 transactional Environment 안에서 domain `items`와 private UI rows를 분리하고
기존 named component에 전달한다. AST는 원문을, AOT는 생성 `CompiledView`의 schema/action 계약을
사용한다. CMake의 `GUI_BUILD_LOCAL_STATE`로 독립적으로 켠다.

두 후보는 각각 상태 조정·폐기·reset을 구현했다. 공통 실행 host는 같은 domain operation을
호출하고 결과를 기록한다. Python oracle이 props·scope/key/count/generation·전체 node/paint를
대조한다. 생성 input에는 props와 operation만 담고 기대 counter/generation/frame은 넣지 않았다.
전용 DSL state 문법이나 범용 component mount hook은 구현하지 않았다.

## 상태 유지·폐기 결과

| 과제 | 검증한 동작 |
|---|---|
| 같은 key를 좌우 두 scope에 표시 | 왼쪽 증가가 오른쪽 counter나 domain props를 바꾸지 않음 |
| 별도 owner/Session | 동일 scope/key에도 독립 상태 |
| reverse·title prop 변경 | stable key에 연결된 count와 generation 유지 |
| 왼쪽 Alpha reset | 왼쪽만 count0·새 generation; 오른쪽 상태 유지 |
| Beta 삭제·같은 key 재삽입 | 이전 cell 폐기·새 count0; 과거 handle 거부 |
| render 없이 삭제→재삽입 | 삭제가 성공한 모델 갱신에서 확정돼 이전 상태·handle이 부활하지 않음 |
| clear·다시 삽입·최종 clear | 모든 cell 폐기 후 새 초기값; 최종 live0 |
| 중복 삽입·없는 reset 대상·잘못된 scope | props/cell/generation 보존; prepared frame과 현재 handle 유지 |
| 잘못된 외부 event 값 | 상태를 바꾸기 전에 거부 |
| owner 이동·종료 | 이동한 owner의 현재 handle 유지·이동 원본 접근 거부; 종료 handle 거부·과거 Frame 보존 |

생성 세대는 초기4개 → 특정 reset5 → Beta 재삽입7 → clear 뒤 Alpha 재삽입9로 증가했다.
각 process의 최종 clear는 **created9/released9/live0**이다. 이 값은 논리적 local instance 세대 수이며
실제 heap allocation·메모리 사용량·DTO 사본 수를 측정한 값이 아니다.

정상 recording별 stale handle4건·잘못된 update2건, 다섯 process 합계 **20건·10건**을 거부했다.
별도 native 단위 실행5개에서 owner 격리·중간 render 없는 재삽입·이동·초기 빈 목록 등을 검사했다.
이 단위 실행을 새 recording5개/105 frame에 중복 합산하지 않았다.
[다섯 경로 요약](../../benchmarks/results/authoring-prototypes/2026-11-16/local-state-native-01/summary.json)

## 실행 경로와 회귀

| 경로 | process | frame | frontend | frame 평가 |
|---|---:|---:|---:|---|
| Builder | 1 | 21 | 0 | retained tree |
| DSL AST copy/shared | 2 | 42 | 각각1 | 각각 interpreted21 |
| DSL AOT copy/shared | 2 | 42 | 0 | 각각 compiled21 |

모든 경로에서 props·local instance 값·화면 기록이 동일했다. 일반 event handle의 유효 기간은
후보마다 다르다. Builder는 retained node와 local generation, DSL은 기존 epoch/revision을 사용한다.
이번 검사는 reset/삭제/재삽입/clear 뒤의 거부를 공통 계약으로 삼았다.

기존 Builder/DSL·동적 목록·scope·schema/rollback·AOT 생성/진단/계약 회귀도 통과했다.
MSVC19.44/Windows·Release·parallel2, SDK/경쟁 프레임워크 OFF이며 창을 열지 않았다.
고정 source commit/manifest, 실제 exe와 process stdout/recording/validation hash를 연결했다.
보존한 AOT header/map은 같은 해시의 원문으로 검증했다. 기존 사용자 로드맵 수정은 보존했다.
[전체 회귀](../../benchmarks/results/authoring-prototypes/2026-11-16/local-state-contracts-01.json) ·
[구성](../../benchmarks/results/authoring-prototypes/2026-11-16/local-state-configure-01.json) ·
[빌드](../../benchmarks/results/authoring-prototypes/2026-11-16/local-state-build-01.json) ·
[Builder 기록](../../benchmarks/results/authoring-prototypes/2026-11-16/local-state-native-01/builder/recording.json) ·
[AOT shared 기록](../../benchmarks/results/authoring-prototypes/2026-11-16/local-state-native-01/aot-shared/recording.json)

## 한계와 다음 작업

고정 두 scope의 동기 counter pilot이다. 상태 폐기 시점은 성공한 모델 갱신이며 성공한 모델을
나중의 render 실패까지 되돌리는 규약은 포함하지 않는다. 일반 중첩 component path·가변 initializer·
숨김/keep-alive·effect/subscription·async·직렬화·hot reload·OS input/픽셀/GPU는 후속이다.
DSL private UI rows는 native host의 명시적 projection이며 임의 component 내부의 자동 할당이 아니다.
성능이나 작성성 우열을 새로 측정하지 않았고 G2/최종 Core·문법은 미판정이다.

다음은 P2-05의 C++ + 외부 Style/Theme 독립 후보다. 같은 기준17단계에서 구조와 style 경계,
style reload·오류 보존·component reuse를 검증할 최소 구현을 추가한다. local state의 범용 문법과
model copy·pure layout·통제 생산성/비용 비교도 남아 있다.

# P2-12 Builder 중첩 state/lifecycle 구현 결과

> 최신 상태: [중첩6경로 native 비교](NESTED_STATE_COMPARISON_REPORT.md) 완료(456Frame·CTest117개/Python404개). 아래는 해당 단계 당시 결과다.

실행일: **2026-11-17 · Asia/Seoul**. 소스 기준: `4d258eb`.
**Builder 독립 native 구현이40checkpoint·76action·76Frame에서 공통 oracle과 일치**했다.
전체 **CTest106개·Python390개**가 통과했다. 새 native 중첩 후보는 **Builder1경로**이며,
DSL AST/AOT copy/shared4경로와 Hybrid1경로는 아직 구현하지 않았다.
[공통 규약](AUTHORING_NESTED_STATE_PROTOCOL.md) · [이전 규약/reference 단계](AUTHORING_NESTED_STATE_REPORT.md) ·
[native 전체 기록](../../benchmarks/results/authoring-prototypes/2026-11-17/nested-builder-native-01/recording.json) ·
[출처 감사](../../benchmarks/results/authoring-prototypes/2026-11-17/nested-builder-audit-01.json)

## 구현과 실제 callback 경로

Builder 전용 [nested_state.hpp](../../prototypes/cpp-builder/nested_state.hpp)는 typed `State<Model>`에
blueprint와 구조화된 `(type,key)` path별 count/generation/visibility를 보관한다. 성공 transaction의
마지막 blueprint를 한 번 reconcile하고 기존 postorder로 해제·새 preorder로 생성한다. 실패하면
staged Model을 폐기해 props/cells/revision/생성·해제/journal을 보존한다. 초기값은 mount에서만 사용한다.
composer/prepare가 논리적 mount나 initializer를 실행하지 않는다.

연구용 lease는 `weak_ptr<Owner>`·path·캡처 generation만 보관한다. owner→instance/generation→effective
visibility 검사 후 현재 View를 prepare하고 **실제 `View::Handle.send` → typed event callback →
`State<Model>.update`**로 증분한다. bool/type와 overflow도 실제 callback에서 거부한다. 숨김·stale·dead
입력은 prepare/callback 이전에 거부하며 각 action 전후 무변경을 native host에서 확인했다.
이 façade가 기존 raw Builder handle 계약을 변경하지는 않는다.

[native host/검사](../../prototypes/cpp-builder/nested_state_main.cpp)와
[검증기](../../tools/verify_nested_state_builder.py)는 분리했다. C++에는 shared domain tree/actions만
들어가며 expected count/generation/journal/Frame을 입력하지 않는다. 실제 C++의 전체 기록을 독립 Python
oracle에 대조한다. source/fixture/생성 입력·실제 exe SHA·명령/exit code를 process receipt로 연결한다.
[실행 경계·해시 검토](../../benchmarks/results/authoring-prototypes/2026-11-17/nested-builder-source-review-01.json)

## 관찰값과 해석

| 관찰 | 실제 Builder 결과 | 의미 |
|---|---:|---|
| checkpoint / action | 40 / 76 | 매 checkpoint에서 owner/slot/revision·blueprint/cells·결과/journal 전체 일치 |
| checkpoint Frame | 76 | 생존 owner별 node/paint·타입·값·순서·bounds 전체 일치 |
| prepare 호출 / 실제 rebuild | 98 / 43 | checkpoint76 + callback 진입 전22 prepare. dirty 해소 시에만 rebuild |
| 실제 callback / 성공 | 22 / 20 | bool1·overflow1은 callback에서 무변경 거부 |
| 논리적 local instance 생성 / 해제 / 최종 live | 47 / 47 / 0 | owner3개의 state identity 수지 |
| retained View instance 생성 / 해제 / 최종 live | 92 / 92 / 0 | canvas/label/metric/button 등 화면 객체 수지. local cell 수와 구분 |
| 실제 owner weak witness 만료 | 3 | 종료 뒤 lease/callback이 Owner를 살려 두지 않음 |
| 기존 local-state 회귀 | 6경로 / 126Frame | 이전21단계 과제. 새 중첩 결과와 구분 |

reorder·props 변경·reset은 generation을 보존했다. hide/show는 state를 유지하고 input만 차단했다.
한 transaction의 false→true는 state를 유지했지만 Frame 없는 두 성공 commit의 제거→삽입은 fresh
generation으로 바뀌었다. duplicate/missing/self move는 전체 rollback됐고, reparent/retype/parent
remount는 해당 subtree만 새 state를 만들었다. slash/colon/한글 path를 충돌 없이 처리했으며,
owner move 후 lease 유지·moved-from 거부·destroy/recreate 후 old token 거부도 일치했다.

초기 `pc::Frame` 복사본은 모든 갱신과 owner teardown 뒤에도 byte 표현이 동일했다. native self-test는
key/title/UTF-8·depth/node 제한, type이 달라도 sibling key 중복 거부, move의 source 제거 후 index,
generation/revision overflow rollback, callback/과거 Frame/weak owner 수명을 추가 검증했다.
8개 새 Python 검사는 가짜 origin/mode/해시·변조 state/journal/Frame·잘못된 callback/prepare/수명 계수와
기존 출력 덮어쓰기를 거부했다. 합성 validator 입력은 실제 native 증거로 보관하지 않았다.

## 재현과 증거

`GUI_BUILD_CPP_BUILDER=ON`·`BUILD_TESTING=ON`이면 native target과 세 개의 새 CTest를 생성한다.
전체 회귀에는 기존 메모리/로컬 상태/다른 후보 검증도 포함된다. Windows x64·MSVC19.44.35228.0·Release·
parallel2, SDK/경쟁 framework OFF로 실행했다. 전경 창을 사용하지 않았다.

```powershell
cmake --build out/authoring-contract --config Release --parallel 2
ctest --test-dir out/authoring-contract -C Release -R nested_state_builder --output-on-failure
ctest --test-dir out/authoring-contract -C Release --output-on-failure --parallel 2
```

[구성](../../benchmarks/results/authoring-prototypes/2026-11-17/nested-builder-configure-01.json) ·
[빌드](../../benchmarks/results/authoring-prototypes/2026-11-17/nested-builder-build-01.json) ·
[전체 CTest](../../benchmarks/results/authoring-prototypes/2026-11-17/nested-builder-contracts-01.json) ·
[native process receipt](../../benchmarks/results/authoring-prototypes/2026-11-17/nested-builder-native-01/process.json) ·
[native 검증 결과](../../benchmarks/results/authoring-prototypes/2026-11-17/nested-builder-native-01/validation.json) ·
[실제 exe·CTest 보관 연결](../../benchmarks/results/authoring-prototypes/2026-11-17/nested-builder-execution-01.json) ·
[생성 도메인 입력](../../benchmarks/results/authoring-prototypes/2026-11-17/nested-builder-inputs-01/nested_state_input.hpp) ·
[기존 local6경로 회귀](../../benchmarks/results/authoring-prototypes/2026-11-17/nested-builder-local-regression-01/summary.json)

native 기록과 기존 local 회귀는 전체 CTest에서 실행된 결과를 bytes 그대로 보관했다. 보관을 위해 재실행하지
않았다. 이후 문서/결과만 갱신하고 실험 source manifest를 유지했다. immutable 공통 fixture의
`stage=protocol-and-reference-oracle`/`native_nested_status=not-implemented`는 이전 규약 단계의 label이며,
이후 구현 상태는 이번 native receipt/감사와 로드맵에서 별도로 기록한다.

## 남은 범위

다음은 **DSL AST 중첩 state/lifecycle 구현·검증(copy/shared) — 착수대기**다. 독립 private state/schema와
실제 AST 평가·현재 binding resolve를 연결해 동일40checkpoint를 대조한다. 이후 AOT copy/shared와
Hybrid를 검증해야 계획6경로456Frame을 갖출 수 있다. 지금은1경로76Frame이다.
명시 native-host 연구 상태이며 범용 자동 state 문법/effect/async는 미선정이다. 논리 cell/retained instance
수지는 heap bytes가 아니며, 성능·GPU·순수 layout/일반 engine 대안·통제 작성/진단 결과를 추가하지 않았다.
따라서 **P2-12/G2와 제품 Core는 계속 미완료**다.

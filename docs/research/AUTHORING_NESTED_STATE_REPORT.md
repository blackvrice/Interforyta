# P2-12 일반 중첩 state/lifecycle 규약·oracle 결과

> 최신 상태: [중첩6경로 native 비교](NESTED_STATE_COMPARISON_REPORT.md) 완료(456Frame·CTest117개/Python404개). 아래는 해당 단계 당시 결과다.

> 후속 구현 상태: [Builder native 중첩 검증](BUILDER_NESTED_STATE_REPORT.md) 완료(40checkpoint/76Frame). 아래 내용은 공통 규약/reference 단계의 당시 결과이며, DSL/Hybrid는 후속이다.

실행일: **2026-11-17 · Asia/Seoul**. 소스 기준: `32cdf41`(규약/oracle 구현 `6885502`).
**40checkpoint·76action의 공통 규약, 독립 Python reference oracle과 도메인 전용 C++ 입력을 완료**했다.
전체 **CTest103개·Python382개**가 통과했다. 기존 두 scope local state의6경로/126Frame 회귀도 통과했다.
**새 native 중첩 후보 실행은0개**다. oracle의76개 Frame·3owner/논리적47개 생성/해제는 reference 결과이며
native 구현 또는 실제 heap/GPU 검증으로 표시하지 않는다. 향후6경로/456Frame 기록은 계획이다.
[전체 규약](AUTHORING_NESTED_STATE_PROTOCOL.md) · [기계 입력](../../fixtures/authoring-nested-state.json) ·
[reference 전체 기록](../../benchmarks/results/authoring-prototypes/2026-11-17/nested-state-protocol-validation-01.json) ·
[출처 감사](../../benchmarks/results/authoring-prototypes/2026-11-17/nested-state-protocol-audit-01.json)

## 기존 경계와 이번 결정

기존 Builder는 typed State의 `(scope,key)` map, DSL은 Environment의 좌우 private UI rows,
Hybrid는 props와 local instance vector를 사용한다. 기존 key는 영숫자/underscore이고 고정 두 scope이며,
raw handle은 retained/epoch/snapshot 정책이 달라 같은 세대라는 이유만으로 동일한 유효 기간을 가정할 수 없다.
기존 코드는 바꾸지 않고 새 연구의 공통 경계를 정했다.
[기존 후보 파일·해시 검토](../../benchmarks/results/authoring-prototypes/2026-11-17/nested-state-protocol-source-review-01.json)

| 항목 | 이번 규약 |
|---|---|
| 식별자 | weak owner token·구조화된 type/key path·generation. 같은 parent key 중복 거부, 다른 branch/owner 격리 |
| key | UTF-8 byte exact. slash/colon/한글을 허용하며 렌더 ID는 segment별 hex로 충돌 방지 |
| initializer/props | mount에서만 초기화. title/initial prop 변경은 기존 count/generation을 만들지 않음 |
| reset/remount | reset_value는 generation 유지, remount는 subtree 폐기 후 fresh generation/초기값 |
| retained visibility | state는 mounted로 유지하되 자신/하위 화면·input을 비활성. show 뒤 같은 instance lease 재사용 가능 |
| conditional presence | 성공 commit에서 subtree 폐기. render가 없어도 다음 commit의 재삽입은 fresh state |
| transaction | final blueprint로 한 번 reconcile. 실패하면 props/state/생성·해제/revision/journal 전체 보존 |
| reparent/retype | 새 absolute path/type의 subtree는 fresh. 관계없는 branch와 같은 parent reorder는 유지 |
| owner | 이동은 token/state 유지·moved-from 거부, 종료 뒤 동일 slot/path/generation에도 old token lease 부활 금지 |

새 lease는 실제 candidate native binding을 현재 상태에서 resolve하는 연구용 façade다. raw handle 정책을
완화하거나 callback을 우회해 oracle/private 값을 직접 증분하는 공용 구현을 허용하지 않는다. binding 준비가
필요하면 기록 Frame 없이 prepare할 수 있지만 mount/initializer를 재실행하지 않아야 한다. 실제 prepare/AST/AOT
평가 수와 checkpoint Frame 수를 분리한다. 이 과정의 native 연결은 아직 구현하지 않았다.

## reference에서 고정한 구체 사례

| checkpoint | reference 기대 결과 |
|---|---|
| reorder/change_props | 왼쪽 Alpha count2/generation3 유지, peer owner와 오른쪽 branch 격리 |
| reset_value/bad_payload | 현재 initial100으로 reset 후101·generation3. bool payload는 무변경 거부 |
| hide/show | local8개 유지·release0, 숨김 input 거부 후 show에서 같은 generation으로 증분 |
| atomic_presence_cycle | 한 batch의 false→true는 count103/generation3 유지·mount/unmount journal 없음 |
| renderless_presence_cycle | Frame 없이 두 commit의 false→true는 왼쪽4개 폐기/재생성, Alpha count100/generation12·옛 lease 거부 |
| failed_batch | title 변경 뒤 duplicate key가 생기면 전체 rollback. 이전 유효 lease는 계속 동작 |
| reparent/retype/remount | 깊이4 subtree와 새 type의 fresh state, parent의 old-postorder 해제·다른 branch 유지 |
| structured_keys/hidden_child | key join이 같은 다른 경로/한글 key 격리, 숨김 중 새 child 초기화 후 input 차단 |
| counter_boundary | INT64_MAX에서 증분을 무변경 거부, 새 초기값 remount 뒤 정상 복구 |
| move/destroy/recreate | 현재 owner 이동 뒤 lease 유지·moved-from 거부. 새 owner의 같은 path/generation3에도 old token 거부 |
| final_destroy | owner3개 모두 논리적 created=released, 합계47·live0 |

[oracle](../../tools/authoring_nested_state.py)은 각 checkpoint의 blueprint·cells/path/count/generation/visibility,
owner/slot/revision·action status/mount-unmount journal과 node/paint 전체 Frame을 계산한다. Python의 이 결과는
기대 동작이다. 실제 candidate가 만들었다는 주장이 아니다.14개 새 unit이 위 사례와 rollback/overflow·타입/
경로/깊이/중복 key·가짜 native flag/세대/Frame·출력 덮어쓰기·generation 원자성을 검사했다.

## 도메인 입력과 회귀 증거

생성 C++ header는 Node/Path/Update/Action/Event의 blueprint와 행동만 포함한다. 기대 cell/generation/status/
Frame을 입력에 넣지 않는다. 도메인 전용 C++ compile smoke는 UTF-8 key·INT64_MAX·한 transaction/두 transaction
그룹을 실제 컴파일된 값으로 확인하고 protocol SHA를 출력했다. 이것은 native 중첩 엔진 검증과 구분한다.
[생성된 입력](../../benchmarks/results/authoring-prototypes/2026-11-17/nested-state-protocol-inputs-01/nested_state_input.hpp) ·
[실행/입력 해시와 경계](../../benchmarks/results/authoring-prototypes/2026-11-17/nested-state-protocol-execution-01.json)

전체 CTest 안에서 기존 local-state6경로21단계/126Frame이 통과했고 그 recording/receipt를 bytes 그대로
보관했다. 보관 때문에 다시 실행하지 않았다. 기존 helper의 expected generation/frame을 새 입력에 옮기지 않았다.
[기존6경로 회귀](../../benchmarks/results/authoring-prototypes/2026-11-17/nested-state-protocol-local-regression-01/summary.json)

MSVC19.44.35228.0·Windows x64·Release·parallel2, SDK/경쟁 framework OFF·전경 창 없이 검증했다.
source/commit/fixture/compiler·생성 입력·실제 입력-smoke exe·CTest/도구 출력 SHA를 연결하고 reference JSON을
재생성해 비교했다.14개 테스트와C++ 입력 검증을 통과해도 native_nested_status는 not-implemented다.
[구성](../../benchmarks/results/authoring-prototypes/2026-11-17/nested-state-protocol-configure-01.json) ·
[빌드](../../benchmarks/results/authoring-prototypes/2026-11-17/nested-state-protocol-build-01.json) ·
[전체 회귀](../../benchmarks/results/authoring-prototypes/2026-11-17/nested-state-protocol-contracts-01.json) ·
[reference 검증 실행](../../benchmarks/results/authoring-prototypes/2026-11-17/nested-state-protocol-validation-controller-01.json)

## 다음 구현과 미완료 이유

[상세 로드맵](../ROADMAP_STATUS.md#p2-12)에 이번 공통 규약/oracle을 **완료**로 표시했다.
다음은 **Builder 중첩 state/lifecycle 구현·검증 — 착수대기**다. 독립 typed path/state·commit reconciliation·
weak owner/generation lease와 실제 callback/준비 경로를 연결하고40checkpoint의 전체 상태·Frame·수명을 대조한다.
그 뒤 DSL AST/AOT copy/shared와 Hybrid도 독립 구현한다. 공용 oracle을 candidate 상태 구현으로 사용하지 않는다.
현재는 명시적 native-host 연구 규약이며 범용 자동 component state hook/문법은 미선정이다. 새 native 구현과
순수 layout·일반 engine 대안·통제 작성/진단 비교가 남아 P2-12/G2/제품 Core는 계속 미완료다.

# P2-12 중첩 state/lifecycle 여섯 경로 비교

> 후속 완료: [P2-12 종합 비교·최종 감사](P2_12_COMPARISON_REPORT.md)를 완료했다. 아래 다음 단계 설명은 이 실험 당시 상태다.

실행일: **2026-11-18 · Asia/Seoul**. 소스 기준: `9e211b8`.
**Builder·DSL AST/AOT copy/shared·Hybrid 여섯 native 경로의40checkpoint/76action·76Frame이 모두
독립 oracle과 일치**했다. 새 process6개·전체456Frame이며, 모든 경로에서 논리적47개 생성/47개 해제·
최종 live0·실제 owner3 해제·과거 Frame 불변을 검증했다. 전체 **CTest117개·Python404개**가 통과했다.
[공통 규약](AUTHORING_NESTED_STATE_PROTOCOL.md) · [실행/경로별 결과](../../benchmarks/results/authoring-prototypes/2026-11-18/nested-all-execution-01.json) ·
[감사](../../benchmarks/results/authoring-prototypes/2026-11-18/nested-all-audit-01.json)

## 독립 구현의 경계

| 후보 | private state와 commit | 실제 UI 실행 |
|---|---|---|
| Builder | typed State의 구조화 path별 map, final blueprint 한 번 reconcile | retained View compose·현재 native Handle callback |
| DSL | transactional Environment의 typed flat blueprint/cells/journal rows·명시 schema | AST interpreter 또는 실제 생성 renderer·현재 Session binding·등록 Action |
| Hybrid | 재귀 Branch에 optional typed local cell, batch 전/후 path별 수명 대조 | 외부 style·독립 View snapshot·실제 typed callback |

DSL은 Builder state/map·reconcile/engine을 포함하지 않는다. Hybrid도 별도의 재귀 local cell을
View의 transactional Model로 소유한다. 공유한 것은 domain 입력·관찰 DTO/JSON writer·독립 oracle/
실행 검증기다. 관찰 writer에는 상태 전파·mount/binding·layout 알고리즘이 없다.
DSL AST/AOT는 같은 작성 후보의 평가 대안이며 독립 UI 작성 후보 네 개로 세지 않는다.
[소스 경계/해시 검토](../../benchmarks/results/authoring-prototypes/2026-11-18/nested-all-source-review-01.json)

## 실제 준비·callback·평가

| 경로 | prepare / checkpoint Frame | callback / 성공 | frontend | AST / compiled 평가 | evaluation Environment deep copy |
|---|---:|---:|---:|---:|---:|
| builder | 98 / 76 | 22 / 20 | 해당 없음 | 해당 없음 / 해당 없음 | 해당 없음 |
| ast-copy | 98 / 76 | 21 / 20 | 3 | 98 / 0 | 1829 |
| ast-shared | 98 / 76 | 21 / 20 | 3 | 98 / 0 | 0 |
| aot-copy | 98 / 76 | 21 / 20 | 0 | 0 / 98 | 1829 |
| aot-shared | 98 / 76 | 21 / 20 | 0 | 0 / 98 | 0 |
| hybrid | 98 / 76 | 22 / 20 | 해당 없음 | 해당 없음 / 해당 없음 | 해당 없음 |

모든 경로에서 Frame76회와 binding용 추가 prepare22회를 구분했다. Builder 실제 rebuild는43회이며
retained View instance92개가 모두 해제됐다. DSL/Hybrid는 prepare마다 snapshot을 새로 평가한다.
DSL의 bound button은 bool 입력을 실제 Session handle에서 거부하므로 Action callback21회다.
Builder/Hybrid는 typed callback 안에서 bool을 거부해 callback22회다. 모두 성공20회·overflow1회·
bad payload1회가 같은 상태/결과로 관찰된다. raw handle의 서로 다른 수명 규칙은 바꾸지 않았다.

DSL의 copy/shared 계수는 **평가 scope**의 전역 자료 복사다. transaction Environment staging 복사나
heap bytes·소요 시간이 아니다. shared에서는 deep copy/복사 record가0이며 copy에서는 실제 scope
fork 수와 deep copy 수가 일치했다. AST frontend3회, AOT frontend0/compiled98회를 실제 실행에서 확인했다.
Hybrid는 owner별 새 외부 style load1회·합계3회이며 모든 Owner/Styles weak witness가 만료됐다.

## 검증한 동작과 부정 검사

reorder/props/reset의 generation 보존, retained hide/show, 한 batch false→true와 Frame 없는 두
commit의 제거/재삽입 차이, nested 삽입/reparent/retype/parent remount, slash/colon/한글 structured key,
hidden branch 편집, missing/duplicate/self move rollback·overflow, owner move/destroy/recreate를
모두 대조했다. owner/slot/revision·원본 blueprint·cells/count/generation/visibility·action status·
mount/unmount journal 순서·전체 node/paint/type/value/bounds가 일치해야 통과한다.

native host는 각 거부 action 전후 상태와 journal 무변경을 확인한다. dead/stale/hidden 입력은
prepare/실제 callback 이전에 차단한다. native self-test는 잘못된 key/title/UTF-8·type·depth/node 한도,
source 제거 후 move index, generation/revision overflow rollback, C++ move 후 raw binding, 과거 Frame
복사본과 Owner 수명을 추가 검사한다. DSL은 초기 빈 private rows·잘못된 schema를, Hybrid는 누락된
외부 metric의 atomic reload 거부·기존 prepared snapshot 보존과 Styles 수명을 추가 확인했다.
14개 새 Python 검사에는 합성 validator 입력만 사용했으며 그것을 native 기록으로 보관하지 않았다.

## 실제 실행과 보관

Windows x64·MSVC19.44.35228.0·Release·parallel2, SDK/경쟁 framework OFF·전경 창 없이 실행했다.
소스를 먼저 커밋해 source manifest를 고정하고 전체 build/CTest를 실행했다. 아래6경로 기록은
그 CTest가 실행한 process 결과를 bytes 그대로 복사한 것이다. 보관 때문에 재실행하지 않았다.
기존 후보·local state·모델 메모리 gate 등도 전체 회귀에서 통과했으며 새 Frame456개와 합산하지 않는다.

[구성](../../benchmarks/results/authoring-prototypes/2026-11-18/nested-all-configure-01.json) ·
[빌드](../../benchmarks/results/authoring-prototypes/2026-11-18/nested-all-build-01.json) ·
[전체 회귀](../../benchmarks/results/authoring-prototypes/2026-11-18/nested-all-contracts-01.json) ·
[domain 입력](../../benchmarks/results/authoring-prototypes/2026-11-18/nested-all-inputs-01/nested_state_input.hpp) ·
[실제 생성 renderer](../../benchmarks/results/authoring-prototypes/2026-11-18/nested-all-inputs-01/generated_renderers.hpp) ·
[source map](../../benchmarks/results/authoring-prototypes/2026-11-18/nested-all-inputs-01/generated_renderers.hpp.map.json)

각 경로의 원시 recording·process receipt·검증·summary는 다음과 같다.

- [builder](../../benchmarks/results/authoring-prototypes/2026-11-18/nested-all-native-01/builder/summary.json)
- [ast-copy](../../benchmarks/results/authoring-prototypes/2026-11-18/nested-all-native-01/ast-copy/summary.json)
- [ast-shared](../../benchmarks/results/authoring-prototypes/2026-11-18/nested-all-native-01/ast-shared/summary.json)
- [aot-copy](../../benchmarks/results/authoring-prototypes/2026-11-18/nested-all-native-01/aot-copy/summary.json)
- [aot-shared](../../benchmarks/results/authoring-prototypes/2026-11-18/nested-all-native-01/aot-shared/summary.json)
- [hybrid](../../benchmarks/results/authoring-prototypes/2026-11-18/nested-all-native-01/hybrid/summary.json)

공통 fixture의 protocol/reference 단계 label은 처음 고정한 입력이며 이후 native 완료 상태는
별도 receipt/감사에 기록한다. 새로운 heap bytes·시간·GPU 측정을 추가하지 않았다. 명시 native-host
연구 구현이며 범용 자동 state/effect/async 문법을 선정한 것은 아니다.

## 자동 진행의 다음 단계

중첩6경로는 완료했다. 사용자가 요청한 **P2-12 완료까지 자동 진행**은 계속되며,
다음은 [순수 layout·전체/증분 대안](PURE_LAYOUT_PROTOCOL.md)의 기계 입력/oracle·native 구현과
통제된 같은 변경/진단 trial, 종합 비교다. 이 항목이 남아 P2-12/G2를 완료로 바꾸지 않는다.
[진행 계획](P2_12_COMPLETION_PLAN.md) · [상세 상태](../ROADMAP_STATUS.md#p2-12)

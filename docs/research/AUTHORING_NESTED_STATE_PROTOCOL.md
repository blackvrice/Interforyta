# P2-12 일반 중첩 state/lifecycle 공통 규약

> 최신 상태: [중첩6경로 native 비교](NESTED_STATE_COMPARISON_REPORT.md) 완료(456Frame·CTest117개/Python404개). 아래는 해당 단계 당시 결과다.

> 후속 구현 상태: [Builder native 중첩 검증](BUILDER_NESTED_STATE_REPORT.md) 완료(40checkpoint/76Frame). 아래 내용은 공통 규약/reference 단계의 당시 결과이며, DSL/Hybrid는 후속이다.

등록일: **2026-11-17 · Asia/Seoul**. [기계 규약](../../fixtures/authoring-nested-state.json) ·
[독립 oracle/도메인 생성기](../../tools/authoring_nested_state.py).
이번 단계는 **규약·Python reference oracle·도메인 입력 생성**이다. 새 native 중첩 후보는 미구현이며
oracle의76개 Frame을 native 검증 결과로 표시하지 않는다. 기존 [21단계 local state](AUTHORING_LOCAL_STATE_PROTOCOL.md)는 별도 규약으로 보존한다.

## 범위와 후보 독립성

Builder·DSL AST copy/shared·AOT copy/shared·Hybrid의6경로를 계획한다. 명시적 native-host 소유 tree/state의
제한된 headless 실험이며 범용 자동 DSL state 문법·제품 Core·effect/async/IME/GPU를 선정하지 않는다.
기존 두 scope의 `(scope,key)`와 다른 raw event 수명만으로 중첩/조건부 mount를 검증했다고 보지 않는다.

공유하는 것은 입력 tree/행동 DTO와 Frame recording/검증 형식이다. 각 후보는 자기 state storage·transaction·
reconciliation·lease/native callback 연결을 독립적으로 구현해야 한다. 공용 oracle/state manager를 native
후보에 넣거나 기대 cell/generation/Frame을 입력 header에 담아서는 안 된다. DSL의 명시적 native projection을
사용하면 그 경계를 밝히고 자동 component hook 구현으로 주장하지 않는다. copy/shared·AST/AOT도 실제 경로 증거를 남긴다.

## 식별자·생성·수명

| 항목 | 결정 |
|---|---|
| tree | Panel/Group/Counter/CounterAlt 노드. 모든 노드는 title·initial·present·visible·children과 local count를 가짐 |
| identity | owner token + 루트부터의 `(component type, stable key)` 구조화된 segment 배열 |
| sibling key | 같은 parent에서는 type과 무관하게 key 중복 거부. 다른 parent/owner에서는 같은 key 허용 |
| key 비교 | UTF-8 byte exact, 정규화하지 않음. `/`·`:`·한글을 허용하고 delimiter split으로 identity를 만들지 않음 |
| 제한 | owner별 blueprint64개·깊이6, key32bytes·title128bytes, count/generation/revision≤INT64_MAX |
| generation | owner 안에서 재사용하지 않는 단조 번호. 신규 instance만 current initial로 생성 |
| mount/unmount 순서 | 새 tree의 preorder로 mount, 이전 committed tree의 postorder로 unmount. sibling 순서는 선언 순서 |
| reset_value | 현재 initial로 count만 reset. generation 유지 |
| remount | 명시한 subtree를 폐기하고 새 generation/initial로 재생성 |
| reparent/type 교체 | absolute identity가 달라진 subtree는 폐기/새 생성. 같은 parent 안의 reorder는 유지 |

모든 blueprint 노드는 숨김/부재 여부와 무관하게 구조/type/key/제한을 검증한다. present=false이면 본인과
하위 instance가 없고 visible=false이면 mounted state는 남되 자신과 하위 화면/input은 비활성이다.
hidden parent 아래 present child를 추가하면 화면 없이도 초기화한다. 기존 instance의 title/initial prop 변경은
title을 갱신하지만 count/generation을 다시 만들지 않는다. initializer 호출은 mount 시점이며 render에 묶지 않는다.

logical created−released=live, 최종 모든 owner의 live0·created=released를 요구한다. 이는 논리적 instance
세대 수이며 heap allocation 또는 실제 bytes가 아니다. native 단계에는 owner가 보존 lease만으로 살아남지
않는지와 retained Frame이 현재 state를 빌려 변경되지 않는지도 별도 실행에서 확인한다.

## transaction 경계

하나의 transaction은 blueprint와 private state/counter/revision을 stage하고 final blueprint를 검증한 뒤
**한 번만 reconcile/게시**한다. 존재/경로/index/타입이 잘못된 update는 거부한다. move index는 source 제거
뒤의 목적 siblings 기준이다. 자신 또는 자신의 하위로 move할 수 없다.

같은 atomic batch에서 present=false→true로 돌아오면 최종 identity가 같아 기존 state/lease를 유지한다.
반대로 render 없이 성공한 두 transaction으로 false→true를 수행하면 첫 commit에서 폐기하고 두 번째에서
새 generation으로 생성한다. 중간 Frame이 없어도 폐기 이력과 과거 lease 거부가 남아야 한다.
실패 batch는 앞서 적용한 title/initial/state reset까지 모두 되돌리고 generation·release·revision/journal을 보존한다.
성공 transaction마다 revision을1 증가시킨다. overflow는 mutation 없이 거부한다.

## 연구용 binding lease와 실제 native handle

Builder retained handle과 DSL/Hybrid revision·snapshot handle은 raw 유효 기간이 다르다. 이 차이를 바꾸지 않고
새 연구용 lease를 `(weak owner, structured path, captured generation)`으로 정의한다.
각 dispatch에서 owner 생존→instance/generation→effective visibility를 검사해 죽은/과거/숨긴 대상을 거부한다.
그 뒤 현재 native binding을 resolve/prepare하여 **실제 후보 callback/input 경로**로 보내고 타입 오류를 거부한다.
private count를 oracle에서 읽거나 native event를 우회해 직접 증분하는 공용 adapter는 허용하지 않는다.

lease는 raw snapshot handle을 영구 보관한 것과 다르다. 같은 instance가 reorder/prop 변경/retained hide→show를
거치면 현재 binding으로 재해석해 다시 쓸 수 있다. 현재 binding refresh가 필요하면 checkpoint record 없이
prepare할 수 있으나 mount/reconcile/initializer를 다시 실행해서는 안 된다. 실제 prepare/AST/AOT 평가 수는
기록 Frame 수와 나눠 보고한다. checkpoint Frame76개라는 이유로 prepare 수를76으로 꾸미지 않는다.
owner/세대/가시성이 실패한 lease는 먼저 거부한다. dead owner에 bad payload를 보내도 owner 거부가 우선이다.

owner 이동은 token/state/lease를 유지하고 moved-from slot 접근은 거부한다. owner 종료는 전체 subtree를
폐기한다. 같은 slot에 새 owner를 만들면 token이 달라야 하며 path와 generation 숫자가 같아도 옛 lease는 부활하지 않는다.
이번 입력은 none payload를 정상 increment, bool payload를 타입 오류로 사용한다. 범용 event/async/멀티스레드 규약은 아니다.

## 고정 40개 checkpoint·76개 action

초기 main/peer owner 각각 Panel→Group→Counter 두 branch(8 instance)를 갖고 같은 leaf key를 공유한다.
checkpoint 사이에 여러 action이 있을 수 있지만 Frame은 각 checkpoint 끝의 살아 있는 owner마다 하나씩 기록한다.

| 묶음 | 실제 규약 검사 |
|---|---|
| initial/capture/increment/reverse | owner/branch 격리와 stable path의 count/generation 유지 |
| change_props/reset_value/bad_payload | initial prop과 현재 값 분리, generation 유지 reset, 타입 오류의 무변경 |
| hide/hidden_send/show | mounted state 유지·화면/input 비활성·같은 lease 재활성 |
| atomic/renderless presence cycle | 한 commit의 유지와 두 commit 사이의 폐기를 구분 |
| failed_batch/missing_path | 중복 key/없는 경로 거부·전체 rollback·유효 lease 유지 |
| insert/reparent/retype/remount | 깊이4 subtree·새 경로/타입의 fresh state·postorder 폐기·관계없는 branch 유지 |
| structured_keys/remove_collision_one | key join이 충돌하는 두 경로와 한글 key를 분리, 한 branch 제거가 다른 상태에 영향 없음 |
| hidden_child_edit/show_hidden_child | 숨긴 동안 새 child mount·기존 initial prop 변경·숨김 해제 후 값/lease |
| reject_self_move/counter_boundary | cycle 거부와 INT64_MAX 증분 거부, 복구 뒤 정상 증분 |
| move/destroy/recreate owner | weak owner 수명·moved-from 거부·token이 다른 동일 generation의 옛 lease 거부 |
| final_unmount/final_destroy | 모든 논리적 instance 해제와 최종 수지0 |

## 기록·oracle·완료 판정

공통 expected record는 checkpoint별 action status/journal, owner token/slot/alive/revision, blueprint·cell의
전체 path/count/generation/visibility와 created/released/live, slot 상태, node/paint 전체 Frame을 포함한다.
렌더 ID는 `nested.` 뒤 각 segment의 type/key UTF-8 hex를 `:`로 잇고 segment를 `.`로 구분한 뒤 role suffix를 붙인다.
hex에는 그 구분자가 없어 `/`·`:`·Unicode를 포함한 key도 alias되지 않는다. effective-visible preorder로
x=24+depth×48, y=80+index×64의 metric/button을 기록한다. viewport1440×900·dark이며 화면 밖도 기록한다.

이번 Python oracle은 owner3개·논리적 created/released47개·reference Frame76개를 계산한다. 향후 native
기록은6경로 각각 한 새 process·76 Frame, 합계456 Frame을 계획한다. **이번 native 중첩 후보 실행은0개**다.
도메인 C++ header는 blueprint/action/transaction grouping만 담고 기대 cell/status/Frame은 넣지 않는다.
독립 C++ 입력 compile smoke는 DTO의 UTF-8·INT64/transaction 경계를 확인할 뿐 native 중첩 state 구현을 검증하지 않는다.

현재 완료 기준은 공통 identity/visibility/presence/transaction/lease 경계·기계 입력·독립 oracle·정상/부정
검사·C++ 도메인 입력 compile을 확보하는 것이다. 다음은 **Builder 중첩 state/lifecycle 구현·검증 — 착수대기**다.
그 뒤 DSL AST/AOT copy/shared와 Hybrid를 독립 구현해 source/실제 실행 경로·기록·수명 증거를 대조한다.
source/fixture/입력/hash를 고정하고 native 결과를 받을 때만 native_verified를 true로 판정할 수 있다.
메모리/시간/GPU·효과/구독·비동기·일반 layout/engine 대안·통제 작성/진단·G2/제품 state API는 후속이다.

```powershell
python tests/test_authoring_nested_state.py
python tools/authoring_nested_state.py --generate --output out/nested_state_input.hpp
python tools/authoring_nested_state.py --output out/nested-state-protocol-validation.json
```

reference 결과는 덮어쓰지 않는다. 생성 header는 내용이 같으면 다시 쓰지 않는다. SDK/경쟁 framework/전경 창 없이 검증한다.

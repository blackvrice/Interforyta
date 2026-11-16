# P2-06 컴포넌트 local state 최소 실험 규약

[고정 domain 입력](../../fixtures/authoring-local-state.json)으로 두 후보의 명시적 C++ host local state를
대조한다. Builder는 typed `State<Model>` 안에서 props와 keyed cell map을 분리한다. DSL은 Session이
소유한 Environment의 domain `items`와 private UI `left_rows`/`right_rows`를 분리하고 기존 AST/AOT
컴포넌트에 값을 전달한다. 공통으로 공유하는 것은 domain 입력·기록 DTO·oracle/실행 도구다.
상태 저장·조정 알고리즘은 후보별 구현이며 공통 Core로 승격하지 않는다.

## 상태와 수명 규칙

| 조건 | 기대 |
|---|---|
| 동일 owner, 동일 scope와 stable key | local counter 유지 |
| 반복 순서·title prop 변경 | counter와 generation 유지 |
| 같은 key, 다른 left/right scope | 독립 counter |
| 다른 owner/Session의 같은 scope/key | 독립 counter |
| 성공한 모델 갱신에서 항목 삭제/clear | 양쪽 scope의 해당 cell 폐기 |
| 같은 key 재삽입 | counter0·새 generation; 중간 render 없어도 적용 |
| 특정 scope/key 명시 reset | 해당 cell만 counter0·새 generation |
| 중복 key·없는 reset 대상·잘못된 scope | props/cell/generation·기존 prepared frame·현재 handle 보존 |
| 종료된 owner의 handle | 거부; 과거 Frame은 값으로 유지 |
| owner 이동 | 현재 handle은 이동한 owner에 연결; 이동 원본 접근 거부 |

identity는 `(scope, stable key)`의 구조다. 현재 scope는 고정 left/right, key는 비어 있지 않은
64자 이하 ASCII 영숫자/밑줄이며 domain 항목은64개 이하로 제한한다. 초기 counter는0이다.
generation은 owner 안에서 증가하며 다른 owner 사이에서 전역 유일성을 요구하지 않는다.
Builder local handle은 cell generation과 기존 retained node handle을 함께 확인한다. DSL은 기존
Session snapshot epoch/model revision을 사용한다. 따라서 재정렬 뒤의 오래된 일반 handle 정책까지
같다고 주장하지 않는다. reset/삭제/재삽입/clear 뒤 거부는 공통 계약이다.

state 폐기 시점은 **성공한 모델 갱신**이다. render 중 부수 효과나 component mount hook에 의존하지 않는다.
실패한 action은 사본에서 변경하다가 취소하므로 generation도 소비하지 않는다. 성공한 모델 갱신 뒤
render 실패까지 모델을 되돌리는 규약은 포함하지 않는다.

## 공통 21단계와 단위 검사

처음 Alpha/Beta를 좌우에 표시하고 좌/우 counter를 각각 갱신한다. reverse·title 변경·왼쪽 Alpha
reset·이전 handle 거부·Beta 삭제/재삽입·clear·Alpha 재삽입·중복 삽입/없는 reset 거부·최종 clear를
검사한다. 매 단계마다 props, scope/key/count/generation, 생성/해제/live 수와 전체 node/paint를 기록한다.
oracle은 실제 C++ 출력에서 기대값을 만들지 않는다.

Builder1개, AST copy/shared2개, AOT copy/shared2개로 총5개 새 process·105 frame이다.
후속 [Hybrid 규약](HYBRID_LOCAL_STATE_PROTOCOL.md)은 선택적인6번째 경로를 추가한다. 기존 CLI 기본5경로는
유지하며 `--include-hybrid`로 세 후보6경로·126 frame을 검사한다.
각 경로의 별도 native 단위 실행은 owner 격리·중간 render 없는 삭제/재삽입·잘못된 외부 입력·
거부 뒤 prepared frame/handle 유지·초기 빈 목록·이동·종료를 추가로 검증한다.
정상 recording의 AST는 frontend1/interpreted21, AOT는 frontend0/compiled21이어야 한다.

`created/released/live`는 **논리적 local instance 세대 수**다. heap 할당/해제나 peak memory가 아니다.
최종 clear는 created9/released9/live0이어야 한다. 실제 node instance나 DTO 사본 수로 대체하지 않는다.

```powershell
cmake -S . -B out/authoring-contract -DGUI_BUILD_CPP_BUILDER=ON -DGUI_BUILD_DECLARATIVE_DSL=ON -DGUI_BUILD_DSL_AOT=ON -DGUI_BUILD_LOCAL_STATE=ON
cmake --build out/authoring-contract --config Release --parallel 2
ctest --test-dir out/authoring-contract -C Release -R local_state --output-on-failure
python tools/authoring_local_state.py --build out/authoring-contract --output out/my-local-state-evidence
```

collector는 기존 결과 덮어쓰기를 거부하고 실제 process의 source/exe/recording/validation 해시를
묶는다. C++ domain header에는 props와 operation만 생성하며 기대 counter/generation/frame은 넣지 않는다.
AST에는 원문을 embed하고 AOT에는 기존 생성 `CompiledView` schema/action 계약을 사용한다.

## 범위

전용 DSL `state` 문법·자동 component path·중첩 scope·숨김 유지·keep-alive·effect/subscription·async·
상태 직렬화/복원·hot reload·OS input/GPU는 후속이다. DSL mutation convenience API는 고정 domain
operation registry를 사용한다. private UI rows는 현재 native host의 명시적 projection이며 일반 DSL
component 내부의 자동 상태 할당을 뜻하지 않는다. 성능/작성성 우열과 G2/최종 Core는 판정하지 않는다.

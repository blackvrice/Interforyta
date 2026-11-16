# P2-06/12 동적 목록·ID·수명 규약

등록일: **2026-11-16 · Asia/Seoul**. [입력 과제](../../fixtures/authoring-dynamic-list.json).
Builder와 DSL AST/AOT의 작은 headless 목록 과제다. source·exe·fixture hash가 연결된 새 실행을
보존하며 생산성·성능 순위, OS input/pixel/GPU 또는 G2를 판정하지 않는다.

## 같은 기능·14단계

3개 카드에서 Projects 증가 → Latency를 중간에 삽입 → reverse → Latency 증가 → Latency 삭제 →
이전 handle 거부 → 같은 ID의 새 Latency 삽입 → 이전 handle 거부 → 새 button 증가 → 전체 삭제 →
같은 ID의 새 Projects 삽입 → 이전 handle 거부 → 새 button 증가 순서다. 초기 frame 포함 14개다.
각 row는 metric과 독립 Increment button이다. 버튼은 index가 아닌 **모델 ID**를 capture한다.
기존 항목의 값은 삽입·reverse·다른 항목 삭제에도 유지된다. 삭제된 항목의 값은 버리며,
같은 ID의 새 항목은 입력의 새 title/value(7 또는 2)에서 시작한다. 별도 local UI state는 없다.

Builder는 기존 retained 엔진과 `State<vector<Card>>`를 사용한다. 재정렬 후 기존 Projects의 mount
generation은 유지되고 삭제/clear 후 같은 ID를 다시 만들면 새로운 generation이다.
생성14/파괴14/live0을 종료 후 확인한다. 이는 retained node 수이며 component 객체 수나 메모리 bytes가 아니다.

DSL은 global environment의 record collection을 transaction copy로 수정하고 frame마다 노드를 새로
평가한다. 재정렬뿐 아니라 새 snapshot/revision 뒤의 모든 이전 handle이 무효다.
DSL에는 mount generation이 없으므로 그 값을 Builder와 비교하거나 0으로 대체하지 않는다.
AST/AOT는 같은 DSL 후보의 실행 대안이다. 공통 host는 event 진행·관찰 검사용이며 모델·view·엔진은
각 후보가 구현한다. domain 입력과 recording DTO는 공유한다.

## DSL 버튼에 고정된 action 인자

`button`의 `on: "increment_card"; argument: key;`는 그 frame에서 평가한 scalar 값을 action에
전달한다. `argument`는 `on`이 있는 button에만 허용하고 등록된 C++ action 인자 타입과 검사한다.
인자는 component의 명시한 key를 받아 caller repeat scope를 암묵적으로 참조하지 않는다.
`send()`로만 전달할 수 있으며 외부 value로 bound 인자를 덮어쓰면 `E_INPUT`이다.
인자와 action 이름은 dispatch 동안 소유해 callback이 snapshot을 교체해도 수명이 유지된다.
기존 slider/input 등 외부 입력과 인자 없는 button의 동작은 유지한다.

## 합격·근거 경계

독립 Python oracle은 14개 frame의 ID·순서·값·label·bounds·paint와 fixture hash 전체를 비교한다.
세 경로의 frame도 서로 같아야 한다. native host는 실제 버튼 dispatch, live model 일치, 제거된 handle
거부3개, 경로별 identity 검사3개, owner 종료 후 거부2개를 assert한다. 중복 삽입과 없는 ID 갱신은
예외 후 모델이 그대로여야 한다. 외부 button 인자 덮어쓰기도 거부한다.
validator만 통과한 합성 JSON은 candidate 실행 증거가 아니다. fresh-process receipt와 stdout/stderr의
실제 경로 카운터 및 검사 완료 수를 함께 확인한다. source가 바뀌면 실행은 무효다.

```powershell
cmake -S . -B out/authoring-contract -DGUI_BUILD_CPP_BUILDER=ON -DGUI_BUILD_DECLARATIVE_DSL=ON -DGUI_BUILD_DSL_AOT=ON -DGUI_BUILD_COMPONENT_CHANGE=ON -DGUI_BUILD_DYNAMIC_LIST=ON
cmake --build out/authoring-contract --config Release --parallel 2
ctest --test-dir out/authoring-contract -C Release --output-on-failure --parallel 2
python tools/verify_authoring_candidate.py --executable out/authoring-contract/Release/gui_dynamic_list_builder.exe --candidate cpp-builder --dynamic-list --output out/my-dynamic-builder
python tools/verify_authoring_candidate.py --executable out/authoring-contract/Release/gui_dynamic_list_ast.exe --candidate declarative-dsl --dynamic-list --output out/my-dynamic-ast
python tools/verify_authoring_candidate.py --executable out/authoring-contract/Release/gui_dynamic_list_aot.exe --candidate declarative-dsl --variant cpp-aot --dynamic-list --output out/my-dynamic-aot
```

원시 recording의 wire case ID는 기존 DTO를 따르고 task case ID는 `p2-dynamic-list-v1`이다.
SDK/경쟁 프레임워크는 OFF이며 창을 열지 않는다. 고정 크기의 작은 목록이고 대규모 가상화,
가변 높이·동시성·local component state·모든 수명 경계·일반 목록 API의 완성을 주장하지 않는다.
편집 시간·runtime 비용을 새로 측정하지 않는다. 다음은 반복 규모에 따른 갱신·layout·recording 비용의
분리 계측이며, 정확성을 먼저 확인한 뒤 비용 비교 규약을 고정한다.

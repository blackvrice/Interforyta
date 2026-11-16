# P2-12 named component·동일 변경 C1 규약

등록일: **2026-11-16 · Asia/Seoul**. [기계 규약](../../fixtures/authoring-component-change.json).
이는 고정된 기능 변경의 정확성 과제다. 편집 시작 전의 시간·시도 기록은 없으므로 TTFA/TTM,
진단 시간 또는 생산성 비교를 산출하지 않는다. 보관 실행 전에 입력·검증 조건을 고정한다.

## DSL 재사용 경계

한 파일 안에서 `view` 앞에 `component Name(parameter: type, ...) { ... }`를 선언하고
`use Name(arguments);`로 호출한다. string/int/bool 값 인자와 중첩 호출을 지원한다.
실제 인자는 호출자의 scope에서 한 번 평가한다. 본문은 frame의 global environment와 명시한
인자만 받으므로 호출자의 repeat 변수·index·다른 component parameter를 암묵적으로 읽지 않는다.
global binding과 충돌하는 parameter는 거부한다. global 값과 collection 자체는 읽을 수 있다.

미사용 정의도 타입 검사하며 이름·중복·인자 수/타입·간접 재귀를 거부한다. 최대 호출 깊이는 32,
정적 확장은 8,192개 statement, frame 실행은 statement/반복 진입 합계 131,072회다.
기존 source/token/block/expression/repeat/node 제한도 유지한다.
반복 인스턴스 ID는 호출자가 명시하며 중복 ID는 runtime 오류다. 자동 ID namespace는 없다.

AST는 호출마다 global environment를 복사하고 본문을 해석한다. AOT는 검사한 본문을 C++에
inline expansion한다. 문법적 재사용이며 DSL 노드의 retained instance·local state 재사용을 뜻하지 않는다.
runtime 진단에는 정의 위치와 바깥→안쪽 호출 위치를 보존한다. 생성 source map에도 호출 chain을
넣되 하나의 DSL 행에 여러 native anchor가 있으면 `ambiguous`로 남긴다.
module/import, 기본 인자, record/action 인자, 일반 local component state·style 언어는 범위 밖이다.

## C1: 같은 기능 변경

Builder의 C++ `metric_card`와 DSL의 `MetricCard`를 각각 재사용한다. AST/AOT는 하나의 DSL
후보의 실행 대안이며 독립 작성 후보 세 개로 세지 않는다. 기준 과제는 17 frame을 유지한다.

| 항목 | 기준 | C1 |
|---|---|---|
| metric | Projects / Active jobs / Completed | Latency 24 추가 |
| 공통 label | `Title: value` | `Title = value` |
| layout | gap 16, wide 3/narrow 1열 | gap 20, wide 4/narrow 2열 |
| 추가 동작 | 없음 | 실제 Update latency button callback으로 24→42 |
| event | Dashboard 8 frame | 갱신 event 추가, Dashboard 9 frame |
| Settings | 9 frame | 동일한 9 frame |

추가 카드는 같은 모델 collection에 둔다. button은 ready 화면에만 표시한다. 카드 순서 변경,
800px 전환, light theme, 오류와 retry 이후에도 ID별 값·label·좌표·paint가 검증기와 일치해야 한다.
추가 C++ 검사는 reverse 후 button의 ID 기반 갱신, unmount된 handle의 거부, remount 후
옛 handle의 거부, 복구 후 42 보존을 각 구현에서 검사한다. 두 엔진의 handle 수명 규칙 자체는 다르다.

기준 recording wire case ID는 유지하되 변경 fixture hash와 18 frame으로 C1을 구별한다.
summary/validation의 task case ID는 `p2-component-change-v1`다. 기준 validator와 C1 validator를
분리해 frame·fixture 누락, stale label/value/layout과 bool/int 대체를 거부한다.

## 재현·근거

```powershell
cmake -S . -B out/authoring-contract -DGUI_BUILD_CPP_BUILDER=ON -DGUI_BUILD_DECLARATIVE_DSL=ON -DGUI_BUILD_DSL_AOT=ON -DGUI_BUILD_COMPONENT_CHANGE=ON
cmake --build out/authoring-contract --config Release --parallel 2
ctest --test-dir out/authoring-contract -C Release --output-on-failure --parallel 2
python tools/verify_authoring_candidate.py --executable out/authoring-contract/prototypes/cpp-builder/Release/gui_component_change_builder.exe --candidate cpp-builder --component-change --output out/my-c1-builder
python tools/verify_authoring_candidate.py --executable out/authoring-contract/prototypes/declarative-dsl/Release/gui_component_change_ast.exe --candidate declarative-dsl --component-change --output out/my-c1-ast
python tools/verify_authoring_candidate.py --executable out/authoring-contract/prototypes/declarative-dsl/Release/gui_component_change_aot.exe --candidate declarative-dsl --variant cpp-aot --component-change --output out/my-c1-aot
```

SDK/경쟁 프레임워크를 켜지 않는 headless Release 실행이다. 각 경로의 기준17/C1 18 frame을
fresh process로 남기고 source manifest·실제 exe/fixture/recording SHA-256·실행 경로 카운터를 대조한다.
configure/build/CTest와 원시 stdout/stderr를 보존한다. process 경과 시간은 성능 비교에 쓰지 않는다.
OS input/IME/접근성, 픽셀/GPU, 통제 생산성·성능 비교, G2와 최종 Core/문법 선정은 후속이다.

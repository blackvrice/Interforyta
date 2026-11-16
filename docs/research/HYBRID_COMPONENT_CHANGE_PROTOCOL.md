# P2-12 Hybrid C1 component 변경 규약

기존 [C1 입력](../../fixtures/authoring-component-change.json)과 [독립 oracle](../../tools/authoring_component_change.py)을
후보 C에도 적용한다. Builder와 DSL의 엔진을 재사용하지 않고 Hybrid의 C++ composition과 외부 style을 수정한다.
새 작성 시간/생산성 측정을 사후 추정하지 않는다.

## 동일 기능 변경

| 요구 | Hybrid 구현 경계 |
|---|---|
| Latency24 카드 추가 | C++ domain 초기화에서 id/title/초기값을 추가, 기존 `metric_card` 재사용 |
| `Title = value` | C++ component 표시 형식, Settings는 기존9단계 유지 |
| gap20·넓은4열/좁은2열 | 외부 [component_change.gstyle](../../prototypes/hybrid-cpp-style/component_change.gstyle) |
| 실제 Update latency 버튼24→42 | C++ callback이 stable ID를 찾아 domain 값 변경, 외부 인자 거부 |
| 버튼 좌표24/500/180/32 | 외부 `dashboard_update_x/y/width/height` metric |
| reverse/resize/theme/error/Retry 뒤 값 유지 | 기존 transactional model·snapshot event 수명 사용 |

`GUI_BUILD_HYBRID=ON`과 `GUI_BUILD_COMPONENT_CHANGE=ON`으로 `gui_component_change_hybrid`를 만든다.
같은 `main.cpp`가 profile에 따라 domain event·기대 frame 수·기본 외부 파일을 선택한다.
기존17단계 실행은 `default.gstyle`, C1의18단계는 `component_change.gstyle`을 실행 시 읽는다.
공통 domain 입력에는 과제 데이터/요구가 있고, oracle frame은 넣지 않는다.

## 스타일 호환과 검증

style 언어는 기존 필수 metric을 유지하고 버튼 metric4개를 이름/범위 검사하는 선택 필드로 추가한다.
baseline 파일에는 새 필드가 없어도 된다. C1 composition의 preflight는4개 모두를 요구한다.
필드 없는 baseline style을 C1에 다시 읽으면 `E_STYLE_LAYOUT`으로 거부하며 이전 Sheet/revision/frame/handle을 유지한다.
누락 field는 preflight 진단이므로 file:1:1과 구체적인 metric 이름을 사용한다. 원문 key 위치를 꾸며내지 않는다.
width/height0은 parser의 `E_STYLE_RANGE`다.

native 추가 검사는 유효 style에서 버튼 x32/width200 변경 → 이전 handle 거부·prepare 요구 → 새 버튼
geometry와 Latency42 유지 → 주석만 다른 동일 선언의 handle 유지 → 원본 복구를 확인한다.
잘못된 외부 payload·대상 ID가 사라진 callback은 model/prepared frame을 바꾸지 않아야 한다.
초기 Frame은 style/model 갱신 후에도 Latency24와 기존 geometry를 소유해야 한다.

## 공통 실행과 판정

기존 component 수명 검사를 Builder/DSL AST/AOT/Hybrid에 적용한다. reverse 뒤 ID 기반 갱신,
오류 화면의 unmount·Retry 뒤 복구와 과거 handle 거부를 같은 검사로 확인한다.
collector는 C1의18 frame·실제 Hybrid frame/style 카운터·fixture/source/exe/recording hash를 대조한다.
baseline17 카운터로 C1 기록을 제출하면 거부한다. 후속 [dynamic-list](HYBRID_DYNAMIC_LIST_PROTOCOL.md)는
별도 과제로 지원하며 Hybrid의 DSL variant와 C1/dynamic 동시 요청은 거부한다.

```powershell
cmake -S . -B out/authoring-contract -DGUI_BUILD_HYBRID=ON -DGUI_BUILD_COMPONENT_CHANGE=ON
cmake --build out/authoring-contract --config Release --parallel 2
ctest --test-dir out/authoring-contract -C Release -R "component_change_hybrid|hybrid_component_style" --output-on-failure
python tools/verify_authoring_candidate.py --executable out/authoring-contract/prototypes/hybrid-cpp-style/Release/gui_component_change_hybrid.exe --candidate hybrid-cpp-style --component-change --output out/my-hybrid-c1
```

이번 범위는 headless 기능 변경·스타일/수명 정확성이다. 동적 목록·일반 local state·작성/디버깅 시간·
성능 우열·OS input/GPU·G2/최종 Core 선택은 별도다.

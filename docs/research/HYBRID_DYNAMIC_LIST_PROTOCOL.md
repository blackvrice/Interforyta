# P2-06/12 Hybrid 동적 목록 규약

기존 [동적 목록14단계](../../fixtures/authoring-dynamic-list.json)를 후보 C에도 적용한다.
Hybrid의 typed `DynamicModel`·독립 C++ composition/transactional View와
[외부 dynamic_list.gstyle](../../prototypes/hybrid-cpp-style/dynamic_list.gstyle)을 사용한다.
다른 후보의 state/layout 엔진은 공유하지 않으며 domain 입력·recording DTO·oracle/실행 검사를 공유한다.

## 구조·갱신·event

행 component가 stable ID로 metric/button을 생성하고 callback은 해당 ID를 찾아 값을 증가시킨다.
모델 사본에서 insert/erase/reverse/clear와 타입/범위/중복 검사를 끝낸 뒤 commit한다.
외부 button 인자, 없는 대상, 중복 ID, 음수 값·잘못된 index, overflow는 이전 모델을 바꾸지 않는다.
빈 초기 목록도 지원한다. node4096개 상한에 맞춰 domain 행은2047개 이하로 제한한다.
이는 가상화나 실제 보이는 행 수 제한이 아니다.

Hybrid handle은 기존 snapshot epoch·model revision·style revision을 검사한다. 구조 변경 후 예전
handle은 거부하며 새 frame의 handle을 받아야 한다. 삭제/재삽입 사이 render가 없어도 이전 event는
새 항목을 바꿀 수 없다. Builder의 retained generation 유효 기간과 동일하다고 주장하지 않는다.
Frame은 값을 소유하고 owner 이동은 현재 handle을 유지하며 종료 후 handle은 거부한다.

## 외부 스타일

행과 title의 x/y·크기·간격은 기존 margin/line_height와 선택 metric7개로 지정한다.
dynamic_title_width, dynamic_row_y/pitch/width/height, dynamic_button_x/width가 해당한다.
언어 차원에서는 선택 필드지만 동적 목록 preflight는 모두를 요구한다.
등록된14단계의 구조적 모양(최대4행·빈 목록·재삽입)을 validate한 뒤 새 style을 반영한다.
임의 viewport·가변 큰 목록의 모든 geometry를 사전 증명하는 규약은 아니다.

필수 field가 없는 baseline style은 `E_STYLE_LAYOUT`으로 거부하고 마지막 정상 Sheet/revision/frame/
handle을 유지한다. preflight 진단은 원문 key 위치를 꾸며내지 않고 file:1:1과 metric 이름을 쓴다.
row pitch0은 `E_STYLE_RANGE`, 등록된 모양에서 범위를 벗어나는 y는 `E_STYLE_LAYOUT`이다.
유효 row width600→640 변경은 이전 handle/prepared frame을 무효화한다. 다시 prepare한 뒤 geometry만
변하고 값은 유지돼야 한다. 동일 선언의 주석 변경은 revision을 유지하고 원본 복구도 지원한다.

## 공통 판정과 추가 검사

`gui_dynamic_list_hybrid`가 기존 common host의14단계를 실행한다. 전체 node/paint·값·순서·배치를
독립 oracle과 대조하고, 실제 stale3/identity3/teardown2/invalid mutation2/외부 인자 거부1을 요구한다.
Hybrid의 frame14와 style 읽기1회/성공1회/revision1을 실제 View/Styles에서 확인한다.
frontend/interpreted/compiled 카운터0은 DSL 실행이 없다는 뜻이며 style parser 실행이 없다는 뜻이 아니다.
retained instance allocation은 계측하지 않아 created/destroyed/live는 null이다.

별도 native 검사에서 중간 render 없는 삭제/재삽입·clear, 실패 뒤 prepared frame/current handle 유지,
잘못된 초기 모델·빈 초기 목록·overflow·row 상한·이동/종료·외부 style 실패/변경/복구·Frame 소유를 검사한다.
이 별도 검사 frame을 정상 recording14 frame에 중복 합산하지 않는다.

```powershell
cmake -S . -B out/authoring-contract -DGUI_BUILD_HYBRID=ON -DGUI_BUILD_DYNAMIC_LIST=ON
cmake --build out/authoring-contract --config Release --parallel 2
ctest --test-dir out/authoring-contract -C Release -R "hybrid_dynamic|dynamic_list_hybrid" --output-on-failure
python tools/verify_authoring_candidate.py --executable out/authoring-contract/Release/gui_dynamic_list_hybrid.exe --candidate hybrid-cpp-style --dynamic-list --output out/my-hybrid-dynamic
```

collector는 baseline/C1/dynamic을 구분하고 실제 mode/frame/style·수명 카운터와 source/exe/fixture/
recording/validation 해시를 연결한다. Hybrid에 DSL variant를 붙이거나 C1/dynamic을 동시에 요청하면 거부한다.
이 작은 목록의 정확성으로 대규모 virtualization·local component state·작성/비용 우열·OS input/GPU나
G2/최종 Core를 판정하지 않는다.

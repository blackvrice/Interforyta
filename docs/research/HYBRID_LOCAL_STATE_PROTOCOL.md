# P2-06/12 Hybrid host local state 규약

[기존21단계](../../fixtures/authoring-local-state.json)를 세 번째 독립 후보에도 적용한다.
Hybrid의 transactional `View<LocalModel>` 안에서 domain props와 private typed cell vector를 분리한다.
cell identity는 `(scope,key)`이며 전용 DSL state 문법이나 최종 Core API를 채택한 것은 아니다.
다른 후보의 저장/조정 알고리즘은 공유하지 않고 domain DTO·입력·oracle/검사 host만 공유한다.

## 상태 유지·폐기와 검증

- 같은 owner/scope/key는 재정렬·title prop 변경에도 count/generation을 유지한다.
- 같은 key라도 left/right와 별도 owner 사이에서는 count를 공유하지 않는다.
- 성공한 props 갱신에서 사라진 cell을 폐기한다. 중간 render 없이 삭제/재삽입해도 새 count0/generation이다.
- 특정 scope/key reset은 그 cell만 count0/새 generation으로 바꾸고 다른 scope는 유지한다.
- 실패한 갱신은 props/cell/created/released와 model revision을 보존한다. 기존 prepared frame/handle도 유지한다.
- event는 snapshot epoch/model/style revision을 확인하고 C++ callback도 scope/key/generation을 대조한다.

model 검사는 key 형식·중복/UTF-8 title·두 scope의 완전한 cell 구성·유일한 generation·비음수 count와
`created - released = live`를 요구한다. count/generation overflow도 commit 전에 거부한다.
props는64개 이하, key는1~64자의 ASCII 영숫자/밑줄이다.
created/released/live는 **논리적 instance 세대 수**이며 heap allocation/메모리 계측값이 아니다.
정상21단계의 마지막 clear는 created9/released9/live0이어야 한다.

## 외부 스타일

[local_state.gstyle](../../prototypes/hybrid-cpp-style/local_state.gstyle)의 선택 metric8개로 좌우 x,
row y/pitch, counter width/height, button offset/width를 지정한다. button 높이는 기존 line_height다.
언어에서는 선택 필드지만 이 composition의 preflight는8개 모두를 요구한다.
등록된 구조·reset/삭제/삽입/clear 모양을 사전 확인한 뒤 style을 교체한다.
임의 큰 데이터·viewport·중첩 component 전체를 사전 보증하지 않는다.

필드 누락·pitch0·범위 밖 좌표는 마지막 정상 style/state/frame을 유지하며 거부한다.
right x744→768/counter width400→420의 정상 reload에서는 예전 handle/prepared frame을 무효화하고
새 prepare 뒤 geometry만 바꾼다. cell 값·generation/통계는 유지한다.
같은 선언의 주석 변경은 revision/handle을 유지하고 원본 style 복구·과거 Frame 소유도 확인한다.

## 실행 경로와 호환

공통 host의 Builder/AST copy/shared/AOT copy/shared/Hybrid6개 새 process는 각각21 frame을 기록한다.
props·scope/key/count/generation·논리 통계·node/paint 전체가 같아야 한다. 별도 native 공통 수명 검사와
Hybrid style/accounting/overflow 검사를 CTest에 등록한다. 추가 검사 내부 frame은126 frame에 합산하지 않는다.
Hybrid는 `snapshot-style` 정책과 실제 native_frames21/style 읽기1회·성공1회·revision1을 보고한다.
DSL 카운터0은 style parser 실행이 없다는 의미가 아니다.

기존 CLI는 기본5경로를 유지한다. `--include-hybrid`는6번째 경로를 필수로 요구하며 누락된 exe를
자동 제외하지 않는다. CMake는 Hybrid target이 있는 경우 이 옵션을 등록한다.
생성 입력/원문은 성공 stamp와 content를 분리해, 입력 bytes가 같을 때에도 command 의존성은 처리하고
이후 무변경 빌드에서 generator·native object/exe가 불필요하게 갱신되지 않게 한다.

```powershell
cmake -S . -B out/authoring-contract -DGUI_BUILD_CPP_BUILDER=ON -DGUI_BUILD_DECLARATIVE_DSL=ON -DGUI_BUILD_DSL_AOT=ON -DGUI_BUILD_HYBRID=ON -DGUI_BUILD_LOCAL_STATE=ON
cmake --build out/authoring-contract --config Release --parallel 2
ctest --test-dir out/authoring-contract -C Release -R "local_state|hybrid_local" --output-on-failure
python tools/authoring_local_state.py --build out/authoring-contract --include-hybrid --output out/my-hybrid-local
```

검사는 두 scope의 native host counter pilot이다. 일반 중첩 path·숨김/keep-alive·effect/subscription·
async·persistence·hot reload state migration·OS input/GPU·성능/작성성 우열·G2/최종 Core 선택은 별도다.

# P2-06/12 공유 scope 경계·기본 정책 승격 규약

등록일: **2026-11-16 · Asia/Seoul**. [과제 규약](../../fixtures/dsl-scope-boundary.json).
후속 [명시적 schema](DSL_EXPLICIT_SCHEMA_PROTOCOL.md)는 초기 빈 목록을 지원한다. 이 문서의
빈 초기 입력 거부는 기존 추론 생성자에 대한 호환성 검사다.
기존 [공유 대안 결과](DSL_SCOPE_REPORT.md)에 이어 중첩 반복·다중 collection·빈 목록·오류/복구를
검증한다. 합격 시 연구용 CMake DSL target의 기본 정책을 shared로 바꾸고 copy 되돌림을 남긴다.
G2·최종 Core/문법 선정·일반 플랫폼/비동기 수명 검증을 뜻하지 않는다.

## 입력·동등성

`groups`와 `items`의 두 collection에서 group repeat→Group component 내부 item repeat→Cell
component를 실행한다. 명시한 group/item 인자로 ID·text·값·위치를 만들고 각 button은 item ID를
소유한다. 하나의 item을 갱신하면 해당 item을 표시하는 모든 group의 값이 바뀌어야 한다.
같은 이름의 index는 각 component의 새 lexical scope에 속하며 caller의 index를 암묵적으로 읽지 않는다.

17개 event 중 성공 frame12개다. 초기·값 갱신·양쪽 순서 반전, items 비우기/새 항목 채우기,
stale handle 거부, groups 비우기/새 항목 채우기, action 중간 예외와 rollback, 유효 handle 재사용,
산술 overflow·중복 ID·width0 오류와 각각의 복구, owner 종료 후 거부를 수행한다.

실패한 action은 값99를 복사본에 쓴 뒤 예외를 낸다. live model·snapshot이 그대로이고 기존 handle이
여전히 올바른 item을 갱신해야 한다. 반대로 action이 commit된 뒤 frame 평가에 실패하면
stale snapshot 읽기와 이전 handle을 거부하고, 별도로 보관한 이전 Frame 복사본은 유지해야 한다.
복구 후에는 모든 ID·순서·bounds·text·값·paint가 oracle과 다시 일치해야 한다.

overflow/중복 ID는 정의 위치와 Group→Cell 두 호출 위치를, viewport 오류는 원래 파일1:1을 보존한다.
Python은 DSL 원문의 고유 anchor로 위치를 구해 native 진단과 비교한다. native가 내는 기대 위치나
완료 count만을 정답으로 삼지 않는다. AST/AOT×copy/shared/default의 6개 새 process를 비교한다.
각12 frame/17 step/렌더 오류3개이며 합계72 frame/102 step/기대 렌더 오류18개다.

## 기본 선택과 되돌림

`GUI_DSL_USE_SHARED_SCOPES=ON`이 CMake 기본값이다. `gui_declarative_dsl` interface target은
`GUI_DSL_DEFAULT_SHARED_SCOPES`를 전파한다. 명시적 `GUI_DSL_COPY_SCOPES` 또는
`GUI_DSL_SHARED_SCOPES`가 이 기본값보다 우선하며 둘을 동시에 지정하면 compile-time 거부한다.
CMake target 없이 header만 쓰는 경우의 fallback은 copy이며 이 프로젝트의 public 안정 API는 아니다.

별도 새 build directory에서 OFF로 구성해 default AST/AOT만 다시 빌드하고 같은 과제24 frame을
copy 정책으로 재검증한다. ON build를 덮어쓰지 않는다. 이전 v1 scope 실험 자료는 해당 commit에
보존하고 현재 비교 규약 v2는 기본 shared·명시적 copy 대조를 구별한다.

```powershell
cmake -S . -B out/authoring-contract -DGUI_BUILD_CPP_BUILDER=ON -DGUI_BUILD_DECLARATIVE_DSL=ON -DGUI_BUILD_DSL_AOT=ON -DGUI_BUILD_COMPONENT_CHANGE=ON -DGUI_BUILD_DYNAMIC_LIST=ON -DGUI_BUILD_DSL_SCOPE_STUDY=ON -DGUI_DSL_USE_SHARED_SCOPES=ON
cmake --build out/authoring-contract --config Release --parallel 2
ctest --test-dir out/authoring-contract -C Release --output-on-failure --parallel 2
python tools/verify_dsl_scope_boundary.py --build out/authoring-contract --output out/my-boundary
cmake -S . -B out/scope-copy-fallback -DGUI_BUILD_DECLARATIVE_DSL=ON -DGUI_BUILD_DSL_AOT=ON -DGUI_BUILD_DYNAMIC_LIST=ON -DGUI_BUILD_DSL_SCOPE_STUDY=ON -DGUI_DSL_USE_SHARED_SCOPES=OFF
cmake --build out/scope-copy-fallback --config Release --target gui_scope_boundary_ast_default gui_scope_boundary_aot_default --parallel 2
python tools/verify_dsl_scope_boundary.py --build out/scope-copy-fallback --default-only --expected-default copy-environment --output out/my-boundary-copy
```

source/exe/fixture·DSL 원문 hash와 새 process receipt, full recording, 실행 경로 카운터를 대조한다.
성능을 새로 재측정하지 않는다. 처음부터 빈 collection은 schema 추론이 불가능해 기존 API가 거부한다는
한계도 negative 검사한다. 초기 유효 schema 뒤의 빈 목록은 지원한다. 이 과제는 동기 수명에 한정되며
sanitizer·allocation failure·동시성·OS input/IME/접근성·픽셀/GPU·local component state는 후속이다.

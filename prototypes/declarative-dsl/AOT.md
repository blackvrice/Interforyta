# DSL 실행 대안: 생성된 C++ 함수

현재 일반 AOT factory는 생성 `CompiledView`로 schema/action 타입을 실행과 연결한다.
[생성 스키마 계약](../../docs/research/DSL_AOT_BINDING_PROTOCOL.md)에서 새 API와 거부 경계를 설명한다.
[생성 계약 변경·복구 검사](../../docs/research/DSL_AOT_REGENERATION_PROTOCOL.md)는 별도 source snapshot의
실제 증분 빌드에서 schema/action 변경 전파, 무변경 재컴파일 방지와 오류 뒤 정상 복구를 확인한다.

`GUI_BUILD_DSL_AOT=ON`으로 native frontend와 AOT target을 켠다.

```powershell
cmake -S . -B out/authoring-contract -DGUI_BUILD_DECLARATIVE_DSL=ON -DGUI_BUILD_DSL_AOT=ON
cmake --build out/authoring-contract --config Release --parallel 2
ctest --test-dir out/authoring-contract -C Release -R dsl_aot --output-on-failure
python tools/verify_authoring_candidate.py --executable out/authoring-contract/prototypes/declarative-dsl/Release/gui_authoring_dsl_aot.exe --candidate declarative-dsl --variant cpp-aot --output out/my-aot-run
```

[codegen.cpp](codegen.cpp)는 기존 lexer/parser/type checker로 `.gui`를 확인하고 각 expression,
when, repeat, node를 C++ 함수에 내보낸다. [aot_runtime.hpp](aot_runtime.hpp)는 값 조회·산술/layout 검사와
paint 기록 primitive다. 런타임에 AST를 복원하거나 순회하지 않는다. generated file은 `out/`에 두며
고정 fixture의 node/paint oracle을 생성하지 않는다. 데이터 변경은 같은 함수가 새 environment를 읽어 처리한다.

[execution.hpp](execution.hpp)의 factory가 native 함수와 일반 Session을 연결한다.
[host.hpp](host.hpp)의 같은 domain event/assertion/기록 코드를 AST/AOT가 함께 실행한다.
모델·action·schema·event epoch 규칙은 공통이고 평가 경로만 다르다. AOT를 세 번째 독립 작성 후보로 세지 않는다.

실행 파일의 stdout은 기존 candidate recording이다. stderr의 `dsl_execution`은 실제 frontend와
frame 경로 카운터다. collector는 선언한 variant와 카운터가 다르면 실패한다.
renderer가 내는 논리 기록, Session 생성/해제, UTF-8/수명 검증은 유지한다.

생성된 함수는 여전히 generic Value, map lookup, 모델/scope/DTO 복사를 사용한다. unboxed 타입 특화,
증분 갱신, source map을 통한 C++ compiler 오류의 DSL 위치 변환은 미구현이다.
생성기는 현재 host에서 실행하는 도구이며 cross-compile 시 host-tool 분리는 후속이다.
source embedded 선언과 frontend 정의가 header에 있어 runtime 경로 검증만으로 binary에서 모든 parser
문자열/코드가 제거됐다고 주장하지 않는다. 배포 크기는 실제 파일 bytes로 확인한다.
[측정 구간·한계](../../docs/research/DSL_AOT_PROTOCOL.md)
후속 [source mapping·증분 입력 분리](DIAGNOSTICS.md)에서 compiler 진단 연결과 불필요한 embed 의존을 보완했다.

# P2-04 AOT 생성 스키마·실행 계약 규약

등록일: **2026-11-16 · Asia/Seoul**. [기계 규약](../../fixtures/dsl-aot-contract.json).
생성된 native 함수가 기대하는 타입과 caller의 선언이 달라도 초기 빈 목록에서는 드러나지 않을 수 있다.
같은 생성물에 renderer와 schema/action metadata를 묶어 Session 생성 때 검사한다.

## 생성물과 API

각 `render_NAME`에 대응하는 `compiled_NAME()` factory를 생성한다. 반환하는 `CompiledView`는
version1, 원문 file/workload, scalar/collection schema, 참조하는 action 인자 타입과 renderer를 소유한다.
metadata는 이미 frontend가 검사한 schema와 action registry에서 결정적으로 생성한다. 전체 domain
schema를 포함하며 action은 view/모든 component 정의의 on에서 참조한 이름을 보수적으로 포함한다.
schema/action metadata에 UI frame oracle이나 초기 record 데이터는 넣지 않는다.

```cpp
Session view(generated::compiled_empty_schema(), environment, actions);
// 별도 선언을 유지하는 caller는 생성 schema와 정확히 일치해야 한다.
Session checked(generated::compiled_empty_schema(), environment, declared_schema, actions);
```

metadata getter는 const이고 Session은 schema/renderer/actions의 소유권을 갖는다. 별도 file/workload를
중복 전달하지 않는다. version·file/workload 이름·renderer 존재, 제공한 선언의 정확한 key/type,
참조 action의 존재·인자 타입·callback 존재를 검사한다. 불일치는 `E_CONTRACT`와 metadata/선언 경로다.
그 뒤 초기 환경은 생성 schema로 기존 `E_TYPE` 검사를 적용한다. renderer를 호출하거나 frame을
평가하기 전에 모두 끝나야 한다. 아직 쓰지 않은 별도 action은 registry에 있어도 허용한다.

Settings/Dashboard/C1, dynamic list, 빈 목록·공유 경계의 일반 AOT 실행은 생성 factory로 이행한다.
dynamic list의 AST 경로에도 명시적인 collection schema를 적용해 두 경로 모두 초기 빈 cards를
처리하도록 맞춘다. 기존 raw renderer 생성자는 고급/호환 경로로 남고 caller가 선언과 함수를 맞춰야 한다.
임의의 C++가 위조한 descriptor·잘못된 callback 구현까지 증명하는 장치나 암호학적 source 인증은 아니다.
원문 변경이 schema를 유지하면 그것만으로 stale UI code를 탐지하지 않는다.

## 부정 검사와 정상 흐름

비어 있는 entries/tags 환경에서 다음15개 계약 오류를 주입한다: record field 타입·누락·추가,
collection 누락·추가, scalar 타입·누락·추가, action 누락·타입·빈 callback, metadata version·빈 file·
빈 workload·빈 renderer. 별도로 잘못된 초기 record1개는 `E_TYPE`으로 거부한다.
guarded renderer의 실제 호출 수가 각 거부에서0이어야 한다. metadata file 자체가 없으면 진단에
원문 파일명을 만들어 넣지 않는다. 데이터/계약 진단의1:1은 입력 오류 위치이며 DSL expression 위치가 아니다.

정상 흐름은 초기 빈 목록 → entries 채우기 → 실제 Alpha button 갱신 → 모두 비우기의4 frame이다.
caller의 선언/registry를 지운 뒤에도 Session이 동작하고, 종료 후 옛 handle을 거부하며 과거 Frame이
유지돼야 한다. frontend0/native4와 renderer 호출4회를 확인한다.

copy/shared/default의 **새 process3개·성공12 frame**, 계약 거부45개·초기 데이터 거부3개를 기록한다.
Python oracle은 모든 frame·진단 문자열/경로·version·정책·거부 호출0회·소유권·native 카운터를 대조한다.
기존 초기 빈 목록66 frame, 복구 경계72 frame, 기준17/C1 18/동적14의98 frame 회귀도 유지한다.

```powershell
cmake -S . -B out/authoring-contract -DGUI_BUILD_CPP_BUILDER=ON -DGUI_BUILD_DECLARATIVE_DSL=ON -DGUI_BUILD_DSL_AOT=ON -DGUI_BUILD_COMPONENT_CHANGE=ON -DGUI_BUILD_DYNAMIC_LIST=ON -DGUI_BUILD_DSL_SCOPE_STUDY=ON -DGUI_DSL_USE_SHARED_SCOPES=ON
cmake --build out/authoring-contract --config Release --parallel 2
ctest --test-dir out/authoring-contract -C Release --output-on-failure --parallel 2
python tools/verify_dsl_aot_binding.py --build out/authoring-contract --output out/my-aot-binding
```

고정한 source commit/manifest, 실제 exe·프로토콜·생성 header/map과 recording/validation hash를 연결한다.
SDK·경쟁 프레임워크는 OFF이며 창을 띄우지 않는다. 성능을 새로 측정하지 않는다. ABI 안정성·schema
migration·union/nullable·비동기/스레드 수명·OS input/IME/접근성·픽셀/GPU·최종 Core/문법 선정은 후속이다.

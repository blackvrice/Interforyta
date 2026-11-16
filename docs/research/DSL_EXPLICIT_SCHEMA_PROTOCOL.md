# P2-03/06 명시적 스키마·초기 빈 목록 규약

등록일: **2026-11-16 · Asia/Seoul**. [기계 규약](../../fixtures/dsl-explicit-schema.json).
초기 record에서만 schema를 추론하던 Session에 선언된 schema를 받는 생성 경로를 추가한다.
초기 빈 목록의 타입을 가짜 record로 보충하거나 첫 데이터 도착 때까지 검사를 미루지 않는다.

## API와 데이터 계약

```cpp
Schema schema;
// scalar bindings도 Environment와 일치하도록 선언한다.
schema.values = {{"dark", Type::boolean}, {"width", Type::integer}, {"height", Type::integer}};
schema.collections["entries"] = {{"id", Type::string}, {"title", Type::string}, {"value", Type::integer}};
// palette 등 실제 view가 사용하는 모든 binding도 schema.values에 포함해야 한다.
Session ast(source, file, environment, schema, actions);
Session aot(file, workload, environment, schema, actions, renderer);
```

실제 예제 [empty_schema.hpp](../../prototypes/declarative-dsl/empty_schema.hpp)는 0개 entries/tags에서
시작한다. scalar는 현재 존재하는 값에서 타입을 가져오고 서로 다른 두 record schema를 명시한다.
metadata를 만드는 데 dummy record를 사용하지 않는다. schema는 Session이 값을 소유하므로 caller의
선언 변경·이동/종료에 의존하지 않는다. 기존 생성자와 `schema_of`는 초기 빈 collection을 계속 거부한다.
새 overload를 사용해야 한다.

AST는 선언을 이용해 빈 목록일 때도 binding/component 인자를 정적으로 검사한다. AOT frontend도
같은 authored declaration을 읽어 C++를 생성하며 runtime Session이 같은 선언으로 초기 데이터를 검사한다.
일반 caller-provided native renderer는 선언과 일치해야 한다. 임의의 C++ renderer가 다른 타입을
가정하는 경우까지 자동으로 증명하거나 runtime reflection으로 막는 API는 아니다.

지원 타입은 int64/string/bool/null이다. 선언의 빈 이름·잘못된 Type enum을 거부한다. collection의
빈 field map은 유효한 0-field record schema이며 record 수0개와 구분한다. 그 경우의 기존 추론도
collection 이름을 유지하도록 수정한다.

초기 데이터와 action 후 복사본에 동일한 구조 검사를 적용한다. 필요한 scalar/collection/record field의
누락·타입 차이와 선언에 없는 추가 key를 모두 거부한다. 이는 기존 inferred Session에도 적용해
action이 미선언 scalar/collection을 몰래 추가하던 동작을 제한한다. schema 확장은 명시적인 새 Session의
선언으로 처리하며 live schema migration은 범위 밖이다.

진단은 `E_TYPE`와 모델 경로를 제공한다. 예: `schema mismatch at collections.entries[0].value: expected int`.
위치는 데이터 오류의 파일1:1이며 해당 데이터를 만든 C++ 코드나 DSL expression의 위치로 오인하지 않는다.
갱신 검사에 실패하면 live model·revision·snapshot이 유지되고 기존 유효 handle도 사용할 수 있어야 한다.

## 같은 실행 과제

처음에 entries/tags 모두0개 → entries2개 채우기 → tags1개 채우기 → Alpha button 갱신 →
잘못된 record 타입 거부 → 기존 handle로 다시 갱신 → 누락/추가 field·collection·scalar 거부 →
entries 비우기/옛 handle 거부 → Gamma로 새 목록 채우기/갱신 → 두 목록 다시 비우기 → owner 종료다.
20 step에 성공11 frame·거부 갱신8개·teardown1개를 남긴다.

AST/AOT×명시적 copy/shared/default의 **6개 새 process**, 성공66 frame·거부 갱신48개가 필요하다.
Python oracle은 전체 ID·값·text·순서·좌표·paint와 진단 경로·rollback·schema 소유권·실행 카운터를
검사한다. native host가 보고한 frame/count만으로 성공 처리하지 않는다.
별도 C++ unit 검사는 초기 모델/선언 오류, 빈 상태에서 AST 타입 검사, schema 소유·Session 이동,
0-field record를 두 정책에서 확인한다. 기존17/C1 18/동적14·공유 복구12 frame 회귀도 유지한다.

```powershell
cmake -S . -B out/authoring-contract -DGUI_BUILD_CPP_BUILDER=ON -DGUI_BUILD_DECLARATIVE_DSL=ON -DGUI_BUILD_DSL_AOT=ON -DGUI_BUILD_COMPONENT_CHANGE=ON -DGUI_BUILD_DYNAMIC_LIST=ON -DGUI_BUILD_DSL_SCOPE_STUDY=ON -DGUI_DSL_USE_SHARED_SCOPES=ON
cmake --build out/authoring-contract --config Release --parallel 2
ctest --test-dir out/authoring-contract -C Release --output-on-failure --parallel 2
python tools/verify_dsl_explicit_schema.py --build out/authoring-contract --output out/my-empty-schema
```

source/exe/fixture/DSL 원문 hash와 process receipt·원시 recording·validation을 연결한다. SDK/경쟁
프레임워크는 OFF이며 창을 띄우지 않는다. 성능을 새로 측정하지 않는다. nullable/union field, schema
migration·역직렬화·async load/dispatch·동시성·OS 입력/IME/접근성·픽셀/GPU·최종 Core/문법 선정은 후속이다.

# P2-03/06 명시적 스키마·초기 빈 목록 결과

실행일: **2026-11-16 · Asia/Seoul**. 구현 소스: `a87a653`.
**명시적 Schema를 받는 Session 생성자로 처음부터 빈 collection을 지원**한다.
전체 **CTest 52개·Python 213개**, 별도 새 실행18개·성공 **236 frame**이 통과했다.
[규약·API 예제](DSL_EXPLICIT_SCHEMA_PROTOCOL.md) · [출처 감사](../../benchmarks/results/authoring-prototypes/2026-11-16/schema-audit-01.json)

## 구현한 계약

AST 생성자는 `(source, file, environment, schema, actions)`, AOT 생성자는
`(file, workload, environment, schema, actions, renderer)`를 받는다.
초기 entries/tags가 모두0개여도 record field 타입을 미리 선언해 binding/component를 검사한다.
native frontend도 같은 authored declaration을 사용한다. dummy record나 첫 데이터 도착을 기다리는
타입 검사를 사용하지 않는다. declaration은 Session이 값을 소유해 caller가 선언을 지워도 유지된다.
[실제 metadata·domain 예제](../../prototypes/declarative-dsl/empty_schema.hpp) ·
[검증 DSL](../../prototypes/declarative-dsl/empty_schema.gui)

초기 환경과 action 후 복사본을 같은 검증기로 확인한다. 선언의 잘못된 enum·빈 이름, 필요한 scalar/
collection/record field의 누락·타입 차이와 미선언 추가 key를 거부한다.
진단은 `E_TYPE`와 `collections.entries[0].value` 같은 경로를 제공한다. 파일1:1은 데이터 오류의
등록 위치이며 C++ 데이터 생성 코드나 DSL expression의 위치를 찾았다는 뜻은 아니다.

기존 inferred Session에도 갱신 시 동일한 정확한 shape 검사를 적용했다. 이전에 허용하던 미선언
scalar/collection 추가도 이제 거부한다. schema를 확장하려면 새 선언으로 Session을 구성해야 한다.
기존 추론 생성자와 `schema_of`에는 여전히 초기 record가 필요하다. 또한 0-field record를 추론할 때
collection 이름이 빠지던 문제를 수정해 `{}` record와 record0개를 구별한다.

## 빈 목록·거부·복구 결과

AST/AOT×명시적 copy/shared/default의 **6개 새 process**에서 성공66 frame·120 step을 대조했다.
처음 두 collection은 비어 root만 출력했다. entries2개와 tags1개를 채운 뒤 실제 Alpha button으로
값을1→2로 바꿨다. 부정 갱신 뒤에도 이전 유효 handle로2→3을 갱신했다.
entries를 비우면 옛 handle을 거부하며, Gamma로 다시 채운 새 button은9→10으로 갱신했다.
마지막에는 두 collection이 다시 비었고 owner 종료 후에도 보관 Frame 내용은 유지됐다.

| 의도한 부정 갱신 | 진단 경로·사유 |
|---|---|
| record value를 bool로 변경 | `collections.entries[0].value: expected int` |
| title 삭제 | `collections.entries[0].title: missing field` |
| note 추가 | `collections.entries[0].note: undeclared field` |
| tags collection 삭제 | `collections.tags: missing collection` |
| rogue collection 추가 | `collections.rogue: undeclared collection` |
| width를 bool로 변경 | `values.width: expected int` |
| rogue scalar 추가 | `values.rogue: undeclared binding` |
| width 삭제 | `values.width: missing binding` |

각 실행의8개, 총 **48개 부정 갱신** 모두 live model·revision·snapshot을 유지했다.
이는 사전에 정의한 rejection 검사이며 자연 발생한 결함 수가 아니다. 전체 ID·순서·text·값·bounds·
paint, 진단 경로, schema 소유권과 실제 실행 카운터를 Python oracle과 비교했다.
[결과 요약](../../benchmarks/results/authoring-prototypes/2026-11-16/schema-empty-01/summary.json) ·
[기본 AST 기록](../../benchmarks/results/authoring-prototypes/2026-11-16/schema-empty-01/ast-default/recording.json) ·
[기본 AOT 기록](../../benchmarks/results/authoring-prototypes/2026-11-16/schema-empty-01/aot-default/recording.json)

두 정책의 C++ unit에서는 초기 데이터/선언 오류, 빈 collection에서 AST 타입 검사, 선언 소유·Session
이동과 0-field record를 검사했다. 기존 공유 복구 경계의6개 실행72 frame·기대 렌더 오류18개도
재검증했다. 기본 AST/AOT의 기준17/C1 18/동적14 과제6개 실행98 frame을 합쳐 총236 frame이다.
[기존 복구 경계 회귀](../../benchmarks/results/authoring-prototypes/2026-11-16/schema-boundary-regression-01/summary.json)

## 출처와 남은 범위

Windows/MSVC19.44·Release/parallel2, SDK/경쟁 프레임워크 OFF이며 창을 열지 않았다.
고정 source commit/manifest, 실제 exe·프로토콜/원문·recording·validation SHA-256과 실행 경로를
연결했다. source manifest는 실행 동안 유지됐고 기존 사용자 로드맵 수정은 보존했다.
기존 parser/type/수명·native source mapping·Builder와 모든 headless recording도 통과했다.
[구성](../../benchmarks/results/authoring-prototypes/2026-11-16/schema-configure-01.json) ·
[빌드](../../benchmarks/results/authoring-prototypes/2026-11-16/schema-build-01.json) ·
[전체 회귀](../../benchmarks/results/authoring-prototypes/2026-11-16/schema-contracts-01.json) ·
[생성 C++](../../benchmarks/results/authoring-prototypes/2026-11-16/schema-generated-01/generated_renderers.hpp) ·
[source map](../../benchmarks/results/authoring-prototypes/2026-11-16/schema-generated-01/generated_renderers.hpp.map.json)

성능을 새로 측정하지 않았다. arbitrary native renderer는 전달한 declaration과 맞아야 하며 이 과제는
같은 authored metadata를 frontend/runtime에서 사용한다. 다음은 생성 AOT의 schema metadata와 실행
선언을 연결해 불일치를 검사하는 작업이다. nullable/union·live schema migration·async load/dispatch·
동시성·OS input/IME/접근성·픽셀/GPU·최종 Core/문법 선정은 후속이다.

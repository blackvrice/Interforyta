# P2-04 AOT 생성 스키마·실행 계약 결과

실행일: **2026-11-16 · Asia/Seoul**. 구현 소스: `6c97c65`.
**생성된 renderer를 스키마·참조 action 타입과 묶어 Session 생성 때 검사**한다.
전체 **CTest 54개·Python 221개**, 별도 새 실행21개·성공 **248 frame**이 통과했다.
[규약·새 API](DSL_AOT_BINDING_PROTOCOL.md) · [출처 감사](../../benchmarks/results/authoring-prototypes/2026-11-16/binding-audit-01.json)

## 생성 계약과 실행 경로

native frontend가 이미 확인한 schema와 action registry를 C++ metadata로 내보낸다.
각 renderer와 같은 생성 header에 `compiled_NAME()` factory를 두며 `CompiledView`가 version1,
원문 file/workload, 전체 domain schema, 참조 action의 인자 타입과 renderer를 함께 소유한다.
보존한 header에는 **factory9개**가 있다. schema metadata에 UI oracle이나 초기 record 값을 넣지 않는다.

Session은 생성 metadata만 사용하거나, caller가 별도로 전달한 선언을 metadata와 대조할 수 있다.
선언 key/type·필수 action 존재/타입/callback·metadata version/이름/renderer를 검사한 뒤 실제 초기
환경을 검사한다. 빈 collection에서는 데이터만으로 드러나지 않는 field 타입 차이도 먼저 거부한다.
계약 오류는 `E_CONTRACT`, 실제 데이터 타입 오류는 기존 `E_TYPE`과 구체적인 경로다.
metadata에 file 이름이 없을 때는 원문 파일명을 만들어 진단에 넣지 않는다.

Settings/Dashboard/C1, dynamic list, 빈 목록·공유 복구 fixture의 일반 AOT 경로를 생성 factory로
이행했다. schema·renderer·actions는 Session이 소유하므로 caller의 선언/registry를 지워도 동작한다.
dynamic list의 AST에도 명시적 cards schema를 적용해 AST/AOT 모두 초기 빈 cards를 지원한다.
기존 raw renderer 생성자는 호환·고급 경로로 유지하며 caller가 타입/함수를 맞춰야 한다.
[생성 C++](../../benchmarks/results/authoring-prototypes/2026-11-16/binding-generated-01/generated_renderers.hpp) ·
[source map](../../benchmarks/results/authoring-prototypes/2026-11-16/binding-generated-01/generated_renderers.hpp.map.json)

## 렌더 호출 전 거부

copy/shared/default의 **3개 새 process**에서 다음 행렬을 검사했다. guarded renderer가 실제로
호출됐는지 계수해 모든 거부에서 호출0회임을 확인했다. 실패한 생성 뒤에도 같은 process에서 정상
Session을 만들고 실제 button 갱신·clear·종료를 검증했다.

| 의도한 불일치 | selector당 건수 | 결과 |
|---|---:|---|
| record field 타입/누락/추가 | 3 | `E_CONTRACT`와 선언 경로 |
| collection 누락/추가 | 2 | `E_CONTRACT`와 collection 이름 |
| scalar 타입/누락/추가 | 3 | `E_CONTRACT`와 scalar 이름 |
| 참조 action 누락/인자 타입/빈 callback | 3 | `E_CONTRACT`와 action 이름 |
| metadata version/빈 file/빈 workload/빈 renderer | 4 | `E_CONTRACT`와 metadata 경로 |
| 초기 record의 bool/int 타입 차이 | 1 | `E_TYPE`와 record index/field |

총 **계약 거부45개·데이터 거부3개**, 거부 중 renderer 호출0회다. 사전에 정의한 부정 검사이며
자연 발생한 결함 수가 아니다. 참조하지 않는 별도 action은 registry에 있어도 허용했다.

정상 경로는 초기 빈 entries/tags → entries 채우기 → 실제 Alpha button 갱신 → 모두 비우기의
4 frame이며 3개 selector에서 **12 frame**을 대조했다. frontend0/native4와 renderer 호출4회,
caller 선언/registry 독립 소유, 종료 후 handle 거부와 과거 Frame 유지도 통과했다.
[검사 요약](../../benchmarks/results/authoring-prototypes/2026-11-16/binding-contract-01/summary.json) ·
[기본 설정 원시 기록](../../benchmarks/results/authoring-prototypes/2026-11-16/binding-contract-01/default/recording.json)

## 회귀·출처

초기 빈 목록의6개 실행66 frame·부정 갱신48개, 공유 복구 경계6개 실행72 frame, 기본 AST/AOT의
기준17/C1 18/동적14단계6개 실행98 frame도 재검증했다. 새 계약 과제12 frame과 합쳐248 frame이다.
기존 parser/type/수명·source mapping·Builder 회귀와 deterministic 생성 검사가 함께 통과했다.
[빈 목록 회귀](../../benchmarks/results/authoring-prototypes/2026-11-16/binding-empty-regression-01/summary.json) ·
[복구 경계 회귀](../../benchmarks/results/authoring-prototypes/2026-11-16/binding-boundary-regression-01/summary.json)

Windows/MSVC19.44·Release/parallel2, SDK/경쟁 프레임워크 OFF이며 창을 열지 않았다.
고정한 source commit/manifest, 실제 exe·프로토콜·생성 header/map·recording·validation SHA-256과
실행 카운터를 연결했다. 실행 중 source manifest는 유지됐고 기존 사용자 로드맵 수정은 보존했다.
[구성](../../benchmarks/results/authoring-prototypes/2026-11-16/binding-configure-01.json) ·
[빌드](../../benchmarks/results/authoring-prototypes/2026-11-16/binding-build-01.json) ·
[전체 회귀](../../benchmarks/results/authoring-prototypes/2026-11-16/binding-contracts-01.json)

## 한계와 다음 작업

생성 metadata는 신뢰하는 C++ 코드다. 위조한 custom descriptor나 callback 내부의 잘못된 타입
가정까지 증명하지 않는다. metadata는 모든 domain field와 모든 component 정의의 참조 action을
보수적으로 포함한다. 같은 schema를 유지하는 UI 내용 변경을 stale source로 탐지하는 기능도 아니다.
raw renderer 경로는 caller 책임이며 이번 보호는 generated factory를 사용하는 경로에 적용한다.

성능·크기·빌드 비용은 새로 측정하지 않았다. 다음은 schema/action 변경이 생성 계약에 전파되는지,
오류 때 마지막 유효 생성물을 보존하는지 격리한 증분 빌드로 확인한다. ABI 안정성·migration·nullable/
union·비동기/스레드 수명·실제 input/IME/접근성·픽셀/GPU·최종 Core/문법 선정은 후속이다.

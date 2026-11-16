# P2-12 컴포넌트 재사용·동일 변경 C1 결과

실행일: **2026-11-16 · Asia/Seoul**. 구현 소스: `afdd641`.
DSL named component와 Builder/DSL 동일 기능 변경을 headless 범위에서 검증했다.
전체 **CTest 28개·Python 173개**, 기준17/변경18 frame의 **새 recording 6개·총 105 frame**이 통과했다.
[규약·재현 명령](AUTHORING_COMPONENT_PROTOCOL.md) · [출처·일치 감사](../../benchmarks/results/authoring-prototypes/2026-11-16/components-audit-01.json)

## 구현한 재사용

DSL은 타입이 있는 `component` 정의와 `use` 호출을 지원한다. 기존 Dashboard의 metric 본문을
`MetricCard`로 옮겨 반복 호출했으며 기준17 frame의 node·paint·순서·값은 그대로 유지됐다.
component 본문은 global environment와 명시한 인자로 평가해 호출자의 repeat local이 새어 들어오지 않는다.
중첩 호출, 인자 수·타입, 미사용 정의의 오류, 중복 정의·parameter, global shadow,
간접 재귀와 정적 확장 제한을 검사한다. AST와 생성 C++는 같은 정의를 실행한다.

AST는 component 호출 시 environment를 복사하고 AOT는 본문을 inline expansion한다.
DSL의 retained instance/local state를 도입한 것은 아니다. Builder는 기존의 C++ 함수와 retained
엔진을 사용한다. 두 작성 후보는 domain 입력·recording DTO만 공유한다.
AST/AOT는 같은 DSL 후보의 평가 대안이다.

중첩 Outer→Inner의 정상 출력, int64 overflow와 중복 ID 오류에서 AST/AOT의 진단 문자열과
정의·두 호출 위치가 일치했다. native compiler용 source map에도 호출 chain을 추가했다.
보존한 생성 파일에는 component 문맥이 있는 anchor **34개**, 최대 호출 깊이 **2**가 있다.
map의 호출 이름 변조·잘못된 위치/형식도 거부했다. 한 DSL 행에 여러 anchor가 있으면 계속
`ambiguous`로 남긴다. 이 변경에서 nested component 내부의 실제 MSVC 오류 유도는 별도로 수행하지 않았다.
기존 단일 view의 실제 native 오류 연결 회귀는 전체 검사에 포함된다.
[생성 C++](../../benchmarks/results/authoring-prototypes/2026-11-16/components-generated-01/generated_renderers.hpp) ·
[source map](../../benchmarks/results/authoring-prototypes/2026-11-16/components-generated-01/generated_renderers.hpp.map.json)

## 같은 기능 변경의 결과

C1은 같은 component에 Latency 카드를 추가하고 모든 label을 `Title = value`로 바꾸며,
gap 20·wide 4열·800px 2열을 적용한다. ready 화면의 실제 Update latency button이 C++ callback을
통해 해당 ID의 값을 24→42로 변경한다. model을 직접 바꾼 기대 JSON을 candidate 출력으로 쓰지 않았다.
추가 event 이후 Projects 갱신, reverse, resize, theme, 오류와 retry를 거쳐 값을 유지한다.
Settings의 9 frame은 기존과 동일하다.

| 실행 경로 | 기준 | C1 | 실제 DSL 실행 카운터(C1) |
|---|---:|---:|---|
| C++ Builder | 17 통과 | 18 통과 | 해당 없음 |
| DSL AST | 17 통과 | 18 통과 | frontend 2 / 해석18 / native0 |
| DSL AOT | 17 통과 | 18 통과 | frontend 0 / 해석0 / native18 |

각 과제 안에서 세 경로의 frame 전체가 일치했다. 신규 fixture SHA-256과 18 frame을 요구해
기준17 frame을 C1 성공으로 잘못 승인하지 않는다. stale 값·label·좌표·누락된 카드와 타입 대체를
주입한 Python 검사는 모두 거부됐다.

추가 C++ 검사에서는 reverse 후 Latency button을 눌러 다른 카드 대신 Latency만 바뀌는지 확인했다.
오류 화면으로 사라진 button의 handle은 거부되고 retry 후에도 이전 handle은 다시 유효해지지 않는다.
복구된 새 button은 정상 동작하며 값42는 유지된다. Builder의 mount generation과 DSL의 snapshot
epoch/revision이 서로 다른 수명 규칙이라는 점은 유지했다.

[기준 Builder](../../benchmarks/results/authoring-prototypes/2026-11-16/components-baseline-builder-01/summary.json) ·
[기준 AST](../../benchmarks/results/authoring-prototypes/2026-11-16/components-baseline-ast-01/summary.json) ·
[기준 AOT](../../benchmarks/results/authoring-prototypes/2026-11-16/components-baseline-aot-01/summary.json) ·
[C1 Builder](../../benchmarks/results/authoring-prototypes/2026-11-16/components-change-builder-01/summary.json) ·
[C1 AST](../../benchmarks/results/authoring-prototypes/2026-11-16/components-change-ast-01/summary.json) ·
[C1 AOT](../../benchmarks/results/authoring-prototypes/2026-11-16/components-change-aot-01/summary.json)

## 검증 근거와 한계

Windows/MSVC 19.44, Release/parallel 2, 기존 `out/authoring-contract` build directory를 사용했다.
SDK·경쟁 프레임워크는 OFF다. 보관 build는 기존 디렉터리의 재빌드이며 clean build 비용 측정이 아니다.
source commit과 manifest, 실행한 exe·fixture·recording·validation SHA-256, stdout/stderr와 실행 카운터를
대조했다. 모든 실행 동안 source manifest는 유지됐다. 기존 사용자 로드맵 수정은 보존하고 구현에서 제외했다.

[구성](../../benchmarks/results/authoring-prototypes/2026-11-16/components-configure-01.json) ·
[빌드](../../benchmarks/results/authoring-prototypes/2026-11-16/components-build-01.json) ·
[CTest 28개/Python 173개](../../benchmarks/results/authoring-prototypes/2026-11-16/components-contracts-01.json)

이 결과는 고정된 기능 변경의 정확성 증거다. 사전 편집 시작 기록·반복/순서 교차·사람군이 없으므로
생산성/TTFA/TTM 또는 진단 시간 비교가 아니다. component 복사·확장 비용과 binary/build/runtime 비용은
새로 비교하지 않았다. 일반 module/import, action 인자, local component state와 style 언어도 미구현이다.
OS input/IME/접근성·픽셀/GPU·통제 성능 비교, G2와 최종 Core/문법 선정은 계속 미완료다.
다음은 동적 목록 삽입·삭제에서 component identity·callback 수명·상태 보존 경계를 대조하는 P2-06/12다.

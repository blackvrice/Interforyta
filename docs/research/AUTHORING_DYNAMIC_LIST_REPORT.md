# P2-06/12 동적 목록·ID·수명 결과

실행일: **2026-11-16 · Asia/Seoul**. 구현 소스: `57a3f31`.
중간 삽입·삭제·같은 ID 재삽입·전체 삭제 뒤에도 올바른 항목을 갱신하는 작은 목록 과제를 구현했다.
Builder·DSL AST·DSL AOT 모두 **14단계**, 총 **42 frame**이 일치했다.
기존 기준17/C1 18단계까지 합한 **새 실행 9개·147 frame**, 전체 **CTest 32개·Python 181개**가 통과했다.
[규약·재현 명령](AUTHORING_DYNAMIC_LIST_PROTOCOL.md) · [출처·일치 감사](../../benchmarks/results/authoring-prototypes/2026-11-16/dynamic-audit-01.json)

## 바뀐 동작

각 row의 Increment button은 위치 대신 card ID에 연결된다. Projects를 증가한 뒤 Latency를 중간에
넣고 목록을 뒤집어도 Projects=13이 유지된다. Latency button은 해당 항목만 24→25로 바꾼다.
Latency를 삭제하고 같은 ID로 새 항목을 넣으면 새 title과 값7이 적용된다. 이전 button handle은
이 새 항목을 바꿀 수 없고, 새 button은 7→8로 갱신한다. 전체 삭제 후 새 Projects도 값2에서 시작해
새 button으로 3이 된다. 삭제된 항목의 값을 복원하는 정책은 도입하지 않았다.

| 시점 | 관찰 |
|---|---|
| 중간 삽입·reverse | ID별 기존 값과 label 유지, row 순서·좌표 변경 |
| Latency 삭제 | metric/button 모두 사라짐, 이전 handle 거부 |
| 같은 ID 재삽입 | `Latency restored: 7`, 이전 handle 거부, 새 button은 정상 |
| clear | root/title만 남고 row 없음 |
| 새 Projects | `Projects new: 2`, 예전 Projects handle 거부, 새 button으로 3 |

Builder는 별도 `State<vector<Card>>`와 retained view를 구현한다. DSL은 별도 record collection과
transaction action을 사용하고 중첩 `Row`→`MetricValue` component를 평가한다. 공유 host는 과제 진행과
관찰 검사만 수행하며 UI 엔진을 공유하지 않는다. 이 상태 보존은 **모델 값의 ID 연결**에 한정된다.
컴포넌트 내부 local state나 일반 상태 저장 정책을 추가한 것은 아니다.

## 버튼 인자와 수명 경계

DSL에 `button`의 `argument: key;`를 추가했다. component의 key를 frame에서 평가해 등록된 C++
action에 전달하고 타입을 검사한다. button/on 없이 쓰거나 action 인자 타입이 다르면 거부한다.
외부 value로 고정 인자를 덮어쓰는 입력도 거부한다. dispatch는 action 이름과 인자의 복사본을
소유하므로 callback 안에서 snapshot을 다시 평가해도 유효하다. AST와 생성 C++의 event/argument
table, 실제 button 갱신과 덮어쓰기 거부를 대조했다. 기존 입력 과제도 전체 회귀에 포함됐다.

Builder는 reverse 후 Projects의 mount generation이 그대로이고, Latency/Projects를 삭제했다가
같은 ID로 다시 넣으면 새 generation임을 확인했다. 종료 후 retained node 생성14/파괴14/live0이다.
이 숫자는 component 객체 수나 memory bytes가 아니다.
DSL은 매 snapshot/revision 이후 예전 handle이 무효이며 mount generation은 제공하지 않는다.
서로 다른 수명 규칙을 같은 정책으로 간주하지 않았다.

각 경로에서 삭제/재삽입된 handle 거부3개, 경로별 identity 검사3개, owner 종료 후 거부2개,
중복 삽입·없는 ID 갱신의 transaction 보존2개, 외부 bound 인자 덮어쓰기 거부1개를 assert했다.
Python은 잘못된 값·label·순서·좌표·카드 누락·fixture/frame 누락·bool/int 대체와
수명 검사 완료 수가 빠진 metadata를 거부했다. 합성 recording만으로 실행 성공을 승인하지 않는다.

| 경로 | 동적 frame | frontend | 해석/native frame | retained 생성/파괴/live |
|---|---:|---:|---|---|
| Builder | 14 | 해당 없음 | 해당 없음 | 14 / 14 / 0 |
| DSL AST | 14 | 1 | 14 / 0 | null |
| DSL AOT | 14 | 0 | 0 / 14 | null |

[Builder 실행](../../benchmarks/results/authoring-prototypes/2026-11-16/dynamic-list-builder-01/summary.json) ·
[AST 실행](../../benchmarks/results/authoring-prototypes/2026-11-16/dynamic-list-ast-01/summary.json) ·
[AOT 실행](../../benchmarks/results/authoring-prototypes/2026-11-16/dynamic-list-aot-01/summary.json) ·
[동적 DSL 원문](../../benchmarks/results/authoring-prototypes/2026-11-16/dynamic-generated-01/dynamic_list.gui) ·
[생성 C++](../../benchmarks/results/authoring-prototypes/2026-11-16/dynamic-generated-01/generated_renderers.hpp) ·
[source map](../../benchmarks/results/authoring-prototypes/2026-11-16/dynamic-generated-01/generated_renderers.hpp.map.json)

## 근거와 남은 범위

Windows/MSVC 19.44, Release/parallel 2, SDK·경쟁 프레임워크 OFF, 창 없는 실행이다.
기존 build directory의 재빌드로, clean build 비용 측정은 아니다. source commit/manifest와 실제
exe·fixture·recording·validation SHA-256, stdout/stderr의 카운터를 대조했다.
세 과제 각각에서 세 경로의 node/paint 전체가 일치했고 실행 동안 source manifest는 유지됐다.
기존 사용자 로드맵 수정은 보존했다.
[구성](../../benchmarks/results/authoring-prototypes/2026-11-16/dynamic-configure-01.json) ·
[빌드](../../benchmarks/results/authoring-prototypes/2026-11-16/dynamic-build-01.json) ·
[전체 회귀](../../benchmarks/results/authoring-prototypes/2026-11-16/dynamic-contracts-01.json)

고정 크기의 작은 목록을 검증했다. 대규모 가상화·가변 높이·동시성·local component state,
일반 상태 보존·모든 수명/예외 경계는 후속이다. OS input/IME/접근성·픽셀/GPU는 검증하지 않았다.
성능·생산성·편집/진단 시간도 비교하지 않았으므로 G2와 최종 Core/문법 선정은 미완료다.
다음 P2-12는 목록 규모별로 준비·모델 갱신·layout/노드 생성·recording 비용을 구분할 계측 규약을 고정한다.

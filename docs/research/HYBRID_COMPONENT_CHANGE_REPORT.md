# P2-12 Hybrid C1 component 변경 결과

실행일: **2026-11-16 · Asia/Seoul**. 구현 소스: `64cc449`.
Hybrid에 기존 C1 변경을 적용해 **세 독립 후보의 같은18단계**를 검증했다.
Builder·DSL AST/AOT·Hybrid의 기준17/C1 18단계를 새 process8개·**140 frame**으로 대조했고,
기존 style reload 회귀17 frame까지 **총9 process·157 frame**이 통과했다.
전체 회귀는 **CTest70개·Python253개**다. AST/AOT는 같은 DSL의 실행 대안이다.
[규약·재현 명령](HYBRID_COMPONENT_CHANGE_PROTOCOL.md) · [출처 감사](../../benchmarks/results/authoring-prototypes/2026-11-16/hybrid-c1-audit-01.json)

## 실제 변경

| C1 요구 | 구현·관찰 |
|---|---|
| Latency24 카드 추가 | 초기 C++ model에 stable ID로 추가, 기존 MetricCard 함수로 같은 binding/paint 생성 |
| `Title = value` 형식 | 모든 Dashboard metric에 적용, Settings9 frame은 기존과 동일 |
| gap20·넓은4열/800px2열 | 별도 외부 `component_change.gstyle`을 실행 시 읽어 적용 |
| Update latency 버튼 | 실제 native callback으로 Latency24→42, Projects 값과 분리 |
| reverse·theme·오류/Retry | ID 기반 갱신과 상태 유지, 이전 handle의 오류 화면 접근 거부 |
| 버튼 좌표24/500/180/32 | 외부 metric4개로 지정, 고정 C++ 좌표로 대체하지 않음 |

별도 `gui_component_change_hybrid` target을 추가했다. baseline과 같은 C++ main/composition을 사용하고
profile에 맞는 domain event·초기 카드·표시 형식·기본 외부 파일을 선택한다.
baseline은 기존 `default.gstyle`, C1은 [component_change.gstyle](../../prototypes/hybrid-cpp-style/component_change.gstyle)이다.
기존17단계와 style reload 입력의 호환성을 유지했다.

## 동일 과제의 결과

| 실행 경로 | 기준 | C1 | 확인 |
|---|---:|---:|---|
| Builder | 17 | 18 | 기존 retained 구현의 기록과 공통 수명 검사 |
| DSL AST | 17 | 18 | 기준 frontend2/interpreted17, C1 frontend2/interpreted18 |
| DSL AOT | 17 | 18 | frontend0, 기준 compiled17/C1 compiled18 |
| Hybrid | 17 | 18 | 실제 frame17/18·각 style 읽기1회/성공1회/revision1 |

각 과제의 전체 node/paint·순서·값·geometry가 네 실행 경로에서 같았다. 모든 경로의 C1 Settings9 frame은
각각의 기준9 frame과도 일치했다. 정상 trace뿐 아니라 기존 component 수명 검사를 Hybrid에도 연결해
reverse 후 ID-targeted callback, 오류 화면/Retry 뒤 값 유지, 과거 handle 거부를 같은 코드로 검사했다.
headless 출력의 일치이며 OS input·focus/IME·GPU pixel 동등성이나 작성성/성능 순위는 아니다.
[Hybrid C1 기록](../../benchmarks/results/authoring-prototypes/2026-11-16/hybrid-c1-change-hybrid-01/recording.json) ·
[Builder C1 기록](../../benchmarks/results/authoring-prototypes/2026-11-16/hybrid-c1-change-builder-01/recording.json)

## C1 전용 style·실패 보존 검사

style 언어에 버튼 x/y/width/height4개를 선택 metric으로 추가했다. C1 composition은 preflight에서
모두 요구한다. baseline에는 없어도 되며, C1에 baseline style을 다시 읽으면 필요한 field 누락으로
`E_STYLE_LAYOUT`을 내고 마지막 정상 style/revision/frame/handle을 보존한다.
width0은 `E_STYLE_RANGE`로 거부한다.

native 추가 검사에서 외부 버튼 x32/width200 변경을 적용했다. 예전 handle과 prepared frame을
무효화하고 다시 prepare한 뒤 실제 geometry가 바뀌면서 Latency42가 유지됨을 확인했다.
주석만 다른 같은 선언에서는 revision/current handle이 유지됐고 원본 복구 뒤 geometry만 돌아왔다.
잘못된 외부 payload·삭제된 Latency 대상 callback은 모델과 prepared frame을 바꾸지 않았다.
초기 Frame 사본도 Latency24·기존 geometry를 유지했다.

기존 baseline style 오류10종·같은 선언·변경/복구17 frame도 별도 새 process로 재검증했다.
collector는 Hybrid C1의18 frame과 실제 카운터를 요구하며, baseline17 카운터를 붙인 C1은 거부한다.
Hybrid dynamic-list와 DSL variant는 아직 지원하지 않는다.
[style 회귀](../../benchmarks/results/authoring-prototypes/2026-11-16/hybrid-c1-reload-regression-01/summary.json) ·
[전체 native/도구 회귀](../../benchmarks/results/authoring-prototypes/2026-11-16/hybrid-c1-contracts-01.json)

## 출처와 현재 포커스

Windows/MSVC19.44·Release·parallel2, SDK/경쟁 프레임워크 OFF로 창을 열지 않았다.
고정 source commit/manifest와 실제 명령·exe·process stdout/recording/validation을 해시로 연결했다.
baseline/C1 스타일과 생성 domain header도 보존했다. 기존 사용자 로드맵 수정은 유지했다.
[구성](../../benchmarks/results/authoring-prototypes/2026-11-16/hybrid-c1-configure-01.json) ·
[빌드](../../benchmarks/results/authoring-prototypes/2026-11-16/hybrid-c1-build-01.json) ·
[입력 보관](../../benchmarks/results/authoring-prototypes/2026-11-16/hybrid-c1-inputs-01)

[로드맵](../ROADMAP.md)과 [상세 현황](../ROADMAP_STATUS.md#p2-12)에 C1 하위 작업을 완료로 표시했다.
상위 P2-12는 **진행중**이다. 다음은 **Hybrid 동적 목록14단계 — 착수대기**다.
후보 C의 동적 목록·공통 수명 coverage와 통제된 작성/진단/비용 비교가 아직 남아 있으므로
C1 완료나 테스트70개 통과로 상위 비교·G2/최종 Core를 완료하지 않는다.

# P2-12 DSL 환경 복사 계수·공유 대안 결과

실행일: **2026-11-16 · Asia/Seoul**. 구현 소스: `ff9d3e3`.
scope의 전체 Environment 복사를 계측하고 borrowed global + local scalar 대안을 비교했다.
전체 **CTest 46개·Python 197개**가 통과했다. 계수 process12개와 시간 process36개에서
**1,476 frame**, 공유 정책의 기존 과제6개에서 **98 frame**을 검증했다.
[규약·재현 명령](DSL_SCOPE_PROTOCOL.md) · [비교 요약](../../benchmarks/results/authoring-prototypes/2026-11-16/scope-pilot-01/summary.json) ·
[출처·통계 감사](../../benchmarks/results/authoring-prototypes/2026-11-16/scope-audit-01.json)

## 확인한 복사와 구현한 대안

repeat와 두 component(Row→MetricValue)에 진입할 때마다 global scalar와 전체 collection을
복사하던 동작을 `EvaluationScope`의 명시적 fork로 옮겼다. copy 정책은 깊은 복사를 유지하고,
shared 정책은 동기 평가 중 global Environment를 읽기 전용으로 빌리며 작은 local table만 보관한다.
repeat는 local을 상속하고 component는 root에서 시작한다. 실제 인자는 caller에서 평가하므로
중첩 호출이나 반복 인자가 서로 오염되지 않는다. lookup 실패·ID·산술·layout 진단과 호출 위치도 유지한다.

shared에서는 root의 collection이 같은 주소임을 확인했다. local 덮어쓰기는 부모/root를 바꾸지 않고,
component는 caller index/local을 암묵적으로 읽지 않는다. temporary root의 직접 Scope 생성과
Scope의 암묵적 복사는 금지했다. snapshot과 button 인자는 계속 값을 소유한다.
공유 참조는 동기 평가 안에서만 사용하며 모델 교체·clear·owner 종료 뒤에도 과거 Frame은 유지되고
이전 handle은 거부됐다. 일반 C++ borrow checker나 async/thread 안전성을 구현한 것은 아니다.

같은 wrapper와 생성 C++에 정책 macro만 달리 적용했다. 기본 target은 **copy 정책을 유지**하며
shared는 실험 target이다. 과거 raw Environment 구현의 시간을 이번 대조군으로 사용하지 않았다.
[공유 대안 AST의 동적 과제](../../benchmarks/results/authoring-prototypes/2026-11-16/scope-ast-dynamic-01/summary.json) ·
[공유 대안 AOT의 동적 과제](../../benchmarks/results/authoring-prototypes/2026-11-16/scope-aot-dynamic-01/summary.json)

## 계수 결과

계수 전용 binary는 시간 집계와 분리했다. 아래는 3-frame cycle당 **중복을 포함한 record 항목 복사 합계**다.
AST/AOT 양쪽에서 같은 계수가 나왔다. 한 frame마다 repeat N·Row N·MetricValue N의 fork가 있다.

| row 수 | copy 깊은 환경 복사 횟수 | copy record 항목 복사 | shared record 항목 복사 |
|---:|---:|---:|---:|
| 8 | 72 | 576 | 0 |
| 32 | 288 | 9,216 | 0 |
| 128 | 1,152 | 147,456 | 0 |

shared도 fork9N회, bind36N회, 계측 lookup48N회를 수행한다. copy의 scalar binding 복사는198N,
shared는 이 과제의 fork에서0이었다. repeat/component local 생성·Value/string 복사 자체가 없어지는
것은 아니다. counter는 논리적인 scope 복사 항목을 세며 실제 메모리 전송량·allocator 호출 수가 아니다.
model transaction copy와 palette/viewport 직접 읽기는 범위 밖이다.
[계수 CSV](../../benchmarks/results/authoring-prototypes/2026-11-16/scope-pilot-01/counts.csv)

## 계수 없는 시간 비교

시간 binary에서는 counter macro를 끄고 counter=null을 검증했다. 입력·실제 ID button 갱신·
initial/updated/idle·prepare/record/serialize 경계는 기존 규모별 과제와 같다.
36개 새 process는 각각 warmup3+sample10 cycle을 수행했다. **measured360 cycle**의 process별
중앙값을 구한 뒤 회차3개의 중앙값을 아래에 표시한다. 단위는 **ms**, frame 산출은 표본별
prepare+record 합계다. viewport 밖 row도 모두 기록하며 pure layout 시간은 null이다.

| row 수 | 경로 | copy 갱신 후 산출 | shared 갱신 후 산출 | copy idle 산출 | shared idle 산출 |
|---:|---|---:|---:|---:|---:|
| 8 | AST | 0.0886 | 0.0272 | 0.0869 | 0.0266 |
| 8 | AOT | 0.0843 | 0.0274 | 0.0851 | 0.0276 |
| 32 | AST | 0.7591 | 0.1314 | 0.6606 | 0.1291 |
| 32 | AOT | 0.6624 | 0.1324 | 0.6362 | 0.1238 |
| 128 | AST | 7.2144 | 0.5552 | 7.3004 | 0.5362 |
| 128 | AOT | 7.6956 | 0.5374 | 7.2923 | 0.5515 |

128개에서 JSON 변환은 네 경로 모두 약1.01~1.03ms였다. dispatch 중앙값은 copy AST0.0429/
AOT0.0494, shared AST0.0570/AOT0.0583ms로 관찰됐다. 이 구간의 모델 transaction copy는
바꾸지 않았으며 개선됐다고 주장하지 않는다. construct도 별도 표본으로 남겼다.
[시간 표본 CSV](../../benchmarks/results/authoring-prototypes/2026-11-16/scope-pilot-01/samples.csv) ·
[process 중앙값·범위 CSV](../../benchmarks/results/authoring-prototypes/2026-11-16/scope-pilot-01/process-medians.csv)

이 고정 workload에서는 계측한 깊은 scope 복사를 제거한 정책이 frame 산출 시간을 낮췄다.
다만 collection/global scalar 복사와 lookup 구조가 함께 바뀌었으므로 collection 복사만의 CPU
기여율로 분해할 수 없다. 작은 로컬 실험을 일반 DSL/프레임워크 속도 순위로 확장하지 않는다.

## 회귀·출처·한계

기본 copy 경로의 기존 검사, shared의 기준17/C1 18/동적14단계×AST/AOT, parser/type/중첩 scope,
diagnostic·lazy select·button 인자 덮어쓰기 거부·재진입·이동·snapshot 소유권·teardown을 통과했다.
기존 MSVC native 오류/source mapping 회귀도 통과했다. 생성 header/map과 원문도 보존했다.
[생성 C++](../../benchmarks/results/authoring-prototypes/2026-11-16/scope-generated-01/generated_renderers.hpp) ·
[source map](../../benchmarks/results/authoring-prototypes/2026-11-16/scope-generated-01/generated_renderers.hpp.map.json)

Windows/MSVC19.44·Release/parallel2, SDK·경쟁 프레임워크 OFF, 창 없는 실행이다.
기존 build directory의 재빌드이며 clean build 비용은 아니다. 본 시간 측정은 size/mode/policy 순서를
짝수 회차에 뒤집으며 순차 실행했다. CTest의 별도 check24-process/144-frame은 본 통계에서 제외했다.
source/exe/프로필/원시 receipt hash, 정확한 실행 인자·정책·macro, 전체 witness144개와 재집계 통계를
대조했다. 실행 동안 source manifest는 유지됐고 기존 사용자 로드맵 수정은 보존했다.
[구성](../../benchmarks/results/authoring-prototypes/2026-11-16/scope-configure-01.json) ·
[빌드](../../benchmarks/results/authoring-prototypes/2026-11-16/scope-build-01.json) ·
[전체 회귀](../../benchmarks/results/authoring-prototypes/2026-11-16/scope-contracts-01.json) ·
[pilot controller](../../benchmarks/results/authoring-prototypes/2026-11-16/scope-pilot-controller-01.json)

다른 PC 작업·OS/cache·CPU affinity는 통제하지 않았다. allocation bytes·model copy 개선·대규모
가상화·local component state·async/thread 수명·실제 input/IME/접근성·픽셀/GPU·통제 생산성은 후속이다.
다음은 component 내부 반복·다중 collection·빈 목록·오류/복구 경계의 공유 수명을 보강한 뒤 기본 정책
승격 여부를 검토하는 것이다. G2와 최종 Core/문법 선정은 계속 미완료다.

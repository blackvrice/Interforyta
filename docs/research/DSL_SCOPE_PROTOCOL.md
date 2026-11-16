# P2-12 DSL 환경 복사 계수·공유 대안 규약

등록일: **2026-11-16 · Asia/Seoul**. [기계 규약 v2](../../fixtures/dsl-scope-study.json).
v1의 copy 기본 실험은 `ff9d3e3`에 보존했다. v2는 CMake의 shared 기본 선택을 반영하며
copy/shared 비교 target은 각각 명시적으로 정책을 고정한다. v1의 보관 결과는 해당 source에서 검증한다.
[기존 규모별 과제](AUTHORING_SCALE_PROTOCOL.md)의 입력·구간·정확성을 유지하고 evaluation scope 정책만
달리한다. 이전 실행의 시간을 이번 전후 비교의 대조군으로 사용하지 않는다.

## 정책과 수명

비교 기준 `copy-environment`는 fork 때 현재 scalar table과 전체 collection을 깊이 복사한다.
`shared-environment`는 frame의 global Environment를 읽기 전용으로 빌리고 작은 local scalar table만
복사한다. repeat child는 부모 local을 상속하고 component child는 root에서 시작하므로 호출자의
repeat/다른 component local을 암묵적으로 포획하지 않는다. 인자는 caller에서 평가해 별도로 bind한다.

두 정책은 같은 `EvaluationScope` wrapper·generated C++·domain action을 사용한다.
`GUI_DSL_SHARED_SCOPES`/`GUI_DSL_COPY_SCOPES`는 비교 target의 정책을 명시하며 동시에 켜면 거부한다.
CMake의 `GUI_DSL_USE_SHARED_SCOPES`는 기본 ON, OFF이면 기본 target이 copy 정책을 사용한다.
이는 최종 문법/아키텍처 채택을 뜻하지 않는다. root의 temporary 생성·Scope의 암묵적 복사를
금지하고 fork를 명시한다. borrowed root는 동기 평가 안에서만 유효하다. snapshot·event argument는
계속 값을 소유하며 model transaction copy는 바꾸지 않는다. async evaluation은 지원하지 않는다.

## 계수와 시간의 분리

AST/AOT×두 정책의 **계수 전용 binary4개**와 **계수 없는 시간 binary4개**를 만든다.
`GUI_DSL_SCOPE_COUNTS`를 켠 binary는 scope fork, 깊은 Environment 복사, 그 안의 record/scalar
항목 수, bind, scalar lookup/hit/miss를 센다. 이는 논리 연산 계수이며 allocator 호출·복사 bytes·
모든 string/Value 복사 또는 model transaction copy를 세지 않는다. palette/viewport 직접 읽기도 제외한다.
copy 정책의 global_hits는 local이 평탄화된 전체 environment table hit를 포함한다.
shared의 local_hits는 local table, global_hits는 borrowed global table hit다.

현재 root scalar schema는 22개다. 한 frame의 repeat N회와 Row N회·MetricValue N회에서 fork3N회다.
3-frame cycle의 기대 계수는 다음과 같다. 바뀐 입력/문법에는 이 공식을 일반화하지 않는다.

| cycle당 계수 | copy | shared |
|---|---:|---:|
| fork | 9N | 9N |
| 깊은 Environment 복사 | 9N | 0 |
| collection record 항목 복사 | 9N² | 0 |
| scalar binding 항목 복사 | 198N | 0 |
| 새 local binding 쓰기 | 36N | 36N |
| 계측 scalar lookup | 48N | 48N |

각 frame은 첫 prepare부터 평가한다. 계수는 cycle 시작에 초기화하고 세 frame 및 실제 ID button
갱신을 마친 뒤 읽는다. counter binary의 시간은 저장은 하되 비교 집계에서 제외한다.
timing binary는 macro를 끄고 counter=null을 요구한다. 계수값을 0으로 위장한 timing도 승인하지 않는다.

## 동등성·반복·검증

기존 full witness·JSON fingerprint/bytes·frame 카운터를 모든 정책/경로에서 그대로 검증한다.
공유 정책은 기준17·C1 18·동적14단계를 AST/AOT에서 재검증하고 parser/type/진단·중첩 scope·
callback 재진입·snapshot/인자의 소유권·clear/teardown·만료 handle 검사를 추가로 통과해야 한다.
기존 native compiler/source map 회귀도 유지한다. 기본 copy target의 기존 검사도 함께 실행한다.

계수는 N8/32/128×AST/AOT×정책2로 **process12개**, 각각 check2 cycle로 고정한다.
시간 pilot은 같은 쌍을 세 회차 반복해 **process36개**다. 짝수 회차에 전체 size/mode/policy 순서를
뒤집고 순차 실행한다. 기존과 같이 process당 warmup3+sample10, initial/updated/idle 3 frame이다.
시간468 cycle 중 measured360 cycle, 계수24 cycle로 총 **1,476 frame**이다.
process 중앙값3개를 별도로 집계하며 계수 process를 시간 표본으로 합치지 않는다.

`--check`는 계수12+시간12 process, 총48 cycle/144 frame의 정확성 검사다.
CTest는 이 check만 실행하고 본 pilot의 통계에 섞지 않는다. source/exe/원시 receipt/profile SHA-256,
실제 인자, 정책·계수 macro·sample 수·전체 witness·계수·재집계 통계를 대조한다.

```powershell
cmake -S . -B out/authoring-contract -DGUI_BUILD_CPP_BUILDER=ON -DGUI_BUILD_DECLARATIVE_DSL=ON -DGUI_BUILD_DSL_AOT=ON -DGUI_BUILD_COMPONENT_CHANGE=ON -DGUI_BUILD_DYNAMIC_LIST=ON -DGUI_BUILD_DSL_SCOPE_STUDY=ON
cmake --build out/authoring-contract --config Release --parallel 2
ctest --test-dir out/authoring-contract -C Release --output-on-failure --parallel 2
python tools/compare_dsl_scopes.py --build out/authoring-contract --check --output out/my-scope-check
python tools/compare_dsl_scopes.py --build out/authoring-contract --output out/my-scope-pilot
```

동일 wrapper의 두 정책을 비교하므로 과거 raw Environment 구현과의 bit-identical 비용 비교는 아니다.
shared 대안은 collection과 global scalar 복사, lookup 구조를 함께 바꾼다. 한 원인의 CPU 비중이나
모든 상황의 속도 향상으로 일반화하지 않는다. nonvirtualized headless wall-time이고 pure layout은 null이다.
OS/cache/다른 PC 작업·CPU affinity·GPU·일반 비동기/스레드 수명은 통제·검증하지 않는다.

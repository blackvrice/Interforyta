# P2-04 DSL AOT 구현과 비용 pilot

실행일: **2026-11-11 · Asia/Seoul**. 소스: `ac866a7`.
**DSL→C++ AOT 경로와 AST/AOT 비용 예비 관찰 완료**.
이번 pilot에서 AOT는 준비 구간이 줄었고, 전체 17단계 과제 수행 구간은 비슷했다.
새 디렉터리의 AOT 빌드는 native frontend bootstrap을 포함해 한 번의 AST 빌드보다 오래 걸렸다.
통제된 반복 build·incremental/진단 비용, 일반 UI/GPU·최종 구조 선정은 남아 있다.
[사전 규약](DSL_AOT_PROTOCOL.md) · [구현·사용법](../../prototypes/declarative-dsl/AOT.md)
후속 [증분 빌드·native 진단 연결](DSL_INCREMENTAL_REPORT.md)에서 source embed 의존성과 DSL 위치 연결을 보강했다.
아래는 첫 AOT 구현과 비용 pilot 당시의 기록이다.

## 실행 경로와 정확성

빌드 시 `gui_dsl_codegen`이 원래 `.gui`를 lexer/parser/type checker로 검증하고 C++ expression·조건문·
반복문·node 기록 함수를 생성한다. native compiler가 이를 실행 파일로 만든다.
실행 시 AST를 복원/순회하지 않는다. generic Value/map 조회·layout/오류 검사·Session 모델과 action은 유지한다.
[실제 배포 빌드의 생성 C++](../../benchmarks/results/authoring-prototypes/2026-11-11/aot-generated-renderers-01.hpp)도
감사의 generated header SHA-256과 같은 바이트로 보존했다.
두 경로는 [같은 host](../../prototypes/declarative-dsl/host.hpp)로 domain 이벤트·assertion·기록을 수행한다.
AOT는 DSL 후보 B의 실행 대안이며 세 번째 독립 작성 후보로 세지 않는다.

| 항목 | 결과 | 근거 |
|---|---|---|
| 전체 headless 회귀 | **CTest 19/19, Python 155개 통과** | [전체 로그](../../benchmarks/results/authoring-prototypes/2026-11-11/aot-contracts-01.json) |
| AST/AOT 차등 검사 | 3개 시나리오 통과: 17단계 출력/카운터, runtime 진단/배치/ID/range/lazy select, Session 입력·이동·종료 | 같은 로그의 `dsl_aot_equivalence_contracts` |
| native 생성기 부정 검사 | 문법·이름·타입 오류의 행/열, 기존 output 보호, 재생성 멱등성과 함수명 중복 거부 | 위 Python 검사 10개 중 생성기 검사 2개 |
| 별도 AST 배포 exe | 17개 frame, frontend 2회·해석 17개 | [실행](../../benchmarks/results/authoring-prototypes/2026-11-11/aot-ast-deployed-01/summary.json), [원시](../../benchmarks/results/authoring-prototypes/2026-11-11/aot-ast-deployed-01/recording.json) |
| 별도 AOT 배포 exe | 17개 frame, **frontend 0회·native 17개** | [실행](../../benchmarks/results/authoring-prototypes/2026-11-11/aot-native-deployed-01/summary.json), [원시](../../benchmarks/results/authoring-prototypes/2026-11-11/aot-native-deployed-01/recording.json) |

별도 새 build에서 만든 두 배포 실행 파일의 frame/node/paint도 타입까지 일치했다.
오류 차등 검사는 DSL 위치·코드·메시지까지 대조하며 한글·따옴표·역슬래시와 lazy branch를 포함한다.
실행 경로 카운터는 first-party 계측이며 source/binary/receipt 해시 및 source 검토와 함께 해석한다.
binary에서 모든 frontend 문자열/정의가 제거됐다는 뜻은 아니다.

## 실행 비용 결과

Windows/MSVC 19.44/Release, SDK·경쟁 프레임워크 OFF다. 전체 회귀를 끝낸 뒤 profiler를 실행했다.
mode당 새 process 3회, process당 준비 10/측정 30 cycle로 **원시 240개·측정 180개**를 저장했다.
각 cycle의 frontend/frame 카운터와 전체 trace wire 호환성 hash가 규약에 맞았다.
[요약](../../benchmarks/results/authoring-prototypes/2026-11-11/aot-cost-pilot-01/summary.json) ·
[원시 CSV](../../benchmarks/results/authoring-prototypes/2026-11-11/aot-cost-pilot-01/samples.csv) ·
[controller](../../benchmarks/results/authoring-prototypes/2026-11-11/aot-profile-controller-01.json)

아래는 세 process의 측정 중앙값을 다시 중앙값으로 집계한 값이다.

| 지표 | AST interpreter | C++ AOT |
|---|---:|---:|
| 두 Session 준비 경과 (ms) | 0.114050 | 0.013550 |
| 전체 17단계 과제 경과 (ms) | 0.224600 | 0.225000 |
| process private memory (KiB) | 1,060 | 960 |

준비 구간에서 AST 해석기는 DSL frontend를 실행하지만 AOT는 실행하지 않는다.
과제 수행에는 domain 갱신·검사, 논리 node/paint 생성·복사, Session 해제가 포함되며 JSON/hash는 제외한다.
순수 UI CPU/layout·GPU·OS 표시 시간은 아니다. 메모리는 계측·host·allocator를 포함한 process snapshot이다.
working set과 process-lifetime peak도 원시에 남겼고 한 과제의 delta로 해석하지 않았다.
PC의 다른 작업·스케줄링·cache를 통제하지 않은 예비 표본이므로 일반적인 우열·tail latency를 판단하지 않는다.

## 빌드·배포 관찰

각각 **새 build 디렉터리, BUILD_TESTING=OFF, parallel 2, 배포 exe target만 빌드, n=1**이다.
AOT는 native frontend bootstrap·생성·C++ 컴파일, AST는 source embed·C++ host 컴파일을 포함한다.
fresh directory를 cold OS/cache라고 부르지 않는다.

| 지표 | AST interpreter | C++ AOT |
|---|---:|---:|
| target build process 경과 (s) | 4.426 | 7.487 |
| 배포 exe bytes | 170,496 | 156,160 |

configure 경과는 build와 분리했다. AOT build-time frontend exe는 176,128 bytes,
생성 header는 15,022 bytes였다. 배포 exe bytes는 DLL/CRT/PDB를 포함한 전체 패키지 크기가 아니다.
빌드 순서·cache·다른 PC 작업의 영향을 분리하지 않은 한 번의 관찰이므로 평균/성능 순위로 쓰지 않는다.
[AST configure](../../benchmarks/results/authoring-prototypes/2026-11-11/aot-buildcost-ast-configure-01.json) ·
[AST build](../../benchmarks/results/authoring-prototypes/2026-11-11/aot-buildcost-ast-build-01.json) ·
[AOT configure](../../benchmarks/results/authoring-prototypes/2026-11-11/aot-buildcost-native-configure-01.json) ·
[AOT build](../../benchmarks/results/authoring-prototypes/2026-11-11/aot-buildcost-native-build-01.json) ·
[해시·자료 감사](../../benchmarks/results/authoring-prototypes/2026-11-11/aot-audit-01.json)

## 다음 검증

P2-04의 반복 clean/incremental build와 AOT compiler 진단의 DSL source mapping, 배포 경계가 남아 있다.
named component/동일 변경 과제·확장 workload와 세부 allocation/CPU 비용은 P2-12에서 보강한다.
현재 생성 경로는 host에서 실행하는 compiler 도구를 사용하므로 cross-compile host-tool 분리는 후속이다.
조건부 갱신·focus/IME/접근성·shaping/pixel/GPU도 미완료이며 G2·제품용 Core·최종 문법은 미판정이다.

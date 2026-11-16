# P2-04 증분 빌드·native 진단 연결 결과

실행일: **2026-11-16 · Asia/Seoul**. 소스: `0acc038`.
**AOT 의존성 분리, source map과 세 회차의 제한된 증분 시나리오 검증 완료**.
원본 소스는 수정하지 않고 `out`의 복사본으로 실험했다. 전체 headless **CTest 20개·Python 164개가 통과**했다.
[사전 규약](DSL_INCREMENTAL_PROTOCOL.md) · [구현과 명령](../../prototypes/declarative-dsl/DIAGNOSTICS.md)

## 바뀐 동작

기존에는 `app.hpp`가 원문 DSL embed를 포함해 native frontend와 AOT host에도 그 의존성이 전파됐다.
원문 factory를 `interpreted.hpp`로 분리하고 domain 입력·source embed·AOT 생성 target을 나눴다.
이제 AOT target만 빌드할 때 embed header를 만들지 않으며, `.gui` 변경이 frontend 도구의 재컴파일을
요구하지 않는다. 성공 stamp로 생성 단계의 완료를 기록하고 native header는 내용이 다를 때만 쓴다.

생성 C++에는 DSL 표현식별 `#line`과 source anchor를 넣고 나머지 코드는 generated header의 물리 행으로
되돌린다. sidecar map은 DSL/생성 header SHA-256과 DSL 행·바이트 열·생성 C++ 범위·문맥을 연결한다.
동일 DSL 행에 복수 anchor가 있으면 column을 추정하지 않고 `ambiguous`와 후보 목록을 반환한다.
관련 없는 C++ 오류는 원문 그대로 `unmapped`다. compiler column은 DSL column과 분리한다.

## 실제 native compiler 진단

Windows/MSVC에서 별도 probe를 구성했다. 유효한 DSL의 생성 C++에 대해 lookup API 이름만 macro로
바꿔 native compile 오류를 유도했고, DSL **4행 11열의 text 표현식**으로 연결됐다.
별도의 `probe.cpp` static_assert 오류는 DSL에 연결되지 않았으며, 정상 probe의 build도 통과했다.
이 두 실패는 사전 정의한 부정 검사다. 자연 발생한 DSL 결함이나 사람이 오류를 찾은 시간으로 세지 않는다.
[probe 요약](../../benchmarks/results/authoring-prototypes/2026-11-16/source-map-01/summary.json) ·
[native 원시 실패](../../benchmarks/results/authoring-prototypes/2026-11-16/source-map-01/compile-mapped.json) ·
[연결 결과](../../benchmarks/results/authoring-prototypes/2026-11-16/source-map-01/diagnostics-mapped.json) ·
[기반 C++ 오류](../../benchmarks/results/authoring-prototypes/2026-11-16/source-map-01/diagnostics-infrastructure.json) ·
[DSL 원문](../../benchmarks/results/authoring-prototypes/2026-11-16/source-map-01/probe_view.gui) ·
[생성 header](../../benchmarks/results/authoring-prototypes/2026-11-16/source-map-01/generated_probe.hpp) ·
[source map](../../benchmarks/results/authoring-prototypes/2026-11-16/source-map-01/generated_probe.map.json)

SHA-256이 맞지 않는 header/source, 누락·중복 map, 잘못된 위치 타입, ambiguous 행과 물리 C++ 범위,
archive 옆의 동일 hash 소스 복사본을 검사했다. GNU 형식은 Python parser 검사이며 실제 GCC 실행은 아니다.

## 세 회차 증분 검증

소스 manifest를 byte 그대로 복사하고 AST/AOT를 서로 다른 새 build 디렉터리에 구성했다.
BUILD_TESTING·SDK·경쟁 프레임워크·Builder는 OFF, Release/parallel 2다. bootstrap 각 1회와 여섯
단계×3회×2경로를 합해 **38개 build process**를 검증했다.
[요약](../../benchmarks/results/authoring-prototypes/2026-11-16/incremental-01/summary.json) ·
[build 원시 CSV](../../benchmarks/results/authoring-prototypes/2026-11-16/incremental-01/builds.csv) ·
[controller](../../benchmarks/results/authoring-prototypes/2026-11-16/incremental-controller-01.json)

| 단계 | 확인한 동작 |
|---|---|
| no-op | 양쪽 object/exe·AOT frontend/header/stamp가 바뀌지 않음 |
| view 뒤 주석 추가 | AOT frontend/object/exe/header 유지. 원본 hash가 바뀐 map과 성공 stamp만 갱신 |
| 주석 상태 no-op | 생성 command도 다시 실행하지 않음 |
| 제목 변경 | 양쪽 host object 재빌드. 새 제목을 포함한 17단계 기록과 일치 |
| 구문 오류 | AOT build-time 거부 3회, AST build 후 runtime 거부 3회 |
| 복구 | 양쪽 재빌드 뒤 기존 17단계 기록으로 복귀 |

총 **32개 성공 recording·544개 frame**을 확인했다. AOT build 실패 후에는 기존 유효
header/object/exe의 hash·mtime이 유지됐고 그 이전 exe를 실행하지 않았다.
실험이 끝난 뒤 원본 source manifest가 시작과 동일함을 확인했다.
snapshot의 Git commit은 부모 repo의 anchor이며 실제 변이 입력은 각 receipt의 snapshot source hash로 기록한다.
성공한 AOT case의 `.gui`·생성 header/map을 보존했다. 구문 오류 변이는 receipt의 source hash와
등록된 변이 규칙으로 재현할 수 있다. 이 변이는 제품 원본 UI에 반영하지 않았다.

아래는 각 case의 세 build process 경과 중앙값이다. configure/bootstrap과 분리한 CMake/MSBuild 시간이다.

| 단계 (s) | AST | AOT |
|---|---:|---:|
| no-op | 2.495 | 2.654 |
| view 뒤 주석 추가 | 5.060 | 2.681 |
| 제목 변경 | 5.061 | 4.984 |
| 원래 소스 복구 | 4.972 | 4.913 |

다른 PC 작업·OS/cache를 통제하지 않은 세 회차 관찰이며 일반 빌드 속도 순위가 아니다.
의존성 동작은 시간뿐 아니라 object/header/frontend/stamp의 hash·mtime과 실제 출력을 대조해 판단했다.
view 앞의 줄 추가 등 위치를 바꾸는 주석은 `#line` 갱신이 필요하므로 같은 재빌드 결과를 약속하지 않는다.

## 회귀·자료 검증과 남은 범위

[구성](../../benchmarks/results/authoring-prototypes/2026-11-16/incremental-configure-01.json) ·
[빌드](../../benchmarks/results/authoring-prototypes/2026-11-16/incremental-build-01.json) ·
[CTest 20개/Python 164개](../../benchmarks/results/authoring-prototypes/2026-11-16/incremental-contracts-01.json) ·
[출처·통계 감사](../../benchmarks/results/authoring-prototypes/2026-11-16/incremental-audit-01.json)

이 결과는 고정된 제목·주석·오류·복구 변이와 MSVC에 한정된다. 반복 clean build, 일반 native compiler 오류의
모든 source mapping, IDE 연동·cross-compile host tool은 후속이다. source map의 모호한 열도 남겨 둔다.
다음은 DSL component 재사용과 Builder/DSL의 동일 변경 과제를 보강하는 P2-12다.
OS 입력/IME/접근성·픽셀/GPU·통제 생산성/성능 비교와 G2·최종 Core/문법 선정은 계속 미완료다.

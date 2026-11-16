# P2-12 Hybrid 규모별 구간 비교 결과

실행일: **2026-11-16 · Asia/Seoul**. 구현 소스: `2783d67`.
Builder·DSL AST(shared)·DSL AOT(shared)·Hybrid의8/32/128개 row를 같은 oracle로 검증하고 순차 pilot을 실행했다.
전체 **CTest75개·Python264개**가 통과했다. 본 pilot은 **새 process36개·468 cycle·1,404 frame**이며
warmup 제외 **360 cycle·1,080 frame**을 집계했다. 별도 check는12 process·24 cycle·72 frame이다.
[규약·명령](HYBRID_SCALE_PROTOCOL.md) · [기계 규약](../../fixtures/authoring-hybrid-scale.json) ·
[출처 감사](../../benchmarks/results/authoring-prototypes/2026-11-16/hybrid-scale-audit-01.json)

## 추가한 구현과 동등성

Hybrid의 기존 독립 DynamicList/View를 공통 scale host에 연결했다. 새 native target은
`gui_authoring_scale_hybrid`다. 기존 기본 세 경로 실행과 scope 연구를 유지하고 `--include-hybrid`를
명시했을 때 네 실행 파일을 모두 요구한다. 하나라도 없으면 실패하며 자동 제외하지 않는다.
네 실행 파일은 `--comparison`에서 확장 규약 hash·실제 execution_policy를 출력한다.
DSL은 shared-environment만 허용해 copy 경로와 섞이지 않게 했다.

각 cycle은 새 model/view→initial→마지막 ID의 실제 Increment callback→updated→idle이다.
전체 row를 생성하므로 node2N+2, paint4N+3개이며 화면 밖 항목도 포함한다. 가상화·GPU/pixel 실험이 아니다.
각 process 첫 cycle의 전체3 frame, pilot108개 witness를 oracle과 대조했고 매 cycle의 JSON bytes 길이/
FNV-1a64·node/paint 수·실행 통계를 검사했다. 독립 check 자료를 본 통계와 합치지 않았다.

Hybrid의 실제 객체에서 cycle당 native_frames3·style revision1·style 읽기 시도1/성공1을 기록했다.
owner를 해제한 뒤 저장한 callback이 거부되는 것도 확인했다. Builder는 rebuild2·논리 created/
destroyed=2N+2·종료 live0, DSL은 frontend/해석/compiled 경로를 검증했다.
기존 기준·동적 목록·host 상태·style rollback과 scope 실험도 전체 회귀에서 통과했다.

## 관찰한 구간 비용

각 process의 warmup3 cycle을 빼고 sample10개 중앙값을 구한 뒤 회차별 process 중앙값3개를 집계했다.
아래 단위는 **ms**, 값은 그 중앙값이다. prepare+record는 각 sample에서 먼저 합산했다.
이는 로컬 예비 측정이며 아키텍처/프레임워크의 일반 순위로 사용하지 않는다.

| row 수 | 경로 | construct | dispatch | 갱신 prepare+record | idle prepare+record | 갱신 serialize |
|---:|---|---:|---:|---:|---:|---:|
| 8 | Builder | 0.00165 | 0.00080 | 0.02060 | 0.00480 | 0.06475 |
| 8 | DSL AST(shared) | 0.06765 | 0.00650 | 0.02800 | 0.02775 | 0.06645 |
| 8 | DSL AOT(shared) | 0.02850 | 0.00765 | 0.03050 | 0.02985 | 0.06790 |
| 8 | Hybrid | 0.19390 | 0.00165 | 0.02080 | 0.02185 | 0.06675 |
| 32 | Builder | 0.00505 | 0.00330 | 0.13515 | 0.03400 | 0.26500 |
| 32 | DSL AST(shared) | 0.11650 | 0.02190 | 0.14605 | 0.14955 | 0.26815 |
| 32 | DSL AOT(shared) | 0.08430 | 0.02845 | 0.20900 | 0.18850 | 0.29845 |
| 32 | Hybrid | 0.28545 | 0.00565 | 0.10205 | 0.10150 | 0.26435 |
| 128 | Builder | 0.01725 | 0.00850 | 0.50270 | 0.15475 | 1.01440 |
| 128 | DSL AST(shared) | 0.22100 | 0.07570 | 0.63260 | 0.57760 | 1.03030 |
| 128 | DSL AOT(shared) | 0.15040 | 0.05945 | 0.55885 | 0.59370 | 1.02870 |
| 128 | Hybrid | 0.45410 | 0.03545 | 0.51380 | 0.44255 | 1.07050 |

128개에서 Hybrid의 갱신 frame 산출은0.51380ms, idle은0.44255ms였다.
Builder의 idle은0.15475ms였으며 기존 노드를 재사용한다. Hybrid와 DSL의 idle은 새 snapshot을 생성한다.
Hybrid construct0.45410ms에는 매 cycle 외부 style 파일 읽기·parse·등록 fixture preflight가 포함된다.
style을 공유해 읽기를 생략하는 대안은 이번에 적용하지 않았다. 모든 회차의 분산과 개별 구간은 원시 자료에 있다.
[전체 sample CSV](../../benchmarks/results/authoring-prototypes/2026-11-16/hybrid-scale-pilot-01/samples.csv) ·
[process 중앙값 CSV](../../benchmarks/results/authoring-prototypes/2026-11-16/hybrid-scale-pilot-01/process-medians.csv) ·
[원시 요약](../../benchmarks/results/authoring-prototypes/2026-11-16/hybrid-scale-pilot-01/summary.json)

## 지원·미계측 경계

| 항목 | 이번 확인 범위 |
|---|---|
| construct | 입력/model/view 구성, AST frontend 또는 Hybrid의 fresh Styles/file I/O/parse/preflight 포함 |
| dispatch | handle 조회·callback·transaction 모델 복사/검색/검사/갱신. 순수 값 대입 시간이 아님 |
| prepare | Builder description/layout/reconcile; DSL/Hybrid 평가·node/paint·handler/snapshot 구성 |
| record | Builder node 복사/paint 생성, DSL/Hybrid는 Frame 복사 |
| 순수 layout | independent_layout_ms:null. prepare 단독은 공통 layout 시간으로 비교하지 않음 |
| 메모리 | allocation_bytes:null. peak memory/heap allocation 바이트·횟수 미계측 |
| 복사 | 모델 transaction 사본 수와 컨테이너/문자열 사본 수는 미계측. 구간 내 복사 비용은 시간에 포함 |
| 수명/노드 | Builder 논리 node 계수만 제공. DSL/Hybrid retained 계수 null은 미지원이며 0이 아님 |

teardown·hash·정확성 검사·profile 출력/파일 I/O는 시간 밖이다. prepare/record 내부의 allocator·복사·
이전 snapshot 해제는 포함한다. 다른 PC 작업·affinity/cache·scheduler를 통제하지 않았으며 작은 구간은
clock/부하 영향을 받는다. 기존 scale 보고서의 과거 DSL copy 수치와 이번 shared 수치는 다른 구현/
실행군이므로 직접 합산하거나 변경 원인의 비중을 추정하지 않는다.

## 출처·검증과 남은 작업

Windows/MSVC19.44·Release·parallel2. 전체 build/CTest를 끝낸 뒤 check와 pilot을 순차 실행했다.
SDK/경쟁 framework는 OFF이고 전경 창은 사용하지 않았다. source manifest/commit·실제 command·
exe/profile/process receipt SHA-256을 연결하고,48개 새 process의 모든 통계와 CSV를 다시 계산했다.
기계 규약2개·실제 외부 style·생성 domain header2개를 원시 bytes로 보존했다.
[전체 회귀](../../benchmarks/results/authoring-prototypes/2026-11-16/hybrid-scale-contracts-01.json) ·
[구성](../../benchmarks/results/authoring-prototypes/2026-11-16/hybrid-scale-configure-01.json) ·
[빌드](../../benchmarks/results/authoring-prototypes/2026-11-16/hybrid-scale-build-01.json) ·
[별도 check](../../benchmarks/results/authoring-prototypes/2026-11-16/hybrid-scale-check-01/summary.json)

[상세 현황](../ROADMAP_STATUS.md#p2-12)에 이번 네 경로 규모 pilot을 **완료**로 표시했다.
다음은 **모델 transaction 복사 계수 규약·계측 — 착수대기**다. 계수와 timing을 분리하고 실제 지원/
미지원·동일 출력/rollback 조건을 먼저 고정한다. 일반 중첩 state 수명·State/Layout/Rendering 대안,
메모리/순수 layout 분리와 통제된 작성/진단/비용 비교가 남아 P2-12/G2/제품용 Core는 계속 미완료다.

# P2-12 과거 모델 보존 비용 결과

실행일: **2026-11-17 · Asia/Seoul**. 구현 소스: `caf2315`.
전체 **CTest95개·Python318개**가 통과했다. counter-free pilot은 **108 process·1,404 cycle·7,020 current Frame**,
warmup 제외 **1,080 cycle·5,400 current Frame**이다. 모든 현재 출력 bytes/hash와 첫 cycle 전체 witness540개를
검사했다. 정확성 전용 check는 **36 process·360 current Frame + 540 history replay Frame**이며 재생 전체 witness270개를
별도 보존했다. check timing과 pilot은 섞지 않았다.
[규약·명령](HYBRID_ROW_HISTORY_PROTOCOL.md) · [기계 규약](../../fixtures/hybrid-row-history.json) ·
[출처 감사](../../benchmarks/results/authoring-prototypes/2026-11-17/hybrid-history-audit-01.json)

## 무엇을 보존했는가

8/32/128 row에서 value와 structure의 현재 화면/입력을 기존 비용 규약과 동일하게 유지했다.
한도0/1/4의 같은 FIFO에 **Model 복사본**을 보존한다. whole은 row payload를 복사하고 shared는 불변 Table root를
참조한다. initial과 각 성공 mutation 뒤, prepare 전에 캡처하며 idle은 새 버전이 아니다. 현재 버전도 한도에
포함하므로 한도1을 undo 1단계로 해석하지 않는다. value는 총2개 버전이라 한도4도 최대2개, structure는
clear의 빈 버전을 포함해6개 버전이라 한도1/4 모두 제거가 발생한다.

같은 vector<Entry>가 model_ms 안에서 limit+1 슬롯을 reserve한다. capture 직후 잠깐 한도+1개가 있고,
별도 eviction에서 첫 버전 해제·나머지 Entry move·마지막 moved-from Entry 소멸을 처리한다.
한도0도 빈 History 객체는 생성/종료하므로 이전 no-history host의 timing과 같은 반복군으로 합치지 않았다.
이 경로는 연구용이며 제품 Core/기본 모델/일반 history·undo API로 승격하지 않았다.

## 정확성·소유권

[전용 host](../../prototypes/common/row_history_main.cpp)는 row/model/scope counter flag를 컴파일 거부한다.
4개 history target의 실제 Release 정의와 기존12개 target의 분리를 확인했다. pilot에는 history 별도 렌더링,
root_snapshot·identity/weak row observer가 없다. 보존 개수와 step ID는 실제 FIFO에서 읽는다.

check는 매 phase 뒤, 그리고 원래 owner 종료 뒤에 남은 각 Model로 새 View/동일 style을 구성해 당시
step/event의 전체 Frame을 재생했다. 모든 cycle의 replay hash와 첫 cycle의 전체 witness가 독립 oracle과
일치했다. owner 종료 뒤 원래 handle은 거부됐다. 재생의 모델 사본·style read/렌더링은 check에만 있다.
[native unit](../../tests/hybrid_row_history_tests.cpp)은 FIFO 경계/불법 호출·실패 capture의 기존 상태 보존,
과거 Frame/owner 종료 뒤 화면 불변, eviction/최종 해제 뒤 실제 shared Row/Table weak expiration을 확인했다.
[whole unit 원본](../../benchmarks/results/authoring-prototypes/2026-11-17/hybrid-history-ownership-whole-01.json) ·
[shared unit 원본](../../benchmarks/results/authoring-prototypes/2026-11-17/hybrid-history-ownership-shared-01.json) ·
[check 전체](../../benchmarks/results/authoring-prototypes/2026-11-17/hybrid-history-check-01/summary.json)

## 관찰한 값 변경 비용

아래 단위는 **ms**다. process의 sample10 중앙값을 구한 뒤 독립 process3개 중앙값의 중앙값을 표시했다.
history 합계도 각 sample에서 먼저 합한 뒤 집계한다. `—`는 실행 구간이 없다는 뜻이다.
**0.00000은 실제 clock 차이/중앙값 또는 표시 정밀도 때문에 나온 기록이며 비용0·무할당을 뜻하지 않는다.**
특히 짧은 shared capture에 양수 분해능이 부족해 상대 절감률이나 배수를 계산하지 않는다.

| row 수 | 한도 | 방식 | 초기 capture | 값 갱신 | owner 종료 | history 최종 해제 | history 합계 |
|---:|---:|---|---:|---:|---:|---:|---:|
| 8 | 0 | whole | — | 0.00165 | 0.00520 | 0.00010 | 0.00010 |
| 8 | 0 | shared | — | 0.00215 | 0.00380 | 0.00010 | 0.00010 |
| 8 | 1 | whole | 0.00010 | 0.00165 | 0.00295 | 0.00020 | 0.00060 |
| 8 | 1 | shared | 0.00000 | 0.00180 | 0.00425 | 0.00030 | 0.00060 |
| 8 | 4 | whole | 0.00010 | 0.00150 | 0.00365 | 0.00030 | 0.00060 |
| 8 | 4 | shared | 0.00000 | 0.00165 | 0.00290 | 0.00050 | 0.00050 |
| 32 | 0 | whole | — | 0.00550 | 0.01035 | 0.00030 | 0.00030 |
| 32 | 0 | shared | — | 0.00585 | 0.01380 | 0.00010 | 0.00010 |
| 32 | 1 | whole | 0.00025 | 0.00515 | 0.01005 | 0.00030 | 0.00090 |
| 32 | 1 | shared | 0.00000 | 0.00605 | 0.01085 | 0.00120 | 0.00195 |
| 32 | 4 | whole | 0.00030 | 0.00600 | 0.01300 | 0.00050 | 0.00100 |
| 32 | 4 | shared | 0.00000 | 0.00555 | 0.01170 | 0.00140 | 0.00150 |
| 128 | 0 | whole | — | 0.02545 | 0.04765 | 0.00015 | 0.00015 |
| 128 | 0 | shared | — | 0.02610 | 0.04840 | 0.00020 | 0.00020 |
| 128 | 1 | whole | 0.00060 | 0.02645 | 0.04065 | 0.00145 | 0.00445 |
| 128 | 1 | shared | 0.00000 | 0.02460 | 0.03845 | 0.00645 | 0.00825 |
| 128 | 4 | whole | 0.00070 | 0.02740 | 0.04425 | 0.00275 | 0.00515 |
| 128 | 4 | shared | 0.00000 | 0.02395 | 0.04190 | 0.00425 | 0.00430 |

128개·한도1의 history 합계는 whole0.00445/shared0.00825ms, 한도4는 whole0.00515/shared0.00430ms였다.
shared capture가 작게 기록돼도 최종 해제까지 포함한 비용이 항상 낮지는 않았다. 최종 current root를
history가 보유하면 owner 종료 시 row/Table의 마지막 소유권이 history에 남을 수 있다. 이 수명 경계는
unit으로 확인했지만 각 비용 차이의 원인별 비중은 별도 분해하지 않았다.

## 관찰한 구조 변경 비용

| row 수 | 한도 | 방식 | clear mutation | clear eviction | owner 종료 | history 최종 해제 | history 합계 |
|---:|---:|---|---:|---:|---:|---:|---:|
| 8 | 0 | whole | 0.00050 | — | 0.00190 | 0.00000 | 0.00000 |
| 8 | 0 | shared | 0.00050 | — | 0.00190 | 0.00010 | 0.00010 |
| 8 | 1 | whole | 0.00040 | 0.00010 | 0.00220 | 0.00010 | 0.00125 |
| 8 | 1 | shared | 0.00025 | 0.00020 | 0.00185 | 0.00020 | 0.00110 |
| 8 | 4 | whole | 0.00050 | 0.00010 | 0.00240 | 0.00040 | 0.00145 |
| 8 | 4 | shared | 0.00020 | 0.00020 | 0.00190 | 0.00065 | 0.00125 |
| 32 | 0 | whole | 0.00085 | — | 0.00225 | 0.00010 | 0.00010 |
| 32 | 0 | shared | 0.00135 | — | 0.00220 | 0.00010 | 0.00010 |
| 32 | 1 | whole | 0.00080 | 0.00020 | 0.00280 | 0.00010 | 0.00220 |
| 32 | 1 | shared | 0.00040 | 0.00105 | 0.00280 | 0.00020 | 0.00270 |
| 32 | 4 | whole | 0.00135 | 0.00050 | 0.00270 | 0.00065 | 0.00305 |
| 32 | 4 | shared | 0.00030 | 0.00045 | 0.00245 | 0.00150 | 0.00245 |
| 128 | 0 | whole | 0.00665 | — | 0.00490 | 0.00025 | 0.00025 |
| 128 | 0 | shared | 0.00520 | — | 0.00480 | 0.00015 | 0.00015 |
| 128 | 1 | whole | 0.00470 | 0.00105 | 0.00370 | 0.00025 | 0.01115 |
| 128 | 1 | shared | 0.00090 | 0.00455 | 0.00370 | 0.00020 | 0.00820 |
| 128 | 4 | whole | 0.00660 | 0.00250 | 0.00435 | 0.00960 | 0.02175 |
| 128 | 4 | shared | 0.00065 | 0.00140 | 0.00320 | 0.00410 | 0.00665 |

128개·한도4에서 shared의 clear는0.00065ms, 최종 history 해제는0.00410ms였다.
한도0의 clear0.00520ms만과 비교해 전체 해제 비용이 사라졌다고 결론짓지 않는다. 한도1의 clear eviction은
shared0.00455ms로 같은 행 수의 한도4 0.00140ms보다 높았다. old root를 남기는 위치에 따라 마지막 행
소유권이 끊기는 단계가 달라질 수 있다는 해석은 구현/수명 관찰을 바탕으로 한 추론이다.
구조128개·한도4의 history 합계는 whole0.02175/shared0.00665ms였지만 같은 크기 값 갱신의 한도1과
관찰이 달랐다. 보존 수·변경 패턴에 독립적인 일반 승자는 판정하지 않는다.

## 구간과 미측정 범위

style read/parse/preflight, 입력/Model/View와 FIFO reserve, mutation, capture, 필요한 eviction,
Frame prepare/record/serialize/release, 원래 owner 종료, 최종 history·weak handle 해제를 분리했다.
history_work_ms는 capture+evict+history_release이며 reserve는 model_ms에 있다. recorded_work_ms는
기록 구간의 sample별 합이며 전체 cycle wall time이 아니다. check replay·hash/witness·metric map과
history ID 배열/profile I/O는 시간 밖이고 검사 자체의 cache 영향은 남는다.

value 종료는 N개 row이고 structure 종료는1개 row다. structure clear가 history의 과거 행을 모두 해제하는
것도 아니다. teardown만 떼어 비교하거나 서로 다른 최종 row 수를 같은 조건으로 비교하지 않는다.
allocation_bytes/memory_bytes/independent_layout_ms는 모두 **null**이다. 포인터/행 개수를 실제 heap/peak
바이트로 바꾸지 않았으며 이번 결과는 메모리 절감률을 입증하지 않는다.

동일 입력 style 시간이 달라질 수 있고 다른 PC 작업/CPU affinity/cache/scheduler를 통제하지 않았다.
보존을 추가한 군의 recorded_work가 더 낮게 나오는 경우도 보존 자체의 성능 개선으로 해석하지 않는다.
작은 구간의0 기록, process3회라는 표본 수, 짧은 문자열과 고정 입력도 일반화 한계다.
[모든 sample CSV](../../benchmarks/results/authoring-prototypes/2026-11-17/hybrid-history-pilot-01/samples.csv) ·
[process 중앙값·범위 CSV](../../benchmarks/results/authoring-prototypes/2026-11-17/hybrid-history-pilot-01/process-medians.csv) ·
[모든 구간·회차 통계](../../benchmarks/results/authoring-prototypes/2026-11-17/hybrid-history-pilot-01/summary.json)

## 재현·회귀와 남은 작업

MSVC19.44.35228.0·Windows x64·Release·parallel2로 빌드했다. SDK/경쟁 framework OFF이며 전경 창은 쓰지 않았다.
전체 회귀 후 108개 process를 순차 실행했고 동시에 다른 build/test/benchmark를 실행하지 않았다.
source/명령/fixture/compiler/exe/receipt/profile SHA-256을 연결하고 모든 통계·두 CSV를 재계산했다.
기존 구조12 process/252 trace Frame·별도 teardown12, 비보존 cost check12 process/120 Frame도 통과했다.
[전체 회귀](../../benchmarks/results/authoring-prototypes/2026-11-17/hybrid-history-contracts-01.json) ·
[구성](../../benchmarks/results/authoring-prototypes/2026-11-17/hybrid-history-configure-01.json) ·
[빌드](../../benchmarks/results/authoring-prototypes/2026-11-17/hybrid-history-build-01.json) ·
[실제 target 분리](../../benchmarks/results/authoring-prototypes/2026-11-17/hybrid-history-build-separation-01.json) ·
[구조 회귀](../../benchmarks/results/authoring-prototypes/2026-11-17/hybrid-history-structure-regression-01/summary.json) ·
[비보존 회귀](../../benchmarks/results/authoring-prototypes/2026-11-17/hybrid-history-prior-cost-check-01/summary.json)

[상세 로드맵](../ROADMAP_STATUS.md#p2-12)에 이번 보존 root 비용 pilot을 **완료**로 표시했다.
다음은 **초기/보존 모델 메모리 계측 규약 — 착수대기**다. 포함 allocator/문자열/control block·관측자 영향과
실제 할당/해제·live/peak 바이트의 의미를 먼저 고정한다. 순수 layout·일반 중첩 수명·State/Layout/Rendering
대안·통제 작성/진단 비교도 남아 P2-12/G2/제품 Core는 계속 미완료다.

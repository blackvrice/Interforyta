# Phase 1 종합 검토와 G1 판정

검토일: **2026-11-11 · Asia/Seoul**. 판정: **G1 내부 검토 통과 — 독립 후보 실험 착수 가능**.
검토자는 이 작업을 수행한 에이전트다. 독립된 사람의 평가·제품 승인·최종 작성 방식 선정은 아니다.
각 이전 보고서의 당시 미완료 표시는 역사적 기록으로 유지하며, 현재 G1 판정은 이 문서에 따른다.

## 판정 근거

[로드맵의 G1](../ROADMAP.md#6-phase-1--경쟁-프레임워크-실제-구현과-실험)은 핵심 네 대상의 Settings,
가능한 Dashboard/Editor와 변경 과제, 생산성·runtime의 실제 값 **또는 구체적 미실행 사유**,
코드·화면·실패 기록을 요구한다. 모든 성능·생산성 실험 완료를 통과 조건으로 정하지 않았다.
아래의 제한과 결측을 유지한 채 P2-01~05의 독립 실험에 진입한다. Phase 1의 개별 미완료 작업을
완료로 변경하거나 최종 순위를 산출하지 않는다.

| G1 항목 | 확보한 근거 | 범위와 미완료 |
|---|---|---|
| 네 대상 Settings | [보고서](09-COMPETITOR-IMPLEMENTATIONS.md), [76개 검사](../../benchmarks/results/settings/2026-10-27/matrix-01/summary.json) | framework 입력/포커스·확정 UTF-8·공통 색상. OS IME·접근성·DPI는 미검증 |
| 가능한 Dashboard/Editor | [Dashboard](DASHBOARD_REPORT.md), [결과](../../benchmarks/results/dashboard/2026-10-28/matrix-02/summary.json), [Editor](EDITOR_REPORT.md), [결과](../../benchmarks/results/editor/2026-10-28/matrix-01/summary.json) | 각 76개 검사. bounded list의 native/custom 차이, 고정 3-pane, 실제 GPU viewport·docking 미완료 |
| 변경·실패·복구 | [M1](M1_REPORT.md), [D1](DEBUG_BINDING_REPORT.md), [D1 결과](../../benchmarks/results/debug-binding/2026-10-28/summary.json) | M1 76개, 기존 UI 회귀 포함 304개. 단일 AI·고정 순서·n=1. 알려진 오류 검출/복구이며 blind 진단이 아님 |
| 실제 runtime 값 | [R1](RUNTIME_STARTUP_REPORT.md), [40개 표본](../../benchmarks/results/runtime-startup/2026-10-28/matrix-01/summary.json), [R2](RUNTIME_LIST_REPORT.md), [36,000개 요청](../../benchmarks/results/runtime-list/2026-10-28/matrix-01/summary.json) | 시작→관찰 marker와 목록 요청→관찰. TTFI·display·순수 layout/CPU/GPU 비용과 다름 |
| 실패와 미실행 사유 | [R3](RUNTIME_IDLE_REPORT.md), [pilot](../../benchmarks/results/runtime-idle/2026-10-28/pilot-06/summary.json), [실패 본 실행](../../benchmarks/results/runtime-idle/2026-10-28/matrix-01/summary.json) | pilot 통과, 본 실행 실패·중단 보존. PC 사용 중 전경 유지가 어려워 재측정 보류 |
| 후속 생성·배치·갱신 | [R4](RUNTIME_COMPONENTS_REPORT.md), [반복 결과](../../benchmarks/results/runtime-components/2026-11-11/offscreen-rml-viewport-01/summary.json), [오프라인 대조](../../benchmarks/results/runtime-components/2026-11-11/archive-comparison-01.json) | 새 process 36개·측정 288개·집계 552개. 서로 다른 backend, 표시/입력 성능 미완료 |

이번 검토에서 위 Settings/Dashboard/Editor/D1/R1/R2 summary의 `passed`, R3 pilot의 `passed`와
본 실행의 `failed`를 직접 확인했다. 원래 UI 검사를 이번에 다시 실행한 것은 아니다.
최신 R4 자료는 이전 단계에서 원시 기록·CSV·통계·PNG 해시를 다시 대조했다.
코드와 이미지의 자세한 범위·한계는 각 실험 보고서와 실제 receipt를 따른다.

## 독립 후보에서 검증할 가설

아래는 현재 자료에서 도출한 **검증 가설**이다. 경쟁 프레임워크의 일반적 우열이나 채택 결론이 아니다.

| 관찰 | Phase 2 가설 | 확인할 반례·비용 |
|---|---|---|
| 네 작성 방식 모두 공통 기능·M1 변경을 구현했다 | C++ Builder와 DSL 모두 같은 출력 계약을 달성할 수 있다 | 작성 코드·도구 준비·빌드·진단 비용을 실제 후보별로 기록 |
| D1에서 C++ 상태와 표시 값의 불일치를 검출했다 | 상태→관찰→그리기를 별도로 검사하면 stale 갱신을 드러낼 수 있다 | 자동 binding도 dependency·수명·해제 오류가 가능함. 직접 갱신 방식과 따로 구현 |
| R4 RmlUi에서 화면 밖 draw가 줄어도 DOM·관찰은 유지됐다 | 작성 문법과 draw 제출 최적화는 독립적으로 평가할 수 있다 | 경계 계산·보관, 부분 노출·transform 비용. 문법 자체의 성능 향상으로 환산하지 않음 |
| R2에서 native/custom bounded row를 구분해야 했다 | 같은 stable ID·재정렬·조건부 과제를 내부 엔진과 분리해 관찰할 수 있다 | 외부 출력 일치만으로 객체 재사용·구독 해제·할당 비용을 증명할 수 없음 |

## 결측과 다음 실험 경계

- TTFA/TTFI/TFC 최초 구현 시간은 사전 시작 기록이 없어 `null`이다. 과거 경과 시간을 추정하지 않는다.
- M1은 단일 에이전트의 사전 begin→finish 기록이다. 사람군·순서 교차·반복 통제가 없어 생산성 순위를 낼 수 없다.
- D1의 주입 원인을 알고 복구했다. blind TTD, 사람의 진단 품질은 미측정이다.
- R3 본 재측정, R4 실제 화면 표시 성능, ANIM, input-to-display, OS IME/접근성은 남아 있다.
- backend·관찰 구간·표본 규모가 다르므로 사전 평가 가중치로 현재 전체 순위를 계산하지 않는다.

P2-01에서는 Settings와 Dashboard 부분 과제의 domain 입력, 논리 관찰과 렌더 기록 계약만
공유한다. P2-02/03의 Builder와 DSL은 각자 component/state/lifecycle/layout을 구현해야 한다.
공통 코드로 두 후보의 엔진을 대신하거나 기록 oracle을 실제 실행 결과로 제출하지 않는다.
[공통 계약](AUTHORING_PROTOTYPES_PROTOCOL.md)

최소 두 후보의 실제 실행·부정 검사·작성/수명/상태/레이아웃 비용 근거가 생기기 전에는 G2를
판정하지 않는다. 최종 문법·내부 엔진·제품용 Core API·GraphicsSDK UI renderer는 계속 미선정이다.

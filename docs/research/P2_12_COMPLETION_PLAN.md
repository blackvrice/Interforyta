# P2-12 자동 진행과 완료 판정

기준일: **2026-11-18 · Asia/Seoul**. 사용자 요청에 따라 아래7단계를 연속 실행해 **등록 연구 비교를 완료**했다. [종합 결과](P2_12_COMPARISON_REPORT.md).
각 단계는 구현·실제 실행·독립 검증·원시 증거·로드맵·GitHub 반영까지 마쳐야 완료로 바꾼다.
P2-12 완료가 Phase2/G2나 제품 Core 채택을 자동으로 뜻하지 않는다.

| 순서 | 단계별 작업 | 현재 상태 | 완료 증거 |
|---|---|---|---|
| 1 | DSL AST copy/shared 중첩 상태 | 완료 | 독립 Environment/schema·실제 AST98평가·40checkpoint/76Frame·rollback/owner 수명 |
| 2 | DSL AOT copy/shared 중첩 상태 | 완료 | 생성 renderer/action 계약·frontend0/compiled98·동일 상태/Frame·과거 snapshot/owner 수명 |
| 3 | Hybrid 중첩 상태 | 완료 | 독립 재귀 typed state·외부 style·snapshot98평가/Frame76·Owner/Styles 수명 |
| 4 | 여섯 실행 경로의 통합 회귀·비교 | 완료 | 새 source6process/456Frame·CTest117개/Python404개·경로별 실행·수명 원시 증거 |
| 5 | 순수 layout 경계와 대안 비교 | 완료(등록 과제) | 독립 tree/box·12process gate·비계측18process/2,520 sample event·계수/수명/CSV·CTest123/Python418 |
| 6 | 같은 변경·오류 과제의 통제 실행 | 완료(등록 C2) | 새12snapshot/60build·48recording/864Frame·예상 compile9/startup3거부·원본 복구·20통계/CSV |
| 7 | P2-12 종합 결과·완료 감사 | 완료 | 124CTest/430Python·감사10개/2,418hash 항목·source별 비교/한계·로드맵/원시 통계 감사 |

## 이미 확보한 근거

Builder·DSL·Hybrid 중첩6경로와 공통 규약/oracle을 완료했다. 기준17단계·C1 18단계·동적 목록14단계·
host local state21단계의 세 후보 검증, 네 경로 규모별 비용, copy/shared 모델 대안과 보존 비용·
요청 바이트 메모리3회 pilot은 기존 원시 증거를 재사용하며 새 실행과 섞어 표본 수를 늘리지 않는다.
[상세 현황](../ROADMAP_STATUS.md#p2-12) · [Builder 결과](BUILDER_NESTED_STATE_REPORT.md)

## 실행과 해석 경계

개발·헤드리스 검증과 격리된 변경/진단 실험을 위 범위에서 모두 실행했다. 이번 자동 진행은 P2-12 완료로 종료한다. 원래 코드·기대 과제를 아는
AI가 수행한 변경/자동 오류 검출 시간은 독립 사람군의 생산성이나 blind TTD로 표시하지 않는다.
자동 build/validation 경과, 실제 수정 작업 경과, 사전에 답을 알고 한 복구를 각각 구분한다.
실험 순서·자원·warmup·계측 오버헤드와 실패 시도를 보존하며, PC의 다른 작업을 완전히 통제할 수
없으면 그 한계를 비교표에 남기고 유의한 순위나 전체 사용 환경의 성능을 주장하지 않는다.

사람 참여·PC 전경 유지가 필요한 P1-08~12의 잔여 조건은 자동 결과로 대신하지 않는다.
현재 사용자 PC 사용을 유지하며 R3 foreground 본 측정을 시작하지 않는다. GraphicsSDK와 Sandbox는
수정하지 않는다. 제품용 일반 state/effect/async·고급 layout·GPU·IME·접근성·설계 채택은 각 후속
작업/Gate에서 계속 구분한다. P2-12의 비교 결과가 불충분하면 완료로 바꾸지 않고 추가 검증한다.

현재 결과: **P2-12 완료(등록 연구 비교)**. 다음 우선 관리 과제는 P2-08이며 일반 확장 구현은 착수대기다. G2/제품·P1 실제 사람/전경 조건을 완료로 바꾸지 않았다.

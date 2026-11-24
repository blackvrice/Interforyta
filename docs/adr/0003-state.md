# ADR 0003 — 상태와 바인딩

상태 **P4-03 Core 상태 계약 적용**. 결정일 **2026-11-24**. 제품 GXML 양방향 바인딩과 통합 부하 검증은 후속 단계에서 진행한다. [상태 API](../CORE_API.md#state-store)

## 결정

**명시적인 typed 명령과 원자적 상태 트랜잭션**을 쓰기 모델로 선택한다. 읽기는 필드 단위 observable 의존성을 사용하고, 여러 바인딩이 같은 파생값을 공유하거나 조건에 따라 의존 필드가 달라질 때는 읽기 전용 computed를 사용한다. 트랜잭션에서 변경을 모아 검증 후 한 번 게시하고, 같은 파생값의 중복 알림을 억제한다. 양방향 바인딩은 타입이 있는 읽기 표현식과 쓰기 명령으로 연결한다. 검증 실패와 순환은 기존 값·의존성·게시된 스냅샷을 보존한다. 구독은 컴포넌트 세대에 귀속하고 작업자 메시지는 소유 스레드에서 적용한다. [컴포넌트 수명](0002-lifecycle.md)

## 대안과 근거

전체 explicit update는 의존성 그래프가 단순해 참조 경로에 적합하며 1,024행의 로컬 변경에서 2,048개 파생값을 평가했다. observable은 같은 변경에서 2개를 평가했고, computed와 signal/slot은 각각 1개를 평가했다. 분기와 여러 필드의 배치 변경 중앙값은 computed 87.9 µs, signal/slot 12.2 µs였다. signal/slot 실험은 변경 종류에 맞춘 전달을 직접 코딩했다. 기본 쓰기와 의존 추적 규칙은 공통화하고, typed 이벤트의 signal/slot 전달은 필요한 경계에서 비교한다. [상태 모델 비교](../research/STATE_MODEL_REPORT.md) · [중첩 상태](../research/NESTED_STATE_COMPARISON_REPORT.md)

## 비용과 재검토 조건

동적 computed는 추적 그래프의 수명, 계산 순서·순환 진단, 조건 분기의 재구독 비용을 추가한다. P3-07은 Settings의 잘못된 입력·Save 상태, Dashboard의 분기·카드 삽입·재배치, Editor의 선택 보존을 같은 API로 검증한다. 재진입·종료의 일관성, 변경당 평가·알림·할당에 근거해 computed 적용 범위를 재검토한다. [Architecture·성능 조건](../research/PHASE3_QUALITY_GATES.md)

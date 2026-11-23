# ADR 0003 — 상태와 바인딩

상태 **제안**.

명령이 변경을 요청하고 검증된 트랜잭션만 UI 소유 스레드에서 게시하는 계약을 검토한다. observable과 computed는 의존성·무효화·순서 관찰이 가능해야 한다. 양방향 바인딩은 읽기 표현식과 쓰기 명령을 따로 선언하고, 형 변환·재귀 갱신·잘못된 입력을 거부한 뒤 기존 값을 유지한다. 작업자 결과는 소유자와 세대를 가진 큐 메시지로 전달한다. [네 상태 모델](../research/STATE_MODEL_REPORT.md) · [중첩 상태](../research/NESTED_STATE_COMPARISON_REPORT.md)

explicit update는 비용과 호출이 직접 드러난다. observable/computed는 핫 경로의 불필요 계산을 줄일 여지가 있으며 구독 수명과 동적 의존성을 관리해야 한다. signal/slot은 이벤트 저작에 적합하지만 값 추적은 추가 계약이 필요하다. 같은 변경 경계에서 rollback, cycle 진단, 동시 종료·구독 해제와 사용성 자료를 얻은 뒤 기본 모델을 고른다.

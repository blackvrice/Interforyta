# ADR 0004 — 제약 측정과 부분 배치

상태 **제안**.

measure와 arrange를 분리하고 Stack·Flex·Grid를 우선 검증한다. Absolute는 편집·오버레이 영역의 별도 배치 모드로 비교한다. 키·제약·DPI·글꼴·관련 스타일 개정이 같은 레이아웃 결과를 재사용하는 안을 검토한다. 계산과 placement 계수를 따로 본다. [Flex와 글꼴](../research/FLEX_LAYOUT_REPORT.md) · [순수 layout](../research/PURE_LAYOUT_REPORT.md)

전체 계산은 기준 구현으로 보존한다. 캐시는 idle에서 measure를 줄여도 placement나 재배치 비용이 남는다. 우선 확인할 위험은 부모 폭 변경, 숨김 이후 reflow, 폰트 변경·DPI 전환, 최솟값과 배치 overflow다. Linux·macOS의 실제 폰트와 다중 모니터 이동 자료는 제품 채택의 후속 조건이다.

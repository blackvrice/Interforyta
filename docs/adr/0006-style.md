# ADR 0006 — 스타일·테마 계약

상태 **제안**.

색·간격·글꼴·상태 값을 typed 토큰으로 정의하고 역할·변형과 명시적 테마 개정에 연결하는 안을 검토한다. 스타일 변경이 layout, paint, semantics 중 어느 경로를 무효화하는지 명시한다. XML/HTML-like 실험에서는 클래스의 배치와 두 테마의 텍스트 색을 별도 소스에서 바꿔 같은 C++ 런타임 출력에 반영했다. [Hybrid reload](../research/HYBRID_CPP_STYLE_REPORT.md) · [마크업 비교](../research/PHASE3_ASSESSMENT.md)

C++ 토큰만 사용하면 타입과 빌드 경로는 단순하고 시각 편집 범위가 좁다. 제한 CSS 선택자는 스타일 분리를 제공하고 우선순위·상속·복구를 명세해야 한다. 브라우저 전체 cascade까지 확장하면 디버깅과 증분 비용이 커질 수 있다. 유효하지 않은 스타일의 안전한 되돌림과 규모별 무효화 비용·Designer edit 왕복을 검증한 뒤 선택한다.

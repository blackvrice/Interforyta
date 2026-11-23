# ADR 0007 — 텍스트·IME·플랫폼 입력

상태 **제안**.

플랫폼 이벤트를 의미 있는 포인터·키·터치·텍스트·포커스·캡처로 정규화한다. 합성 문자열, 확정 문자열, 취소·selection·후보 위치의 수명은 별도 유지한다. 접근성 트리는 role·name·state·action·bounds를 제공하고 네이티브 provider 호출을 호스트에 둔다. [Windows 입력 연구](../research/PLATFORM_INPUT_REPORT.md) · [DirectWrite 레이아웃](../research/FLEX_LAYOUT_REPORT.md)

Windows DirectWrite 경계는 글리프와 intrinsic sizing 실험에 근거한다. 한글 조합, 후보창, 스크린 리더, 양방향·복합 스크립트·fallback·DPI의 수동/자동 계약이 남았다. Linux의 입력 프로토콜·글꼴과 macOS 브리지는 별도 실기 검증을 등록한다. 창·popup·드롭·다중 모니터의 호스트 계약은 입력 포커스·Surface 수명 검증 뒤 채택한다.

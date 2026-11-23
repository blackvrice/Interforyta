# ADR 0005 — 렌더 기록과 부분 갱신

상태 **제안**.

정렬된 display list에 그림·클립·변환·알파를 명시하고, GPU 어댑터에 제출하는 경계를 둘 것을 제안한다. retained metadata·dirty region은 동일 결과의 전체 재생을 기준으로 비교한다. 순서가 호환되는 인접 명령만 병합한다. 오류나 기기 손실에는 완료 펜스와 자원 세대를 확인하고 새 장치로 재생한다. [네 렌더 구조](../research/RENDERING_STRUCTURE_REPORT.md) · [D3D12 어댑터](../research/SDK_RENDERER_REPORT.md)

즉시 순회는 참조 경로로 유용하다. full display list는 검증과 재생이 단순하고 대형 scene에서는 비용이 늘 수 있다. dirty 방식은 밀도가 낮은 변경에 유리하며 반투명 겹침·클립 이동의 복구 범위를 계산해야 한다. 실제 창의 GPU 비용과 제출·readback·화면 표시의 분리 검증 후 기본 경로를 채택한다.

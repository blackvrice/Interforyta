# ADR 0008 — GraphicsSDK와 Surface 경계

상태 **제안**.

Core 입력은 플랫폼 타입 없는 렌더 명령과 논리 자원 참조를 사용한다. OS 창과 Surface는 호스트가 소유하고 GraphicsSDK 호출은 어댑터에 모은다. 프레임·texture·atlas는 제출 펜스까지 보유한다. 기기 세대가 바뀌면 옛 Surface·fence·texture를 거부하고 CPU 모델과 자원 descriptor에서 다시 읽는다. [SDK 공개 계약](../GRAPHICSSDK_CONTRACT.md) · [D3D12 검증](../research/SDK_RENDERER_REPORT.md) · [OS 메모리 계측](../research/D3D12_MEMORY_BUDGET_REPORT.md)

직접 백엔드 타입을 Core에 넣는 대안은 초기에 연결이 간단하고 공개 패키지·다중 OS에 의존성을 전파한다. 독립 어댑터는 상태·자원 소유 계약을 명확히 정의해야 한다. Windows D3D12는 화면 밖과 WARP 복구 근거가 있다. 제품 swapchain, GPU Viewport의 장치·큐 공유, Linux Vulkan·macOS Metal 수용과 하드웨어 손실 회복은 조건으로 남긴다.

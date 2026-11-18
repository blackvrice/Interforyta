# GraphicsSDK 호환성

안정 기준 SHA: `9ae01bb7cd7d5dae23f1064b20ee6641e0117848` (0.0.1).
`dependencies.lock.json`을 원본으로 관리한다. source-only snapshot은 GraphicsUI `.deps/sdk-stable`에 둔다.
실제 검증한 schema 2 snapshot 경로는 `.deps/sdk-stable-verified`다. 경로 이름은 API 계약이 아니며
`GUI_SDK_SOURCE`로 명시한다. 이전 schema 1 snapshot은 보존하고 새 경로로 export한다.

안정 source manifest SHA-256:
`02086f5212a09856d2714645f796a0367da74791c5dd8eb0e94acb07160fa07a` (build 입력 30개).
내용 변경 거부, source 경로 보호 및 실제 CMake negative control은
[Phase 0 완료 보고서](research/PHASE0_REPORT.md)의 최신 결과를 따른다.

2026-10-27 제한 범위 검증:

- Windows/MSVC 19.44 Release에서 public API probe 빌드.
- D3D12 hardware, WARP, hardware validation: quad/scissor의 모든 4,096 pixel 확인.
- 제출 후 caller resource 해제, fence 대기/readback, 최종 resource count 0 확인.
- validation run의 오류 count 0. raw 기록은 `benchmarks/results/runtime/2026-10-27/sdk-*.json`.

2026-11-18 P2-11 검증에서 같은 안정 SDK를 빌드하고 D3D12 하드웨어·WARP의 인덱스 UI geometry, DirectWrite 글리프, RGBA atlas, scissor·합성·GPU 타임스탬프를 확인했다. 25개 프레임 전체가 CPU 기준과 일치했다. 다른 크기의 두 프레임을 제출한 뒤 펜스와 readback을 검사했고, WARP 장치를 새 세대로 복구해 같은 UI를 출력했다. [P2-11 검증 범위와 실행 증거](research/SDK_RENDERER_REPORT.md)

제품 swapchain·실제 표시, 하드웨어 장치 손실 복구와 Vulkan/Metal/macOS/Linux는 후속 검증 범위다.
원본 SDK는 다른 개발 작업으로 갱신될 수 있으며 현재 HEAD와 stable pin을 동치로 두지 않는다.
최신 SDK 별도 CI는 아직 구축 전이다. [로드맵 CI 계획](ROADMAP.md#16-ci와-sdk-업데이트-계획)을 따른다.

업데이트: 새 SHA 별도 export → public API diff → Adapter 조정 → 함께 재빌드 → CPU/GPU/consumer 회귀
→ 지원 상태 기록 → stable lock 갱신. ABI가 다르면 기존 binary를 혼용하지 않는다.

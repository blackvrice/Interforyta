# GraphicsSDK 호환성

안정 기준 SHA: `9ae01bb7cd7d5dae23f1064b20ee6641e0117848` (0.0.1).
`dependencies.lock.json`을 원본으로 관리한다. source-only snapshot은 GraphicsUI `.deps/sdk-stable`에 둔다.

2026-10-27 제한 범위 검증:

- Windows/MSVC 19.44 Release에서 public API probe 빌드.
- D3D12 hardware, WARP, hardware validation: quad/scissor의 모든 4,096 pixel 확인.
- 제출 후 caller resource 해제, fence 대기/readback, 최종 resource count 0 확인.
- validation run의 오류 count 0. raw 기록은 `benchmarks/results/runtime/2026-10-27/sdk-*.json`.

이는 전체 UI 렌더러·swapchain·device recovery·Vulkan/Metal/macOS/Linux의 호환성 완료를 뜻하지 않는다.
원본 SDK는 다른 개발 작업으로 갱신될 수 있으며 현재 HEAD와 stable pin을 동치로 두지 않는다.
최신 SDK 별도 CI는 아직 구축 전이다. [로드맵 CI 계획](ROADMAP.md#16-ci와-sdk-업데이트-계획)을 따른다.

업데이트: 새 SHA 별도 export → public API diff → Adapter 조정 → 함께 재빌드 → CPU/GPU/consumer 회귀
→ 지원 상태 기록 → stable lock 갱신. ABI가 다르면 기존 binary를 혼용하지 않는다.

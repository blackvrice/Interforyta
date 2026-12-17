# Interforyta Source Map

AI Coding Agent 및 개발자가 전체 저장소를 반복 탐색하지 않고 필요한 모듈과 문서만 빠르게 찾을 수 있도록 구성한 정본 색인이다.

## 핵심 디렉터리

| 경로 | 역할 |
|---|---|
| `include/interforyta/` | 공식 Interforyta 공개 헤더 (`interforyta.hpp`, `core/`, `sdk/`, `platform/`, `c_api/`, `research/`) |
| `include/graphics-ui/` | v1.x 레거시 구현 헤더 (구현 정본, `include/interforyta/`가 forwarding) |
| `src/core/` | OS·GPU 독립 `Interforyta::Core` 구현 (`component_tree`, `layout`, `style`, `frame_arena`, `dirty_flags`, `frame_pipeline`, `charts`, `code_editor`, `docking`, `theme_engine`, `typography`, `c_api` 등) |
| `src/sdk/` | `Interforyta::Renderer` 구현 (Graphoryta / GraphicsSDK RHI 어댑터, DirectWrite/PangoFT2/CoreText 글리프 아틀라스, Vulkan SPIR-V / Metal MSL 셰이더) |
| `src/platform/` | 선택적 OS Native Platform Services 및 Application Host (`win32`, `x11`, `wayland`, `linux`, `macos`, `appkit`) |
| `cmake/` | CMake 옵션 호환성(`InterforytaOptions.cmake`), GPU SDK Provider(`GraphicsSDKDependency.cmake`), 패키지 Config 템플릿(`InterforytaConfig.cmake.in`, `GraphicsUIConfig.cmake.in`) |
| `tools/` | `gxmlc.py`, `gxml_lsp.py`, `development_roadmap.py`, `package_interforyta_windows.py`, `package_windows_sdk_renderer.py`, 벤치마크 드라이버 |
| `tests/` | Core/GPU/C ABI/Migration/Option Matrix/v1.1.0/v1.2.0/v1.3.0 자동 검증 테스트 |
| `examples/` | IDE, Visual Designer, Game HUD, Settings, Controls Gallery, Code Editor, Theme Gallery, Typography Showcase 등 |
| `docs/` | 로드맵 정본(`DEVELOPMENT_TASKS.json`), 대시보드(`DEVELOPMENT_STATUS.md`), 인수인계(`AI_HANDOFF.md`), 마이그레이션 및 아키텍처 문서 |

## 주요 문서 바로가기

- 이름 변경 및 호환성: [RENAMING_MIGRATION.md](RENAMING_MIGRATION.md)
- Graphoryta 전환: [GRAPHORYTA_MIGRATION.md](GRAPHORYTA_MIGRATION.md)
- 버전 로드맵: [VERSION_ROADMAP.md](VERSION_ROADMAP.md)
- 스레딩 계약: [THREADING.md](THREADING.md)
- UI 프레임 파이프라인: [UI_FRAME_PIPELINE.md](UI_FRAME_PIPELINE.md)
- ABI 정책: [ABI_POLICY.md](ABI_POLICY.md)
- 의존성 정책: [DEPENDENCIES.md](DEPENDENCIES.md)
- 성능 실측 결과: [performance/BENCHMARK_RESULTS.md](performance/BENCHMARK_RESULTS.md)
- 작업 상태 정본: [DEVELOPMENT_TASKS.json](DEVELOPMENT_TASKS.json)

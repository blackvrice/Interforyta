# Interforyta Version Roadmap

기존 GraphicsUI의 P0~P35 개발 로드맵(341개 작업 ID, 정본: [DEVELOPMENT_TASKS.json](DEVELOPMENT_TASKS.json))과 모든 연구·벤치마크 증거를 보존하면서 Interforyta 버전별 업그레이드를 관리한다.

## 완료된 마일스톤 (v1.0.0 → v1.3.0)

| 버전 | 목표 | 핵심 구현 및 검증 |
|---|---|---|
| **v1.0.0** | GraphicsUI GA Baseline | P0~P35 중 245/341 완료, 68개 Core 헤더, C ABI v1, Typography/DirectWrite 8-bit Grayscale AA, Windows D3D12/Vulkan 검증 |
| **v1.0.1** | Graphoryta Dependency Migration | `PACKAGE`/`EXTERNAL`/`SNAPSHOT` 3-모드 Provider, Canonical `Graphoryta::Core` v0.3.1 (ABI 3) 연결, 중복 SDK 링크 차단, `<graphoryta/graphoryta.hpp>` 지원, GPU/External Context/Image/Surface/Multi-Surface/Device-Loss 회귀 통과 |
| **v1.0.1 (Rename)** | GraphicsUI → Interforyta Rename | GitHub `blackvrice/Interforyta` 리네임(이력 100% 보존), `include/interforyta/`(82개 헤더 + `interforyta.hpp`), `namespace interforyta = ::graphics_ui;`, `Interforyta::Core`/`Interforyta::Renderer` + `GraphicsUI::*` 위임 호환 패키지, `INTERFORYTA_*` ↔ `GUI_*` 옵션 호환 및 충돌 검출 |
| **v1.1.0** | Runtime Optimization & Axiontela | 선택적 `Axiontela v0.3.0` (`INTERFORYTA_USE_AXIONTELA`, 기본 OFF), `FrameArena`(steady-state 0 heap growth, 힙 대비 15.1x), 9종 세분화 `DirtyTracker`(색상 변경 시 Layout skip), 100만 행 `VirtualCanvasModel` P50 0.3µs 실측 |
| **v1.2.0** | Parallel UI & Dirty Regions | `UiFramePipeline`(Owner Thread 계약, `UiFrameSnapshot`, Persistent Worker / `axiontela::JobSystem`, 256노드 미만 자동 순차 Fallback, 0/1/2/4/8 워커 100% 비트 동치 결정적 병합), `DirtyRegionTracker`(근접 병합 + 안전 전체 렌더링 폴백) |
| **v1.3.0** | Advanced UI & Binary Packaging | 대규모 시계열 Min-Max `downsampleChartPoints` 및 고급 UI 통합 회귀 검증, `Interforyta-1.3.0-windows-x64-msvc.zip` + SHA-256 + 매니페스트 + 클린 외부 소비자 검증, 문서 및 소스맵 정비 |

## 향후 로드맵 (v1.4.0 ~ v2.0.0)

- **v1.4.0 — Native Platform Integration**: Win32 / Linux X11 / Linux Wayland / macOS AppKit 호스트 및 Native Platform Services 실기 수용 (기존 차단 ID `P11-05`, `P11-06`, `P11-11`, `P33-02`, `P33-03` 연계)
- **v1.5.0 — Text, IME & Accessibility**: 실제 시스템 IME(한/일/중), UIA / AT-SPI / NSAccessibility 실기 수용 (`P11-18` 등)
- **v1.6.0 — IDE Framework**: Workspace / Editor / Diagnostics / Terminal / DAP 통합 강화
- **v1.7.0 — Visual Designer**: GXML/GCSS Round-trip, Layout Guide, Theme Editor 고도화
- **v1.8.0 — Developer Productivity**: GXML/GCSS LSP, Hot Reload, 템플릿
- **v1.9.0 — Native Interoperability**: C ABI 확장 및 Nova / C# / Rust / Python FFI 바인딩
- **v2.0.0 — Next Generation**: 필요 시 완전한 `namespace interforyta` 구현 전환 및 ABI v2 개편, 모바일 검토

## 보존된 환경 차단 및 QA 작업 ID

기존 물리 장비/외부 환경 제약으로 차단된 ID는 임의로 완료 처리하지 않고 그대로 보존한다:
`P11-05`, `P11-06` (QA 대기), `P11-11`, `P11-18`, `P19-04`, `P26-03`, `P33-02`, `P33-03`.

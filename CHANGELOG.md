# Changelog

All notable changes to **Interforyta** (formerly **GraphicsUI**) are documented in this file.

## [1.3.0] — 2026-12-17

### Added
- Large-scale real-time chart Min-Max bucket downsampling (`interforyta::core::downsampleChartPoints`) preserving exact min/max extremes within screen point budgets.
- `tests/core_v130_advanced_ui_tests.cpp` verifying Charts downsampling/layout, Official Themes (`Material 3`, `Fluent 2`, `macOS Modern`, `Adwaita`, `Breeze`, `High Contrast`), and `TabControlModel` close-all/save/restore/corruption rejection under `interforyta::core`.
- `tools/package_interforyta_windows.py` producing `Interforyta-1.3.0-windows-x64-msvc.zip`, `.zip.sha256`, and `.manifest.json` with automated clean external consumer verification.
- Documentation suite: `docs/SOURCE_MAP.md`, `docs/VERSION_ROADMAP.md`, `docs/ABI_POLICY.md`, `docs/DEPENDENCIES.md`, `docs/performance/BENCHMARK_RESULTS.md`.

## [1.2.0] — 2026-12-17

### Added
- `interforyta::core::UiFramePipeline` with Owner Thread enforcement (`ErrorCode::wrong_thread`), immutable `UiFrameSnapshot`, stale `frame_revision` rejection, Persistent Worker Pool (`axiontela::JobSystem` when enabled, built-in persistent pool otherwise), automatic sequential fallback below `parallel_threshold` (256 nodes), and deterministic `RenderCommand` merge verified bit-identical across 0/1/2/4/8 workers.
- `interforyta::core::DirtyRegionTracker` with nearby rectangle merging and safe full-redraw fallback (`resize`, `dpi_change`, `scroll`, `overlay_or_transparency`, `device_loss_or_recovery`, `backbuffer_unpreserved`, `rect_budget_exceeded`).
- `docs/THREADING.md` and `docs/UI_FRAME_PIPELINE.md`.

## [1.1.0] — 2026-12-17

### Added
- Optional `Axiontela v0.3.0` integration (`INTERFORYTA_USE_AXIONTELA=OFF` default) while keeping `Interforyta::Core` 100% standalone when disabled.
- `interforyta::core::FrameArena` (PMR `std::pmr::memory_resource`, backed by `axiontela::Arena` when enabled, zero steady-state heap growth on `reset()`).
- `interforyta::core::DirtyTracker` with 9 granular `DirtyFlag` categories (`structure`, `measure`, `arrange`, `style`, `transform`, `render`, `text`, `input`, `accessibility`) where color/style-only updates skip layout recalculation.
- `tests/core_v110_runtime_tests.cpp` covering 1,000,000-row `VirtualCanvasModel` virtualization, `FrameArena`, `DirtyTracker`, and `ObservableDataContext`.

## [1.0.1] — 2026-12-16

### Changed
- Renamed project and GitHub repository from `blackvrice/GraphicsUI` to `blackvrice/Interforyta` while preserving full Git history, tags, research evidence, and `docs/DEVELOPMENT_TASKS.json`.
- Added canonical `include/interforyta/` (82 headers + `<interforyta/interforyta.hpp>` + `<interforyta/c_api/interforyta_c.h>`), `namespace interforyta = ::graphics_ui;` (preserving v1.x Core & C ABI), `Interforyta::Core` / `Interforyta::Renderer` targets, and delegating `GraphicsUIConfig.cmake` compatibility package.
- Added `cmake/InterforytaOptions.cmake` bridging `INTERFORYTA_*` and legacy `GUI_*` options with conflict `FATAL_ERROR` detection.
- Migrated GPU SDK dependency to canonical `Graphoryta::Core` v0.3.1 (ABI 3) with `PACKAGE`, `EXTERNAL`, and preserved `SNAPSHOT` modes (`docs/GRAPHORYTA_MIGRATION.md`, `docs/RENAMING_MIGRATION.md`).

## [1.0.0] — 2026-12-08

- Initial GraphicsUI v1.0.0 Windows GA baseline (245/341 roadmap tasks completed, C ABI v1, DirectWrite 8-bit Grayscale AA typography, D3D12/Vulkan verification).

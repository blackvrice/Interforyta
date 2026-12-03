# `v0.4.0` 마일스톤 보고서 (`P11-25`): 5종 Windows 제품군 통합 고도화

- **작성일**: 2026-12-03
- **작업 ID**: `P11-25` ([버전 개발 로드맵](VERSION_ROADMAP.md) `v0.4.0`)
- **버전 전환**: `GraphicsUI` `0.3.0` → **`0.4.0`** (`GraphicsSDK 0.5.0` `681f0b33` 기반)
- **봉인 매니페스트**: [v040_suite_manifest.json](../benchmarks/results/phase11/2026-12-03/v040-product-suite-01/v040_suite_manifest.json) (`manifest_sha256`: `27eb7d0431ee...`)

## 1. 구현 및 통합 범위

1. **`gui_sdk_game_hud` ([examples/game-hud/main.cpp](../examples/game-hud/main.cpp))**:
   - `Options::allow_concurrent_resource_creation = true` 활성화.
   - `v0.3.0` **D24S8 Stencil 비사각 다이아몬드 미니맵 클리핑 (`renderStencilClippedBatches`, `minimap_stencil_px=5408`)** 및 **4 워커 스레드 HUD 아이콘 동시 업로드 (`uploadViewportBatchConcurrent`, `concurrent_icons=4`)** 실전 통합.
2. **`gui_sdk_controls_gallery` ([examples/controls-gallery/main.cpp](../examples/controls-gallery/main.cpp))**:
   - `v0.2.0` **Push Constants + Dynamic Buffer Offsets 배치 렌더링 (`renderModernRhiBatches`, `modern_rhi_batches=8`)** 실전 통합.
3. **전 5종 Windows 제품군 + IDE↔Designer AOT IR 왕복 자동 검증 ([tools/verify_v040_product_suite.py](../tools/verify_v040_product_suite.py))**:
   - 5종 앱 WARP CTest, 물리 GPU GTX 1660 SUPER 5/5 직접 실행, IDE 시작 화면(`start_screen.{gxml,gcss}`) Designer D3D12 편집 + `gxmlc.py` 오프라인 AOT IR 컴파일 왕복을 단일 매니페스트로 봉인·검증.

## 2. 실제 검증 결과 (Windows x64 · MSVC 19.44 · Release)

| 검증 항목 | 결과 | 세부 지표 |
| --- | --- | --- |
| Core ABI 프로브 + 5종 앱 WARP CTest | **7/7 PASS** | `core_api_compat_probe`, `sdk_ide_mvp_warp`, `sdk_designer_{mvp,ide_start_screen}_warp`, `sdk_game_hud_warp`, `sdk_controls_gallery_warp`, `sdk_code_editor_warp` |
| 물리 GPU (`NVIDIA GeForce GTX 1660 SUPER`) 5종 제품 앱 | **5/5 PASS** | IDE `220359px` · Designer `215210`/`905039px` · Game HUD `108486px` + `minimap_stencil_px=5408` + `concurrent_icons=4` · Controls Gallery `1092269px` + `modern_rhi_batches=8` · Code Editor `12439px` (`native_resources=0`) |
| IDE ↔ Designer 시작 화면 AOT IR 왕복 E2E | **PASS** | Designer 물리 GPU `nodes=16, changed_pixels=19553` · `gxmlc.py` AOT IR `1,342 B` · 소스맵 `3,258 B` |
| `v0.4.0` 매니페스트 단위 테스트 (`test_v040_product_suite.py`) | **2/2 PASS** | SHA-256 무결성 + 변조 거부 |
| `0.4.0` 설치 Core 튜토리얼 (`test_p19_docs_and_tutorial.py`) | **4/4 PASS** | `GraphicsUI 0.4.0 quickstart OK (root=264x64)` |
| 공개 API 경계 감사 (`test_p19_public_api_audit.py`) | **3/3 PASS** | `version=0.4.0`, `headers=41`, `symbols=428`, `violations=0` |

## 3. 다음 마일스톤
- **`v0.5.0`**: `1.0` API/ABI Freeze 초안(`GUI_API_FREEZE_STAGE "0.5.0-freeze-draft"`), 크로스 플랫폼 확장 경계 최종 감사, `GraphicsSDK 0.5.0` 기반 Windows 안정성 게이트 봉인.

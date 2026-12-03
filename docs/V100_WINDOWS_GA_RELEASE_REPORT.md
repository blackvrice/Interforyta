# GraphicsUI v1.0.0 (`P19-15`) Windows GA 정식 릴리스 보고서

- **버전:** `GraphicsUI 1.0.0` (`GUI_API_FREEZE_STAGE = "1.0.0-ga-windows"`)
- **기반 SDK:** `GraphicsSDK 0.5.0` (commit `681f0b33a5c4ae866ccc5bf7a89e77639ddccb5d`, `dependencies.lock.json` verified pin)
- **릴리스 일자:** `2026-12-03`
- **릴리스 판정:** `windows_x64_ga_1_0_0_approved__cross_platform_deferred_to_v1_1_0_and_v1_2_0`
- **공식 GA 지원 플랫폼:** Windows x64 (`Win32 + D3D12`, `GraphicsSDK 0.5.0`)
- **이연된 크로스 플랫폼 로드맵 (Core ABI 변경 없음):**
  - `v1.1.0`: Linux (`Vulkan + X11/Wayland + PangoFT2/XIM`)
  - `v1.2.0`: macOS (`Metal + AppKit`) + 3-OS CI 매트릭스

## 1. 버전 승급 및 배포 번들 요약

- CMake 정본 버전을 `1.0.0`으로 승급하고 `cmake/GraphicsUIVersion.hpp.in`에서 `GUI_API_FREEZE_STAGE = "1.0.0-ga-windows"`를 고정했다.
- 설치 소비자(`tests/core-consumer`, `tests/game-runtime-consumer`, `tests/external-entrypoints-consumer`, `examples/headless/learning`)와 문서(`docs/QUICKSTART_TUTORIAL.md`, `docs/PUBLIC_API_INVENTORY.json`, `docs/API_REFERENCE.md`)를 `1.0.0` 계약으로 일치시켰다.
- 포터블 번들 패키저(`tools/package_windows_bundle.py`)를 `1.0.0`으로 갱신하고 5종 제품 바이너리(`gui_sdk_ide.exe`, `gui_sdk_designer.exe`, `gui_sdk_game_hud.exe`, `gui_sdk_controls_gallery.exe`, `gui_sdk_code_editor.exe`)와 전체 GXML/LSP/DAP 도구(`gxml_authoring.py`, `gxml_designer.py`, `gxml_language.py`, `gxml_lsp.py`, `dap_adapter.py` 포함)를 번들에 포함했다.

### 포터블 배포 아티팩트 (`GraphicsUI-1.0.0-win64.zip`)

| 항목 | 값 |
| --- | --- |
| 번들 디렉터리 | `GraphicsUI-1.0.0-win64` (84개 파일, 47,726,982 B) |
| 압축 아카이브 | `GraphicsUI-1.0.0-win64.zip` (7,504,190 B) |
| ZIP SHA-256 | `dec588bb16258daf5c44bbb1bb7409864473f8d4c640e9eb542d872be1825019` |
| 격리 Clean 검증 | **9/9 PASS** (`manifest_integrity`, `ide_warp`, `designer_start_screen_warp`, `game_hud_warp`, `ide_hardware_swapchain_smoke`, `offline_gxml_aot_parity`, `relocated_sdk_consumer`, `tamper_detection_negative`, `uninstall_data_boundary`) |
| 영수증 경로 | `benchmarks/results/phase19/2026-12-03/v100-windows-ga-01/bundle_verification_receipt.json` |

## 2. 실제 검증 결과 (WARP · 물리 GPU · 설치 소비자 · 감사)

| 검증 영역 | 환경 | 결과 | 세부 근거 |
| --- | --- | --- | --- |
| 공개 API 감사 (`test_p19_public_api_audit.py`) | 정적 검사 + 설치 헤더 | **3/3 PASS** | `version=1.0.0`, `headers=41`, `symbols=428`, `violations=0` (OS/GPU/CP949 누출 0) |
| 오프라인 문서·튜토리얼 (`test_p19_docs_and_tutorial.py`) | 설치 `1.0.0` Core + Ninja Release | **4/4 PASS** | 4개 문서 링크 위반 0, `GraphicsUI 1.0.0 quickstart OK (root=264x64)` |
| Core + SDK WARP CTest | Windows MSVC 19.44 Ninja Release (WARP) | **15/15 PASS** | `core_api_compat_probe` + `sdk_adapter_warp_*` 14종 (Modern RHI, Stencil/Concurrent 포함) |
| 5종 제품 앱 WARP CTest | Windows MSVC 19.44 Ninja Release (WARP) | **6/6 PASS** | `sdk_ide_mvp_warp`, `sdk_designer_mvp_warp`, `sdk_designer_ide_start_screen_warp`, `sdk_game_hud_warp`, `sdk_controls_gallery_warp`, `sdk_code_editor_warp` |
| 5종 제품 앱 물리 GPU 검증 | **NVIDIA GeForce GTX 1660 SUPER** (D3D12) | **5/5 PASS** | `gui_sdk_ide` (`changed_pixels=220359`, LSP/DAP PASS), `gui_sdk_designer` (`changed_pixels=215210`, `state_restored=true`), `gui_sdk_game_hud` (`minimap_stencil_px=5408`, `concurrent_icons=4`), `gui_sdk_controls_gallery` (`modern_rhi_batches=8`, `native_resources=0`), `gui_sdk_code_editor` (`large_100k_realized=37`, `native_resources=0`) |
| 포터블 번들 Clean 검증 | 격리 임시 디렉터리 (WARP + Hardware Swapchain) | **9/9 PASS** | `GraphicsUI-1.0.0-win64.zip` 해시·변조 검출·재배치 SDK 소비자·언인스톨 경계 포함 |
| 단위 회귀 테스트 | Python unittest | **6/6 PASS** | `test_v100_windows_ga_release.py` 2/2 + `test_p19_windows_bundle.py` 4/4 |

## 3. 봉인 매니페스트 및 재현 명령

- **GA 릴리스 매니페스트:** `benchmarks/results/phase19/2026-12-03/v100-windows-ga-01/v100_ga_release_manifest.json` (`manifest_sha256 = 08332c0257364d9bb6dd137c2cb18989c7e6cb9fdabcad3f6ddbc68786e1584b`)
- **재현 명령:**
  1. `py tools/package_windows_bundle.py --build-dir out/v0.1.0-sdk050-win --out-dir out/v1.0.0-release-bundle --receipt-out benchmarks/results/phase19/2026-12-03/v100-windows-ga-01/bundle_verification_receipt.json --verify-clean`
  2. `py tools/verify_v100_windows_ga_release.py --write --check`
  3. `cmake --install out/v0.1.0-sdk050-win --component Core --prefix out/p19-10-install`
  4. `py tests/test_p19_docs_and_tutorial.py` · `py tests/test_p19_public_api_audit.py` · `py tests/test_v100_windows_ga_release.py` · `py tests/test_p19_windows_bundle.py`

## 4. 범위 경계 및 후속 계획

- 본 `v1.0.0` GA 릴리스는 **Windows x64 (`Win32 + D3D12`)**를 공식 지원 대상으로 확정한다.
- Linux (`Vulkan + X11/Wayland + PangoFT2/XIM`) 및 macOS (`Metal + AppKit`), 3-OS CI 매트릭스 수용은 `docs/VERSION_ROADMAP.md`의 승인 계획에 따라 `v1.1.0` 및 `v1.2.0`으로 이연되며, 기존 미충족 크로스 플랫폼 작업 ID(`P11-06`, `P11-11`, `P19-01`~`P19-08`)는 원 완료 기준을 훼손하지 않고 그대로 보존한다.

# P17-09: World-Space 3D UI 투영·깊이 오클루전·피킹 및 Windows D3D12 3D 씬 합성

## 1. 목적 및 경계

- **작업 ID:** `P17-09` (원본 `P17-04` `World-space UI/외부 game target`의 `GraphicsUI::Core` 투영/오클루전/피킹 계약 + Windows D3D12 `gui_sdk_game_hud.exe` 실기 합성 범위)
- **범위:**
  - `GraphicsUI::Core` `GameRuntimeHost` ([game_runtime.hpp](../include/graphics-ui/core/game_runtime.hpp), [game_runtime.cpp](../src/core/game_runtime.cpp))에 4×4 행렬 기반 3D 월드 → 화면 투영(`projectWorldUi`), 절두체 컬링(`w <= 0` / NDC 범위 초과), 씬 깊이 샘플러 기반 오클루전 판정(`occluded`), 페인터 순서 정렬 및 최전경 비오클루전 항목 피킹(`hitTestWorldUi`)을 추가.
  - [examples/game-hud/main.cpp](../examples/game-hud/main.cpp) (`gui_sdk_game_hud.exe`)에서 D3D12 3D Depth Viewport 위에 전경 World-Space 네임플레이트(`enemy-boss`)와 가려진 후경 앵커(`hidden-chest`)·카메라 후방 앵커(`behind-cam`)를 실제 투영·오클루전·피킹 검증.
  - 원본 `P17-04`의 외부 게임 엔진 백버퍼 zero-copy 합성 및 3 OS 수용 기준은 그대로 보존(`planned` 유지).

## 2. 구현 요약

- **3D 투영·절두체 컬링·깊이 오클루전 (`projectWorldUi`, `hitTestWorldUi`):**
  - `WorldCameraMatrix`(row-major 4×4 `view_proj`, 깊이 `[0, 1]`)로 3D 월드 좌표를 NDC 및 화면 좌표로 변환하고 `w <= 1e-6` 또는 절두체 밖 앵커를 `visible = false`로 컬링한다.
  - `depth_test == true`이고 씬 깊이 샘플이 `ndc_depth - 1e-4`보다 가까우면 `occluded = true`로 표시해 렌더링과 피킹에서 제외한다.
  - 결과는 먼 깊이 → 가까운 깊이 순으로 안정 정렬되며, `hitTestWorldUi`는 비오클루전 인터랙티브 항목 중 가장 가까운(최소 `ndc_depth`) 항목을 반환한다.

## 3. 검증 증거 (2026-12-01)

| 환경 | 명령 / 대상 | 결과 |
| --- | --- | --- |
| Windows MSVC 19.44 Release + D3D12 WARP (`out/p15-18-sdk-win`, validation-on) | `ctest --test-dir out/p15-18-sdk-win --output-on-failure -R "^(sdk_ide_mvp_warp\|sdk_designer_mvp_warp\|sdk_designer_ide_start_screen_warp\|sdk_game_hud_warp)$"` | **4/4 PASS** (`sdk_game_hud_warp` 0.55s, validation errors 0) |
| Windows MSVC 19.44 Release + 물리 D3D12 GPU (`out/p15-18-sdk-win`) | `out\p15-18-sdk-win\gui_sdk_game_hud.exe --verify` | **PASS** (`16:9 changed_pixels=108486`, `4:3 pixels=786432`; 전경 `enemy-boss` 가시+피킹, 후경 `hidden-chest` 오클루전+피킹 제외, 후방 `behind-cam` 컬링 검증) |
| Windows 설치 Core 소비자 (`out/p17-09-win-install` → `out/p17-09-win-consumer`) | `find_package(GraphicsUI)` + `installed_core_consumer` (`projectWorldUi` 스모크 포함) | **1/1 PASS** |

## 4. 한계 및 후속 (`P17-04`)

- 본 작업은 `GameRuntimeHost` World-Space 투영/오클루전/피킹 계약과 `gui_sdk_game_hud.exe` D3D12 3D 씬 합성 검증에 한정된다.
- 실제 외부 게임 엔진 D3D12/Vulkan/Metal 백버퍼 zero-copy 합성 및 하드웨어 깊이 텍스처 직접 샘플링은 원본 `P17-04`의 잔여 수용 기준으로 유지된다.

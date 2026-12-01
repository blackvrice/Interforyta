# P17-08: Game Runtime Data-Only 계약·예산/롤백·Screen-Space HUD & Gamepad + Windows D3D12 3D Viewport 합성 앱

## 1. 목적 및 경계

- **작업 ID:** `P17-08` (원본 `P17-01`~`P17-03`/`P17-05`의 `GraphicsUI::Core` 계약 + Windows Win32/D3D12 실제 3D Depth Viewport + Screen-Space HUD 실행·검증 범위)
- **범위:**
  - `GraphicsUI::Core`에 IDE 비의존 `GameRuntimeHost` ([game_runtime.hpp](../include/graphics-ui/core/game_runtime.hpp), [game_runtime.cpp](../src/core/game_runtime.cpp))를 구현: Data-only 권한 화이트리스트(네이티브 코드/파일/네트워크 거부), 노드·텍스처 바이트·이벤트 큐 예산 및 원자적 롤백, 9-point Anchor + Safe Area + 종횡비 스케일링 HUD 배치, no-hidden-capture 히트 테스트, 논리 게임패드 포커스 순환 및 `cancel` 소유권 반환.
  - [examples/game-hud/main.cpp](../examples/game-hud/main.cpp) (`gui_sdk_game_hud.exe`)에서 `GraphicsUI::SdkRenderer::renderDepthViewport` 3D 씬과 Screen-Space HUD를 D3D12로 실시간 합성.
  - 원본 `P17-01`~`P17-07`의 World-space 3D 투영/오클루전, 독립 외부 게임 프로젝트 배포 패키지 및 3 OS 수용 기준은 그대로 보존(`planned` 유지).

## 2. 구현 요약

- **Data-Only 계약 및 자원 예산/롤백 (`GameRuntimeHost`):**
  - `request_native_code`/`request_filesystem`/`request_network` 요청 시 생성 또는 `mountDocument`에서 즉시 `ErrorCode::evaluation_failed`로 거부한다.
  - 노드 수(`max_nodes`), 텍스처 바이트(`max_texture_bytes`), 미허용 태그/에셋 위반 시 기존 마운트 HUD 상태·리비전을 100% 보존한다.
  - 이벤트 화이트리스트(`allowed_events`), 큐 상한(`queue_full`), 프레임당 소비 예산(`max_events_per_frame`)을 강제한다.
- **Screen-Space HUD, Safe Area, No-Hidden-Capture & Gamepad:**
  - `resolveLayout(HudViewportSpec)`이 9방향 앵커와 기준 해상도 대비 균등 종횡비 스케일(`min(w/ref_w, h/ref_h)`) 및 Safe Area 클램프를 계산한다.
  - `hitTestInteractive`는 HUD 빈 공간에서 `std::nullopt`를 반환해 게임 월드 입력을 가로채지 않으며, `handleGamepadKey(GamepadKey::cancel)`은 `gui_overlay -> game_world`로 포커스 소유권을 즉시 반환한다.
- **Windows D3D12 3D Viewport + HUD 합성 (`gui_sdk_game_hud.exe`):**
  - `renderDepthViewport`로 D32 깊이 테스트된 3D 컬러 삼각형 씬을 GPU에서 렌더링하고, `DisplayListOptions::viewport`로 배경에 합성한 뒤 HP/MP 바·미니맵·액션 슬롯 3개·게임패드 포커스 하이라이트·Safe Area 가이드를 D3D12로 렌더링한다.

## 3. 검증 증거 (2026-12-01)

| 환경 | 명령 / 대상 | 결과 |
| --- | --- | --- |
| Windows MSVC 19.44 Release + D3D12 WARP (`out/p15-18-sdk-win`, validation-on) | `ctest --test-dir out/p15-18-sdk-win --output-on-failure -R "^(sdk_ide_mvp_warp\|sdk_designer_mvp_warp\|sdk_designer_ide_start_screen_warp\|sdk_game_hud_warp)$"` | **4/4 PASS** (`sdk_game_hud_warp` 0.57s, validation errors 0) |
| Windows MSVC 19.44 Release + 물리 D3D12 GPU (`out/p15-18-sdk-win`) | `out\p15-18-sdk-win\gui_sdk_game_hud.exe --verify` | **PASS** (`16:9 changed_pixels=110979`, `4:3 pixels=786432`; 1280×720 16:9 및 1024×768 4:3 Safe Area·Data-only 거부·예산 롤백·Gamepad 포커스/Cancel·3D+HUD D3D12 합성 검증) |
| Windows 설치 Core 소비자 (`out/p17-08-win-install` → `out/p17-08-win-consumer`) | `find_package(GraphicsUI)` + `installed_core_consumer` (`game_runtime.hpp` 스모크 포함) | **1/1 PASS** |

## 4. 직접 실행 방법

```powershell
# 3D Depth Viewport + Screen-Space HUD 데모 창 열기 (Tab=GUI 포커스, 방향키=D-Pad, Enter=확인, Esc=게임 반환)
.\out\p15-18-sdk-win\gui_sdk_game_hud.exe
```

## 5. 한계 및 후속

- 본 작업은 `GameRuntimeHost` Core 계약과 Windows D3D12 3D Viewport + Screen-Space HUD 다중 해상도 실행 검증에 한정된다.
- World-space 3D 변환/오클루전/피킹(`P17-04`), 경량 독립 게임 런타임 배포 패키지(`P17-06`), 범용 외부 게임 프로젝트 수용(`P17-07`)은 원본 ID에서 이어서 수용한다.

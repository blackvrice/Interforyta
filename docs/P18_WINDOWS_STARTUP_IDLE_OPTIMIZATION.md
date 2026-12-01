# P18-11 Windows D3D12 신규 제품 3종 Startup / Idle 최적화 및 전·후 쌍 벤치마크

- **작업 ID:** `P18-11` (상위 `P18-02` Windows D3D12 범위)
- **기준일:** 2026-12-01
- **대상 제품:** `gui_sdk_ide.exe`, `gui_sdk_designer.exe`, `gui_sdk_game_hud.exe` (`out/p15-18-sdk-win`, MSVC Release)
- **원시 증거:** [startup_idle_manifest.json](../benchmarks/results/phase18/2026-12-01/win-d3d12-startup-idle-01/startup_idle_manifest.json) · [SUMMARY.md](../benchmarks/results/phase18/2026-12-01/win-d3d12-startup-idle-01/SUMMARY.md)
- **벤치마크 러너:** [run_p18_windows_startup_idle.py](../tools/run_p18_windows_startup_idle.py)

## 1. 최적화 및 버그 수정 범위

1. **실제 Win32 SwapChain 기동 버그 수정 (3종 앱 공통):**
   - `Renderer::create(opts)`가 `SurfaceKind::offscreen` 생성 후 `attachSurface(Win32Surface{...})`로 DXGI SwapChain을 연결하는 계약임에도, 기존 인터랙티브 창 경로가 `SurfaceKind::presentation`을 전달해 실패하던 문제를 3종 앱 모두 수정했다.
2. **Busy-Polling 제거 및 완전 이벤트 구동(Event-Driven) 루프 전환:**
   - **IDE (`examples/ide/main.cpp`) / Visual Designer (`examples/designer/main.cpp`):** 기존 `PeekMessageW` + `Sleep(8)` (~125Hz 주기적 폴링) 루프를 `GetMessageW` 기반 커널 대기 루프로 전환하고, `WM_PAINT`에서 `ValidateRect` + `dirty` 플래그만 설정해 상태 변경 시에만 `buildFrame` + `presentSurface`를 실행하도록 변경했다.
   - **Game Runtime HUD (`examples/game-hud/main.cpp`):** `Space` 키로 3D 회전 일시정지 토글을 추가하고, 정적/유휴 상태에서는 `GetMessageW` 커널 대기 + `dirty` 시에만 3D/HUD 렌더·present를 수행하며, 3D 활성 시에도 `MsgWaitForMultipleObjects(..., 16, QS_ALLINPUT)`로 입력 즉시 응답하도록 개선했다.
3. **숨김 HWND 격리 계측(`--bench-idle-ms`, `--legacy-poll-loop`):**
   - 사용자 PC 전경 창을 건드리지 않도록 `WS_VISIBLE` 없는 숨김 HWND + 실제 D3D12 SwapChain으로 Startup 단계(`app_init_ms`, `window_surface_ms`, `first_present_ms`)와 Idle 지표(`idle_cpu_ms`, `idle_presents`, `loop_wakeups`, `working_set_bytes`)를 계측했다.

## 2. 실측 결과 (숨김 HWND + D3D12 물리 GPU, 직렬 실행)

### 2.1 반복 기동(Startup) + 2초 유휴 (Warmup 1 + Measured 3, 총 18/18 PASS)

| 워크로드 | PASS | Startup P50 (ms) | App Init P50 (ms) | Surface P50 (ms) | First Present P50 (ms) | Idle CPU P50 (ms) | Idle Presents P50 | Loop Wakeups P50 | Working Set P50 (MiB) |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| `ide_startup_before_legacy_poll` | 3/3 | 1290.393 | 1261.344 | 10.368 | 19.116 | 0.000 | 0 | 131 | 81.64 |
| `ide_startup_after_event_driven` | 3/3 | 1212.186 | 1184.125 | 9.198 | 22.853 | 0.000 | 0 | **2** | 81.79 |
| `designer_startup_before_legacy_poll` | 3/3 | 630.507 | 593.087 | 8.634 | 26.544 | 0.000 | 0 | 131 | 81.51 |
| `designer_startup_after_event_driven` | 3/3 | 633.889 | 593.902 | 8.478 | 31.742 | 0.000 | 0 | **2** | 81.61 |
| `game_hud_startup_before_legacy_poll` | 3/3 | 609.370 | 578.126 | 7.732 | 21.241 | 234.375 | 63 | 64 | 82.32 |
| `game_hud_startup_after_event_driven` | 3/3 | 631.505 | 598.158 | 13.484 | 26.604 | **0.000** | **0** | **2** | **80.99** |

### 2.2 20초 장시간 유휴(20s Idle) 전·후 비교 (총 6/6 PASS)

| 워크로드 | PASS | Idle Wall (ms) | Idle CPU (ms) | Idle Presents | Loop Wakeups | Working Set (MiB) | GPU Timestamp | Dedicated VRAM |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| `ide_idle20s_before_legacy_poll` | 1/1 | 20002.993 | 15.625 | 0 | 1292 | 81.54 | `null` | `null` |
| `ide_idle20s_after_event_driven` | 1/1 | 19999.141 | **0.000** | 0 | **2** (-99.85%) | 81.61 | `null` | `null` |
| `designer_idle20s_before_legacy_poll` | 1/1 | 19993.045 | 15.625 | 0 | 1291 | 81.64 | `null` | `null` |
| `designer_idle20s_after_event_driven` | 1/1 | 19997.095 | 46.875 | 0 | **2** (-99.85%) | 81.56 | `null` | `null` |
| `game_hud_idle20s_before_legacy_poll` | 1/1 | 20024.314 | 2656.250 | 626 | 627 | 85.57 | `null` | `null` |
| `game_hud_idle20s_after_event_driven` | 1/1 | 20010.994 | **0.000** (-100%) | **0** (-100%) | **2** (-99.68%) | **81.00** (-4.57 MiB) | `null` | `null` |

> **측정 주석:**
> - `designer_idle20s_after_event_driven`의 `idle_cpu_ms = 46.875 ms`는 2회 wakeup 외에 Windows `GetProcessTimes`의 15.625 ms 퀀텀 해상도와 D3D12 드라이버/백그라운드 스레드 3 ticks 활동이 포함된 실측값이며 그대로 보존한다.
> - `gpu_timestamp_ms`와 `vram_dedicated_bytes`는 본 실행에서 미계측이므로 `null` 정책을 준수한다.

## 3. 회귀 검증 및 한계

- **기존 D3D12 WARP 회귀 테스트:** `ctest --test-dir out/p15-18-sdk-win -R "sdk_(ide|designer|game_hud)"` **4/4 PASS** (`sdk_ide_mvp_warp`, `sdk_designer_mvp_warp`, `sdk_designer_ide_start_screen_warp`, `sdk_game_hud_warp`)
- **재현 명령:**
  ```sh
  py tools/run_p18_windows_startup_idle.py --build-dir out/p15-18-sdk-win --out-dir benchmarks/results/phase18/2026-12-01/win-d3d12-startup-idle-01 --startup-warmup 1 --startup-repeats 3 --short-idle-ms 2000 --long-idle-ms 20000
  ```
- **한계 및 상위 `P18-02` 잔여:** Linux Vulkan / macOS Metal 제품 앱 Startup/Idle 최적화 및 상위 `P18-01` 크로스 플랫폼 기준선은 별도 환경이 필요하므로 `P18-02`는 `planned` 상태를 유지한다.

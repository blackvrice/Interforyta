# P18-11 Windows D3D12 신규 제품 3종 Startup / 20s Idle 전·후 쌍 벤치마크 요약

- **기록 시각(UTC):** `2026-12-01T08:16:30.444894+00:00`
- **Git HEAD:** `dfe46a93cf71b12d14052d9db39b753f8e62d8e9`
- **환경:** `Windows-11-10.0.26300-SP0` (`out/p15-18-sdk-win`, 숨김 HWND + D3D12 물리 GPU, 직렬 실행)
- **정확성 전체 통과:** `PASS`

## 1. 반복 기동(Startup) + 2초 유휴 (Warmup 1 + Measured 3)

| 워크로드 | PASS | Startup Total P50 (ms) | App Init P50 (ms) | Surface P50 (ms) | First Present P50 (ms) | Idle CPU P50 (ms) | Idle Presents P50 | Loop Wakeups P50 | Working Set P50 (MiB) |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| `ide_startup_before_legacy_poll` | 3/3 | 1290.393 | 1261.344 | 10.368 | 19.116 | 0.0 | 0.0 | 131.0 | 81.64 |
| `ide_startup_after_event_driven` | 3/3 | 1212.186 | 1184.125 | 9.198 | 22.853 | 0.0 | 0.0 | 2.0 | 81.79 |
| `designer_startup_before_legacy_poll` | 3/3 | 630.507 | 593.087 | 8.634 | 26.544 | 0.0 | 0.0 | 131.0 | 81.51 |
| `designer_startup_after_event_driven` | 3/3 | 633.889 | 593.902 | 8.478 | 31.742 | 0.0 | 0.0 | 2.0 | 81.61 |
| `game_hud_startup_before_legacy_poll` | 3/3 | 609.37 | 578.126 | 7.732 | 21.241 | 234.375 | 63.0 | 64.0 | 82.32 |
| `game_hud_startup_after_event_driven` | 3/3 | 631.505 | 598.158 | 13.484 | 26.604 | 0.0 | 0.0 | 2.0 | 80.99 |

## 2. 20초 장시간 유휴(20s Idle) 전·후 비교

| 워크로드 | PASS | Idle Wall (ms) | Idle CPU (ms) | Idle Presents | Loop Wakeups | Working Set (MiB) | GPU Timestamp | Dedicated VRAM |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| `ide_idle20s_before_legacy_poll` | 1/1 | 20002.993 | 15.625 | 0.0 | 1292.0 | 81.54 | `null` | `null` |
| `ide_idle20s_after_event_driven` | 1/1 | 19999.141 | 0.0 | 0.0 | 2.0 | 81.61 | `null` | `null` |
| `designer_idle20s_before_legacy_poll` | 1/1 | 19993.045 | 15.625 | 0.0 | 1291.0 | 81.64 | `null` | `null` |
| `designer_idle20s_after_event_driven` | 1/1 | 19997.095 | 46.875 | 0.0 | 2.0 | 81.56 | `null` | `null` |
| `game_hud_idle20s_before_legacy_poll` | 1/1 | 20024.314 | 2656.25 | 626.0 | 627.0 | 85.57 | `null` | `null` |
| `game_hud_idle20s_after_event_driven` | 1/1 | 20010.994 | 0.0 | 0.0 | 2.0 | 81.0 | `null` | `null` |

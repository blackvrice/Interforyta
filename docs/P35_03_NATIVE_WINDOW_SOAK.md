# P35-03: 실제 Native Window 장시간 안정성(30분+ Soak) 및 리소스 추세 검증 보고서

- **작업 ID**: `P35-03`
- **측정 일자**: `2026-12-08`
- **환경**: Windows 11, MSVC 19.44 (`vcvars64`, C++23, Release), GraphicsSDK snapshot `681f0b33a5c4ae866ccc5bf7a89e77639ddccb5d`
- **측정 바이너리**: `gui_sdk_p35_native_window_soak` (`tests/sdk_p35_native_window_soak_tests.cpp`, CTest `sdk_p35_native_window_soak_warp_smoke`)
- **원시 JSON 증거**:
  - 물리 GPU 30분+ 본 Soak: `benchmarks/results/phase35/2026-12-08/p35-03-native-window-soak/hardware_gtx1660s_30min.json`
  - WARP Validation + Device Lost 스모크: `benchmarks/results/phase35/2026-12-08/p35-03-native-window-soak/warp_validation_smoke.json`

## 1. 물리 GPU 30분+ 본 Soak 실측 결과 (GTX 1660 SUPER, D3D12)

숨김 Win32 Native Window(`WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW`, 전경 창 조작 0) + D3D12 Native Swapchain에서 **30분 5초(`1,805.022초`)** 동안 10초 간격 183개 시계열 샘플을 수집했다.

| 지표 | 측정값 | 판정 |
| --- | ---: | --- |
| **실제 수행 시간** | **`1,805.022 초` (30분 5초)** | PASS (`>= 1,800s`) |
| **총 사이클 / 총 Native Present** | `42,320` 사이클 / **`44,548` Present** | PASS |
| **Swapchain Resize (`1280×720`↔`1600×900`↔`1024×640`)** | `3,847` 회 | PASS |
| **최소화 / 복원 시뮬레이션 (On-Demand 유휴 skip 포함)** | `3,256` 회 | PASS |
| **다중 창 + Docking Tear-Off Floating 생성/Present/즉시 파괴** | `2,228` 회 | PASS |
| **DPI 전환 (`1.0`/`1.25`/`1.5`/`2.0`)** | `6,046` 회 | PASS |
| **Modal Dialog 열기 / 닫기** | `7,054` 회 | PASS |
| **공식 6종 테마 전환** | `8,464` 회 | PASS |
| **Private Memory 추세 (`t >= 60.15s` 안정 구간)** | `399.62 MiB` → `214.19 MiB` (`drift = -185.43 MiB`, `slope = -96.78 MiB/h`) | PASS (누수 0) |
| **Working Set 추세 (`t >= 60.15s` 안정 구간)** | `123.94 MiB` → `126.00 MiB` (`slope = +5.10 MiB/h`) | PASS (안정) |
| **GDI 핸들 추세 (`t >= 60.15s`)** | `6` → `6` (**`gdi_drift = 0`**) | PASS |
| **USER 핸들 추세 (`t >= 60.15s`)** | `6` → `6` (**`user_drift = 0`**) | PASS |
| **GPU Live Surfaces (종료 후)** | **`0`** (`leaked_surfaces = 0`) | PASS |

## 2. WARP + D3D12 Validation & Device Lost 복구 검증 (`validation=true`)

- **실행 조건**: WARP 소프트웨어 어댑터, `validation=true`, `enable_device_loss_testing=true`, `10.02초` (`189` 사이클, `199` Present)
- **오퍼레이션**: Resize `17`회, 최소화/복원 `15`회, 다중 창 Docking Floating `10`회, DPI 전환 `27`회, Modal Dialog `32`회, 테마 전환 `38`회, **연속 Device Lost & Recovery `7`회**
- **결과**: D3D12 Validation 오류 **0건**, `gdi_drift = 0` (`2 → 2`), `user_drift = 0` (`4 → 4`), `leaked_surfaces = 0`
- **CTest**: `sdk_p35_native_window_soak_warp_smoke` — **1/1 Passed** (`5.25 sec`)

## 3. 재현 명령

```powershell
# 1. 물리 GPU 30분+ 본 Soak
out\v0.1.0-sdk050-win\gui_sdk_p35_native_window_soak.exe --duration-sec 1805 --sample-interval-sec 10 --sleep-ms 25 --json-out benchmarks/results/phase35/2026-12-08/p35-03-native-window-soak/hardware_gtx1660s_30min.json

# 2. WARP Validation + Device Lost 스모크 및 CTest
out\v0.1.0-sdk050-win\gui_sdk_p35_native_window_soak.exe --warp --validation --duration-sec 10 --sample-interval-sec 1 --sleep-ms 10 --json-out benchmarks/results/phase35/2026-12-08/p35-03-native-window-soak/warp_validation_smoke.json
ctest --test-dir out/v0.1.0-sdk050-win -R sdk_p35_native_window_soak_warp_smoke --output-on-failure
```

## 4. 한계 및 투명성 기록

- 물리 GPU(`GTX 1660 SUPER`)에서는 시스템 TDR을 강제 유발하지 않기 위해 `device_recovery=0`이며, 실제 `removeDeviceForTesting` → `recoverDevice` 반복 복구는 WARP `validation=true` 경로에서 `7`회 연속 검증으로 분리 봉인했다.
- 본 실측은 Windows 11 D3D12 기준이며, Linux Vulkan / macOS Metal 장시간 Soak은 해당 OS 실기 환경 확보 시 별도 run으로 기록한다.

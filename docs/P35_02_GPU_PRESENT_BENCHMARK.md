# P35-02 실제 GPU 프레임 성능 실측 보고서 (1080p / 4K Native Swapchain Present — Readback 제외)

- **측정일:** `2026-12-08`
- **실행 바이너리:** `gui_sdk_p35_gpu_present_benchmark` (`tests/sdk_p35_gpu_present_benchmark.cpp`, CTest `sdk_p35_gpu_present_benchmark_warp`)
- **원자료 JSON 증거:**
  - [hardware_gtx1660s.json](../benchmarks/results/phase35/2026-12-08/p35-02-gpu-present-1080p-4k/hardware_gtx1660s.json)
  - [warp_validation.json](../benchmarks/results/phase35/2026-12-08/p35-02-gpu-present-1080p-4k/warp_validation.json)
- **측정 환경:** Windows x64, MSVC 19.44 (`Release`, `/O2 /Ob2`), `reuse_upload_buffers=true`, `reuse_command_lists=true`, 숨김 Win32 `HWND` Swapchain (`measurement_mode="native_swapchain_present_no_readback"`, 기존 `P26-03` Offscreen Readback 기준선과 조건 분리).
- **씬 구성:** 실제 200개 혼합 `UiControlHost` 컨트롤 (`Button`/`CheckBox`/`TextBox`/`ProgressBar`), `1,307` DrawCommands → **`2` GPU DrawCalls** 배칭.

---

## 1. 물리 GPU (`NVIDIA GeForce GTX 1660 SUPER`, D3D12) 1080p / 4K 실측

| 항목 | 1080p (`1920×1080`, 40샘플) | 4K (`3840×2160`, 30샘플) |
| --- | ---: | ---: |
| **순수 GPU Timestamp (`gpu_pass_ms` P50 / P95 / P99)** | **`0.7699` / `0.7744` / `0.7762` ms** | **`2.0194` / `2.4485` / `2.4658` ms** |
| **CPU 준비+제출 (`present_cpu_submit_ms` P50 / P95)** | `3.5005` / `3.8073` ms | `7.9354` / `8.6412` ms |
| **DXGI Present 호출 (`present_call_cpu_ms` P50 / P95)** | `0.1026` / `0.1218` ms | `0.1212` / `0.1445` ms |
| **Native Present Wall (`present_wall_ms` P50 / P95 / P99)** | **`4.3040` / `4.6493` / `4.7192` ms** | **`10.0027` / `11.1331` / `11.2220` ms** |
| **처리량 (`FPS P50` / `1% Low FPS`)** | **`232.34 FPS` / `211.90 FPS`** | **`99.97 FPS` / `89.11 FPS`** |
| **대조: Offscreen With Readback (`offscreen_readback_ms` P50)** | `11.0946 ms` (Readback 제외 시 **2.58×** 빠름) | `35.2598 ms` (Readback 제외 시 **3.52×** 빠름) |
| **GPU DrawCalls / 종료 시 누수 Surface** | `2` / `0` | `2` / `0` |

## 2. 소프트웨어 검증 (`WARP`, D3D12 `validation=true`) 1080p 실측

| 항목 | 1080p (`1920×1080`, 6샘플) | 4K (`3840×2160`) |
| --- | ---: | ---: |
| **순수 GPU Timestamp (`gpu_pass_ms` P50 / P95)** | `28.3268` / `28.4084` ms | `null` (소프트웨어 스킵) |
| **Native Present Wall (`present_wall_ms` P50 / P95)** | `32.4797` / `32.6911` ms (`30.79 FPS`) | `null` |
| **대조: Offscreen With Readback (`offscreen_readback_ms` P50)** | `37.2407 ms` | `null` |
| **D3D12 Validation 오류 / 누수 Surface** | **`0` / `0`** | — |

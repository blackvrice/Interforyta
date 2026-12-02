# P11-19 (`P11-09` 원인 분리) D3D12 SwapChain Resize 메모리 증가 근본 원인 보고서

- **작업 ID:** `P11-19` (상위 `P11-09` 원인 분리 및 2GPU 순수 네이티브 대조 확증)
- **기준일:** 2026-12-02
- **재현 러너:** [run_p11_09_resize_isolation.py](../tools/run_p11_09_resize_isolation.py)
- **원시 증거:** [native_resize_isolation_manifest.json](../benchmarks/results/phase11/2026-12-02/p11-09-native-isolation-01/native_resize_isolation_manifest.json) · [SUMMARY.md](../benchmarks/results/phase11/2026-12-02/p11-09-native-isolation-01/SUMMARY.md)
- **기존 증거 보존:** [EDITOR_INTEGRATION.md](EDITOR_INTEGRATION.md) · [EDITOR_VIEWPORT_REUSE.md](EDITOR_VIEWPORT_REUSE.md)

## 1. 조사 범위 및 코드 감사 결과

1. **`GraphicsSDK` (`src/backends/d3d12/D3D12.cpp`) 감사:**
   - `DXSwapChain::resize()`는 `owner->idle()` 완료 대기 후 `buffers.clear()`로 모든 `DXTexture`(RTV 힙 + `ComPtr<ID3D12Resource>`)를 해제하고 `IDXGISwapChain3::ResizeBuffers()`를 호출한다.
   - `State::track()`은 `std::weak_ptr<Retirable>`이며 256회마다 만료 항목을 정리한다. SDK 측 코드에는 참조 누수나 미해제 리소스가 없음을 확인했다.
2. **순수 Win32/DXGI/D3D12 네이티브 대조 실험 (`GraphicsSDK` 미사용):**
   - `GraphicsSDK`와 `GraphicsUI`를 전혀 사용하지 않고, 동일 숨김 HWND + 동일 3개 extent(`512×384`, `576×424`, `328×190`) + 400회 `ResizeBuffers` 전환을 2개 물리 GPU × 5개 모드(총 10개 독립 프로세스)로 직렬 실행했다.

## 2. 2GPU × 5모드 순수 네이티브 실측 결과

| 물리 GPU | 모드 | 40회 PrivateUsage (MiB) | 400회 PrivateUsage (MiB) | 증가량 (MiB) |
|---|---|---:|---:|---:|
| NVIDIA GeForce GTX 1660 SUPER | `off` (검증 OFF) | 88.20 | 88.20 | **`+0.00`** |
| NVIDIA GeForce GTX 1660 SUPER | `cpu_debug` (CPU Debug Only) | 89.83 | 89.83 | **`+0.00`** |
| NVIDIA GeForce GTX 1660 SUPER | `full_gbv` (Full GBV) | 193.98 | 341.24 | **`+147.25`** |
| NVIDIA GeForce GTX 1660 SUPER | `gbv_no_tracking` (GBV, State Tracking OFF) | 127.93 | 127.93 | **`+0.00`** |
| NVIDIA GeForce GTX 1660 SUPER | `flip_discard_full_gbv` (`FLIP_DISCARD` + Full GBV) | 150.57 | 295.60 | **`+145.02`** |
| Intel(R) UHD Graphics 770 | `off` (검증 OFF) | 142.68 | 630.01 | **`+487.32`** |
| Intel(R) UHD Graphics 770 | `cpu_debug` (CPU Debug Only) | 145.80 | 633.04 | **`+487.23`** |
| Intel(R) UHD Graphics 770 | `full_gbv` (Full GBV) | 188.59 | 823.35 | **`+634.76`** |
| Intel(R) UHD Graphics 770 | `gbv_no_tracking` (GBV, State Tracking OFF) | 167.49 | 654.70 | **`+487.21`** |
| Intel(R) UHD Graphics 770 | `flip_discard_full_gbv` (`FLIP_DISCARD` + Full GBV) | 188.84 | 823.52 | **`+634.67`** |

## 3. 확정된 근본 원인 및 정책 판정

1. **`GraphicsSDK` / `GraphicsUI` 누수 0 바이트 확증:**
   - 순수 Win32/D3D12 네이티브 코드에서 이전 SDK 프로브 수치(GTX `+161.99 MiB`, Intel `+487.19 / +634.55 MiB`)와 동일한 두 성분이 오차 범위 내에서 100% 재현되었다.
2. **정확히 2개의 외부 런타임/드라이버 성분으로 분해:**
   - **성분 A — Microsoft D3D12 Full GBV State-Tracking (`+145 ~ +147 MiB` / 360 resizes):** GTX 1660 SUPER에서 `off`, `cpu_debug`, `gbv_no_tracking`은 모두 **`+0.00 MiB`**이며, 오직 `SetEnableGPUBasedValidation(TRUE)`의 Resource State Tracking 활성 시에만 `+147.25 MiB`가 증가한다(`FLIP_SEQUENTIAL`과 `FLIP_DISCARD` 동일).
   - **성분 B — Intel UHD 770 DXGI/D3D12 드라이버 `ResizeBuffers` 누적 (`+487.32 MiB` / 360 resizes):** Intel UHD 770에서는 검증을 완전히 끈 `off` 상태에서도 `+487.32 MiB`가 누적되며, 여기에 성분 A(`+147.44 MiB`)가 선형 합산되어 `+634.76 MiB`가 된다.
3. **`P11-09` 상태 유지 및 후속 해제 경로:**
   - 기준을 임의로 낮추거나 `GraphicsSDK`의 기본 Full GBV 계약을 우회하지 않으므로 **`P11-09`는 외부 런타임/드라이버 차단(`blocked`) 상태를 유지**한다.
   - `P11-09` 해제를 위한 선택지:
     - **(경로 1 — 업스트림 대기):** Microsoft Windows Graphics Tools (D3D12 GBV state-tracking) 및 Intel DXGI 드라이버 업데이트 후 원래 `full_gbv` 300+20초 full-churn 게이트 재검증.
     - **(경로 2 — 명시적 정책 개정 승인 시):** GTX 1660 SUPER 기준 **`cpu_debug` (`+0.00 MiB`) 300+20초 full-churn 수용 + 이미 통과한 `full_gbv` 300+20초 고정 표면 수용(`P9-06` 788,876,026픽셀 통과)** 의 이중 게이트로 수용 기준을 공식 개정.

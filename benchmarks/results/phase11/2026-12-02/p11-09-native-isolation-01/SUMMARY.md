# P11-19 (P11-09 원인 분리) 순수 Win32/DXGI/D3D12 ResizeBuffers 400회 대조 요약

- **기록 시각(UTC):** `2026-12-02T03:15:08.479366+00:00`
- **Git HEAD:** `c2ad62a6054fc44181cfdc7f1635e60ad94ff27f`
- **환경:** `Windows-11-10.0.26300-SP0` (GraphicsSDK 미사용 순수 네이티브 Win32/D3D12, 400회 전환)

| 물리 GPU | 모드 | 40회 PrivateUsage (MiB) | 400회 PrivateUsage (MiB) | 증가량 (MiB) |
|---|---|---:|---:|---:|
| NVIDIA GeForce GTX 1660 SUPER | `off` | 88.20 | 88.20 | **+0.00** |
| NVIDIA GeForce GTX 1660 SUPER | `cpu_debug` | 89.83 | 89.83 | **+0.00** |
| NVIDIA GeForce GTX 1660 SUPER | `full_gbv` | 193.98 | 341.24 | **+147.25** |
| NVIDIA GeForce GTX 1660 SUPER | `gbv_no_tracking` | 127.93 | 127.93 | **+0.00** |
| NVIDIA GeForce GTX 1660 SUPER | `flip_discard_full_gbv` | 150.57 | 295.60 | **+145.02** |
| Intel(R) UHD Graphics 770 | `off` | 142.68 | 630.01 | **+487.32** |
| Intel(R) UHD Graphics 770 | `cpu_debug` | 145.80 | 633.04 | **+487.23** |
| Intel(R) UHD Graphics 770 | `full_gbv` | 188.59 | 823.35 | **+634.76** |
| Intel(R) UHD Graphics 770 | `gbv_no_tracking` | 167.49 | 654.70 | **+487.21** |
| Intel(R) UHD Graphics 770 | `flip_discard_full_gbv` | 188.84 | 823.52 | **+634.67** |

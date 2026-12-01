# P18-10 Windows D3D12 신규 제품 3종 통합 성능 기준선

- **Git HEAD:** `05845707c1c7e42eadf3f6d58be4916d73d6203f`
- **환경:** `Windows-11-10.0.26300-SP0` (`out/p15-18-sdk-win`, 직렬 독립 프로세스, 오프스크린)
- **전체 정확성:** `PASS` (warmup 1회 + 측정 5회)

| 워크로드 | 정확성 | Wall P50 (ms) | Wall P95 (ms) | Wall P99 (ms) | Wall Max (ms) | GPU Timestamp | VRAM |
| --- | --- | ---: | ---: | ---: | ---: | --- | --- |
| `ide_d3d12_hardware` | 5/5 PASS | 1837.226 | 1861.622 | 1861.622 | 1861.622 | `null` | `null` |
| `ide_d3d12_warp_validation` | 5/5 PASS | 1959.108 | 2063.669 | 2063.669 | 2063.669 | `null` | `null` |
| `designer_start_screen_d3d12_hardware` | 5/5 PASS | 339.959 | 363.007 | 363.007 | 363.007 | `null` | `null` |
| `designer_start_screen_d3d12_warp_validation` | 5/5 PASS | 463.689 | 469.121 | 469.121 | 469.121 | `null` | `null` |
| `game_hud_3d_d3d12_hardware` | 5/5 PASS | 677.575 | 757.741 | 757.741 | 757.741 | `null` | `null` |
| `game_hud_3d_d3d12_warp_validation` | 5/5 PASS | 854.237 | 895.023 | 895.023 | 895.023 | `null` | `null` |

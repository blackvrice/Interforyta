# P18-12 Windows GXML/GCSS 증분 AOT 빌드 및 Hot Reload 비용 실측 요약

- **기록 시각(UTC):** `2026-12-01T08:27:11.802852+00:00`
- **Git HEAD:** `dd4246a11876e656309b874a116368842f8c7119`
- **환경:** `Windows-11-10.0.26300-SP0` / Python `3.14.5` (warmup 3 + measured 15)
- **정확성 동치성:** `72/72` PASS · **Invalid Source Last-Good 보존:** `18/18` PASS
- **상주 워커 Working Set:** `23.96 MiB` (`25128960` bytes)

| 시나리오 | Clean CLI P50 (ms) | Cached CLI P50 (ms) | 상주 워커 P50 (ms) | 상주 워커 P95 (ms) | Clean 대비 배속 |
|---|---:|---:|---:|---:|---:|
| `noop_build` | 171.386 | 198.689 | 30.668 | 39.416 | **5.59x** |
| `style_change` | 176.053 | 187.166 | 16.028 | 58.403 | **10.98x** |
| `markup_change` | 172.993 | 187.976 | 15.298 | 20.755 | **11.31x** |
| `schema_model_change` | 176.633 | 182.571 | 16.627 | 41.433 | **10.62x** |
| `invalid_source_rollback` | 168.038 | 163.154 | 4.338 | 5.41 | **38.74x** |

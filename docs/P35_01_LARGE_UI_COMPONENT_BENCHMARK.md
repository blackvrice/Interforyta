# P35-01 실제 대규모 UI Component 벤치마크 실측 보고서

- **측정일:** `2026-12-08`
- **실행 바이너리:** `gui_core_p35_large_ui_benchmark` (`tests/core_p35_large_ui_benchmark.cpp`, CTest `core_p35_large_ui_benchmark_contracts`)
- **원자료 JSON 증거:** [results.json](../benchmarks/results/phase35/2026-12-08/p35-01-large-ui-component/results.json)
- **측정 환경:** Windows x64, MSVC 19.44 (`Release`, `/O2 /Ob2`), `measurement_mode="real_ui_component_tree"` (CPU 단독, GPU 미포함 — 기존 `P26-03` 단일 Component Offscreen 기준선과 조건 분리)

---

## 1. 실제 Component 트리 · 부분 갱신 · 입력 · 100k 데이터 실측 결과

| 워크로드 | 규모 / 커맨드 수 | Warmup / 반복 | P50 (ms) | P95 (ms) | P99 (ms) |
| --- | --- | --- | ---: | ---: | ---: |
| **실제 1,001 Component 전체 빌드 (`UiControlHost` + GCSS + Template)** | `1,001` 컴포넌트 / `7,227` DrawCommands | `2` / `10` | `1.8838` | `2.1950` | `2.1950` |
| **1,001 Component 단일 필드 Binding 갱신 (`notifyFieldChanged`)** | `1,001` 컴포넌트 | `3` / `20` | `1.8805` | `2.0977` | `2.2196` |
| **1,001 Component Input HitTest + PointerMove** | `1,001` 컴포넌트 | `5` / `50` | `0.0005` | `0.0006` | `0.0006` |
| **실제 10,111 Component 깊은 중첩(`depth=4`) 전체 Layout + DisplayList** | `10,111` 컴포넌트 / `50,002` DrawCommands | `1` / `5` | `7.1333` | `7.2855` | `7.2855` |
| **10,111 Component `LayoutCache::measureIncremental` 1개 리프 부분 갱신** | `10,111` 컴포넌트 | `2` / `10` | `0.8827` | `0.9855` | `0.9855` |
| **100,000행 `TableEditorModel` 가상화 스크롤 + 희소 편집** | `100,000 × 12` 셀 | `3` / `20` | `0.0001` | `0.0012` | `0.0014` |
| **100,000행 `CodeEditorMinimap` + 100,000pt `PlotViewModel` 다운샘플링** | `100k` 행 + `100k` 포인트 | `3` / `20` | `0.1546` | `0.1576` | `0.1585` |

- **메모리 (`PrivateUsage`):** 시작 `0.793 MiB` → 1k + 10k + 100k 모델 전체 상주 후 `20.473 MiB`.
- **증분 레이아웃 가속:** 10,111개 실제 컴포넌트 트리에서 `LayoutCache::measureIncremental` 부분 갱신(`0.8827 ms`)은 전체 빌드(`7.1333 ms`) 대비 **8.08배** 빠르며 60Hz(16.67ms) 프레임 예산의 5.3% 수준이다.

## 2. 재현 명령

```sh
out\v0.1.0-sdk050-win\gui_core_p35_large_ui_benchmark.exe --json-out benchmarks/results/phase35/2026-12-08/p35-01-large-ui-component/results.json
ctest --test-dir out/v0.1.0-sdk050-win -R core_p35_large_ui_benchmark_contracts --output-on-failure
```

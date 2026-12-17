# Interforyta Performance Benchmark Results (v1.1.0 – v1.3.0)

모든 수치는 Windows x64, MSVC 19.44 (Visual Studio 2022, Release `/O2`), 동일 호스트에서 직접 실행해 측정한 실측값이다. 미측정 항목은 `null`로 표기한다.

## 1. v1.1.0 Runtime Optimization (`core_v110_runtime_tests`)

### 1.1 Virtualization — 1,000,000 Variable-Height Rows (`VirtualCanvasModel`)

- 시나리오: 1,000,000행(500,000번 행 가변 높이 48px, 나머지 24px), 800×600 뷰포트, overscan=4, 중앙(500,000행 부근) 100회 스크롤 + `realizeRows`
- 실체화 행 수: `<= 40` / `1,000,000`
- **P50**: `0.3 µs` | **P95**: `0.4 µs` | **P99**: `1.2 µs`

### 1.2 Frame Scratch Memory — `FrameArena` vs Standard Heap (`std::vector`)

- 시나리오: 프레임당 `4,096 × 2` `uint64_t` 임시 버퍼 할당·쓰기 (200회 반복, 워밍업 후 측정)
- `INTERFORYTA_USE_AXIONTELA=ON` (`axiontela::Arena`):
  - Standard Heap P50: `19.6 µs`
  - `FrameArena` P50: **`1.3 µs`** (**15.1×** 빠름, steady-state 추가 블록 할당 0)

## 2. v1.2.0 Parallel UI Frame Pipeline (`core_v120_parallel_pipeline_tests`)

- 시나리오: 10,000 UI 노드 (21,877 `RenderCommand` 생성, 배경/테두리/텍스트/클립 혼합, 1회 워밍업 + 5회 측정 P50)
- 정확성: Sequential(0) 대비 1/2/4/8 Worker 결과 **100% 비트 동치** 확인

| 구성 | Sequential (0) | 1 Worker | 2 Workers | 4 Workers | 8 Workers | 비고 |
|---|---:|---:|---:|---:|---:|---|
| Standalone (`PersistentWorkerPool`) | `5637.4 µs` | `8466.3 µs` | `6513.6 µs` | `4811.8 µs` | **`3660.2 µs`** | 8W vs Seq: **1.54×** |
| Axiontela v0.3.0 (`JobSystem`) | `2691.2 µs` | `4332.4 µs` | `3697.1 µs` | `2851.6 µs` | **`2276.9 µs`** | 8W vs Seq: **1.18×**, 8W vs Standalone 8W: **1.61×** |

## 3. 미측정 항목 (명시적 구분)

- Linux 물리 Vulkan GPU / macOS 물리 Metal GPU 프레임 타임 및 VRAM: `null` (Windows 단독 호스트, 물리 Linux/macOS 장비 미보유)
- 외부 경쟁 프레임워크(Qt/ImGui/Slint/RmlUi) v1.3.0 동일 환경 재측정: `null` (기존 GraphicsUI P0~P18 원시 벤치마크 증거는 `benchmarks/results/`에 그대로 보존)

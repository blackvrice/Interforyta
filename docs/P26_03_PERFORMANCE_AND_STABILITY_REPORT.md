# P26-03 1080p/4K 대규모 성능·안정성 실측 보고서 (Windows D3D12 봉인)

- **기준일:** `2026-12-07`
- **기준 버전:** `GraphicsUI 1.0.0` (`GraphicsSDK 0.5.0` verified pin, commit `681f0b33a5c4ae866ccc5bf7a89e77639ddccb5d`)
- **벤치마크 실행 파일:** `gui_sdk_p26_perf_soak_bench` (`tests/sdk_p26_perf_soak_bench.cpp`)
- **원자료 JSON 증거:**
  - [hardware_gtx1660s.json](../benchmarks/results/phase26/2026-12-07/win-gtx1660s-1080p-4k/hardware_gtx1660s.json)
  - [warp_validation.json](../benchmarks/results/phase26/2026-12-07/win-gtx1660s-1080p-4k/warp_validation.json)

---

## 1. 측정 환경

| 항목 | Windows 물리 GPU | Windows 소프트웨어 검증 | Linux Vulkan | macOS Metal |
| --- | --- | --- | --- | --- |
| **OS / 아키텍처** | Windows x64 | Windows x64 | 미실행 (물리 장비 대기) | 미실행 (물리 장비 대기) |
| **GPU / 백엔드** | `NVIDIA GeForce GTX 1660 SUPER` (D3D12) | `WARP` (D3D12, `validation=true`) | Vulkan (미실행) | Metal (미실행) |
| **컴파일러 / 최적화** | MSVC 19.44 (`Release`, `/O2 /Ob2`) | MSVC 19.44 (`Release`, `/O2 /Ob2`) | — | — |
| **리소스 재사용** | `reuse_upload_buffers=true`, `reuse_command_lists=true` | 동일 | — | — |

---

## 2. CPU 대규모 UI·데이터·테마 전환 실측 (P50 / P95 / P99, ms)

| 워크로드 | P50 (ms) | P95 (ms) | P99 (ms) | 비고 |
| --- | ---: | ---: | ---: | --- |
| **1,000 컨트롤 레이아웃 + DisplayList** | `0.2179` | `0.3043` | `0.3043` | 10회 측정 |
| **10,000 컨트롤 레이아웃 + DisplayList** | `0.8865` | `1.1714` | `1.1714` | 10회 측정 (< 1.2ms) |
| **100,000행 Table + 100,000pt Plot + 100,000행 Minimap 합산** | `0.1902` | `0.2029` | `0.2029` | 15회 측정 (가상화/Min-Max 다운샘플링) |
| **공식 테마 전환 + Dialog 테마 상속 동기화** | `0.0002` | `0.0007` | `0.0011` | 25회 측정 (`0.2 µs`) |

---

## 3. GPU 1080p / 4K 렌더링 및 고비용 Material 패스 실측

> [!NOTE]
> 아래 프레임 타임은 `OffscreenTarget` 전체 프레임 readback 비용이 포함된 end-to-end 측정치이며, Warmup 2프레임 후 측정되었다.

| 해상도 · 패스 | GTX 1660 SUPER P50 (ms) | GTX 1660 SUPER P95 (ms) | WARP (`validation=true`) P50 (ms) |
| --- | ---: | ---: | ---: |
| **1080p (`1920×1080`) UI 1,000 컨트롤** | `9.7162` | `11.8519` | `10.1250` |
| **1080p Material High (`macos.glass.dark` Kawase Blur)** | `10.1970` | `12.5794` | `128.3035` |
| **1080p Material Disabled (Fallback)** | `9.5347` | `12.0140` | `24.2465` |
| **4K (`3840×2160`) UI 1,000 컨트롤** | `32.9165` | `44.9214` | `null` (소프트웨어 스킵) |
| **4K Material High (`macos.glass.dark` Kawase Blur)** | `33.9216` | `39.5065` | `null` |
| **4K Material Disabled (Fallback)** | `33.5581` | `40.5055` | `null` |

- **GPU 소재 패스 가속 효과:** 1080p 고비용 Kawase Blur에서 물리 GPU(`10.1970 ms`)는 WARP(`128.3035 ms`) 대비 **12.58배** 빠르며, Disabled 대비 순수 Material 패스 추가 비용은 1080p 약 **`0.66 ms`**, 4K 약 **`0.36 ms`** 수준이다.

---

## 4. 반복 리사이즈·테마 전환 Soak 안정성 (PrivateUsage)

| 실행 환경 | 스텝 수 | Warmup 후 메모리 (MiB) | 종료 시 메모리 (MiB) | 정상 상태 증감 (`steady_delta_mib`) | D3D12 Validation 오류 |
| --- | ---: | ---: | ---: | ---: | ---: |
| **GTX 1660 SUPER (D3D12)** | `60` | `389.2070` | `385.6797` | **`-3.5273 MiB`** (누수 0) | N/A (`validation=false`) |
| **WARP (D3D12, `validation=true`)** | `10` | `125.6445` | `122.1172` | **`-3.5273 MiB`** (누수 0) | **0** |

---

## 5. 크로스 플랫폼 미완료 및 차단 조건

- **Windows x64 (D3D12 물리 GPU GTX 1660 SUPER + WARP validation):** **완료 및 봉인**.
- **Linux x64 물리 Vulkan GPU / macOS 물리 Metal GPU:** 현재 Windows 단독 호스트 환경에서 실행 불가하여 **미실행(`null`)** 으로 구분 기록한다. `P26-03` 최종 완료(`done`)는 해당 2개 OS 물리 GPU 실기 증거가 추가 확보된 뒤 판정한다.

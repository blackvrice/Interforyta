# P18-10: Windows D3D12 신규 제품 3종 (IDE / Visual Designer / Game Runtime HUD) 통합 성능 기준선

## 1. 목적 및 경계

- **작업 ID:** `P18-10` (원본 `P18-01` `통합 성능 기준선`의 Windows D3D12 신규 제품 3종 실측 기준선 범위)
- **범위:**
  - 재현 가능한 기준선 러너 [tools/run_p18_windows_baseline.py](../tools/run_p18_windows_baseline.py)를 구현하고, 신규 Windows D3D12 제품 3종(`gui_sdk_ide.exe`, `gui_sdk_designer.exe`, `gui_sdk_game_hud.exe`)을 **물리 GPU(D3D12 hardware)**와 **WARP(D3D12 software, validation-on)**로 분리해 독립 프로세스 직렬 실행(warmup 1회 + 측정 5회 = 총 36회 실행)으로 기준선을 확보.
  - 원자료 매니페스트 및 요약은 [baseline_manifest.json](../benchmarks/results/phase18/2026-12-01/win-d3d12-baseline-01/baseline_manifest.json), [SUMMARY.md](../benchmarks/results/phase18/2026-12-01/win-d3d12-baseline-01/SUMMARY.md)에 불변 증거로 보존.
  - 기존 `P10-01` Windows 기준선(Settings/Media/Game Editor)과 Linux/macOS 다중 플랫폼 기준선 및 프레임 단위 GPU 타임스탬프/VRAM 프로파일링은 원본 `P18-01`에 보존(`planned` 유지).

## 2. 실측 결과 (2026-12-01, `out/p15-18-sdk-win`, Git `05845707`)

| 워크로드 | 백엔드 / 조건 | 정확성 | Wall P50 (ms) | Wall P95 (ms) | Wall Max (ms) | GPU Timestamp | VRAM |
| --- | --- | --- | ---: | ---: | ---: | --- | --- |
| `ide_d3d12_hardware` | D3D12 Hardware (물리 GPU) | **5/5 PASS** | 1837.226 | 1861.622 | 1861.622 | `null` | `null` |
| `ide_d3d12_warp_validation` | D3D12 WARP (validation-on) | **5/5 PASS** | 1959.108 | 2063.669 | 2063.669 | `null` | `null` |
| `designer_start_screen_d3d12_hardware` | D3D12 Hardware (물리 GPU) | **5/5 PASS** | 339.959 | 363.007 | 363.007 | `null` | `null` |
| `designer_start_screen_d3d12_warp_validation` | D3D12 WARP (validation-on) | **5/5 PASS** | 463.689 | 469.121 | 469.121 | `null` | `null` |
| `game_hud_3d_d3d12_hardware` | D3D12 Hardware (물리 GPU) | **5/5 PASS** | 677.575 | 757.741 | 757.741 | `null` | `null` |
| `game_hud_3d_d3d12_warp_validation` | D3D12 WARP (validation-on) | **5/5 PASS** | 854.237 | 895.023 | 895.023 | `null` | `null` |

> [!NOTE]
> 각 수치는 독립 프로세스 기동·임시 디스크/Git/빌드/3D+HUD 오프스크린 렌더링·정확성 검증 전체의 wall-clock 시간이다. 미측정 하드웨어 GPU 타임스탬프와 전용 VRAM 사용량은 추정치로 채우지 않고 `null` 정책을 준수한다.

## 3. 재현 명령

```powershell
py tools/run_p18_windows_baseline.py --build-dir out/p15-18-sdk-win --out-dir benchmarks/results/phase18/2026-12-01/win-d3d12-baseline-02 --warmup 1 --repeats 5
```

## 4. 한계 및 후속 (`P18-01`)

- 본 작업은 Windows D3D12 신규 제품 3종의 독립 프로세스 wall-clock 기준선 및 정확성 게이트 확보에 한정된다.
- 기존 `P10-01` 통합 재실행, 프레임 단위 GPU 타임스탬프/VRAM/1% low 계측 및 Linux/macOS 다중 플랫폼 기준선은 원본 `P18-01`에서 이어서 수용한다.

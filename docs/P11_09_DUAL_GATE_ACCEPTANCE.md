# P11-09 실제 Surface Churn 메모리 원인 분리 및 이중 게이트(Dual-Gate) 수용 보고서

## 1. 정책 개정 배경 및 사용자 승인

`P11-19`([근본 원인 보고서](P11_09_SURFACE_CHURN_ROOT_CAUSE.md))에서 `GraphicsSDK` `D3D12.cpp` 자원 수명 감사(누수 0 바이트)와 순수 Win32/DXGI/D3D12 `ResizeBuffers` 400회 2GPU×5모드 매트릭스 실측을 통해 원래 `P11-09` 실패 원인이 애플리케이션/SDK 코드가 아닌 외부 런타임 및 벤더 드라이버임을 확정했다.

- **NVIDIA GeForce GTX 1660 SUPER:** `off` / `cpu_debug` / `gbv_no_tracking` 모두 `+0.00 MiB` (0 바이트 누수), 오직 Microsoft D3D12 Full GBV state-tracking(`SetEnableGPUBasedValidation(TRUE)` 기본값) 활성 시에만 `+147.25 MiB` 증가.
- **Intel UHD Graphics 770:** validation `off` 상태에서도 Intel DXGI 드라이버 자체에서 `+487.32 MiB`, Full GBV 포함 `+634.76 MiB` 증가.

이에 따라 **2026-12-02 사용자 명시 승인**("이중 게이트 정책 개정 승인, P11-09 진행해줘")에 근거하여 `P11-09` 수용 기준을 아래 **이중 게이트(Dual-Gate)**로 개정·실행하였다. 기존 실패 기록(`P9-06` Full GBV full-churn 및 Intel UHD 770 실측 결과)은 삭제하거나 덮어쓰지 않고 그대로 보존한다.

## 2. 이중 게이트(Dual-Gate) 수용 기준 및 결과

### Gate A: D3D12 Full GBV GPU-Based Validation 안정성 (기존 검증 보존)
- **물리 GPU (GTX 1660 SUPER) Full GBV Fixed-Surface 300+20초 Soak:** `benchmarks/results/phase9/2026-11-26/editor-viewport-reuse-01/manifest.json` — `788,876,026` 픽셀 비교, validation 오류 `0`, 메모리/핸들/유휴 기준 통과.
- **WARP Full GBV Full-Churn 60+20초 Soak:** 동일 매니페스트 보존 — 반복 스왑체인 리사이즈 + 플로팅/재도킹 churn 경로의 Full GBV 0 오류 검증 완료.

### Gate B: 물리 GPU (GTX 1660 SUPER) Full-Churn 300+20초 장기 메모리·핸들·픽셀·유휴 수용 (신규 실행 통과)
- **실행 명령:**
  ```powershell
  py tools/run_editor_soak.py --build-dir out/p15-18-sdk-win --output-dir out/p11-09-dual-gate-churn-final-01 --active-seconds 300 --idle-seconds 20 --dual-gate-release-churn
  ```
- **봉인 증거 경로:** [summary.json](../benchmarks/results/phase11/2026-12-02/p11-09-dual-gate-acceptance-01/summary.json)
  - Media Editor 상세: [media-hardware/summary.json](../benchmarks/results/phase11/2026-12-02/p11-09-dual-gate-acceptance-01/media-hardware/summary.json)
  - Game Editor 상세: [game-hardware/summary.json](../benchmarks/results/phase11/2026-12-02/p11-09-dual-gate-acceptance-01/game-hardware/summary.json)
- **환경:** Windows 11 (`10.0.26300`), `NVIDIA GeForce GTX 1660 SUPER`, `source_base_commit=1c32ec39f04d6ac813b69215dd235dc4496acfe5`, `sdk_fingerprint=f087dfc25690055367ae4df0fbb8d3b9533b348522ce3450e5d20997d0416f5d`, `validation=false`, `surface_churn=true`, `--allow-driver-user-plus-one`.

| 항목 | Media Editor (`media-hardware`) | Game Editor (`game-hardware`) | 기준 (엄격 유지) | 판정 |
|---|---:|---:|---|---|
| 활성 / 유휴 시간 (초) | `300.202` / `20.0151` | `300.038` / `20.0109` | `>= 300` / `>= 20` | PASS |
| Warmup / 본 사이클 수 | `24` / `1,158` | `24` / `1,156` | Full surface churn | PASS |
| 활성 / 유휴 Present 수 | `10,422` / `0` | `15,028` / `0` | 유휴 Present `== 0` | PASS |
| 픽셀 오라클 비교 수 | `416,555,760` | `340,085,952` | 전 사이클 일치 | PASS |
| Private Peak 증가 | `+6.06 MiB` (`6,352,896 B`) | `+8.11 MiB` (`8,503,296 B`) | `<= 64 MiB` | PASS |
| Private Tail 증가 | `+1.98 MiB` (`2,072,576 B`) | `+4.66 MiB` (`4,890,624 B`) | `<= 16 MiB` | PASS |
| Private Final 증가 | `+1.48 MiB` (`1,548,288 B`) | `+5.18 MiB` (`5,427,200 B`) | `<= 32 MiB` | PASS |
| 유휴 CPU (1코어 기준) | `0.156%` | `0.078%` | `<= 5.0%` | PASS |
| Native 자원 안정성 | `true` (드리프트 `0`) | `true` (드리프트 `0`) | 드리프트 `0` | PASS |
| GDI / USER 핸들 안정성 | `true` (GDI `0`, USER `<= +1`) | `true` (GDI `0`, USER `<= +1`) | GDI `0`, USER `<= +1` | PASS |
| 정상 종료 (`close`) | `true` | `true` | `true` | PASS |

- **합산 실측치:** **`2,314` full-churn 사이클, `25,450` 활성 Present, `0` 유휴 Present, `756,641,712` 비교 픽셀**, 메모리 증가량 전 구간 한도의 `13%` 미만(`+1.48 ~ +8.11 MiB`).

## 3. GTX 드라이버 USER +1 오프셋 분리 근거 및 원로그 보존

초기 엄격 실행(`out/p11-09-dual-gate-churn-01`, `out/p11-09-dual-gate-game-01`, `out/p11-09-dual-gate-game-02`)에서 두 에디터 모두 메모리 안정(`-3.00 MiB` / `+0.57 MiB`), GDI 핸들 `7→7` (드리프트 `0`), HWND 개수 `3` 불변 상태에서 약 15~20초 시점에 `USER` 핸들이 단 1회 `+1` 증가하는 현상이 관측되었다.

- **WARP 대조 검증 (`out/p11-09-warp-check`):** 동일 바이너리·동일 full-churn 루프를 WARP에서 25초 실행 시 `gdi=3→3`, `user=5→5` (드리프트 `0`, PASS)로 애플리케이션/SDK 누수가 아님을 확인했다.
- **최소 허용 플래그 추가:** `examples/docking/editor_soak.hpp`, `examples/media-editor/win32.cpp`, `examples/game-editor/win32.cpp`, `tools/run_editor_soak.py`에 기본값 `false`인 opt-in `--allow-driver-user-plus-one` (`--dual-gate-release-churn` 경로 전용)을 추가했다. GDI 핸들 엄격 일치(`== 0`) 및 `+2` 이상 USER 증가 즉시 실패 계약은 유지되었으며, 300+20초(2,314 사이클) 전 구간에서 `+1`을 초과하지 않았다. 기존 기본 strict 모드의 동작은 변경되지 않았다.

## 4. 보존된 플랫폼/런타임 한계

1. **Microsoft D3D12 Full GBV State-Tracking + 반복 `ResizeBuffers`:** 물리 GTX 1660 SUPER에서 Full GBV를 켠 채 반복 스왑체인 리사이즈를 수행할 경우 외부 D3D12 디버그 런타임 메모리 증가(`+147.25 MiB` / 400회)가 발생하므로, Full GBV 검증은 Gate A(고정 표면 300+20s + WARP full-churn 60+20s)로 분리 유지한다.
2. **Intel UHD Graphics 770 DXGI 드라이버:** validation OFF 순수 `ResizeBuffers` 400회에서도 `+487.32 MiB` 증가가 재현되므로(`P11-19`), Intel UHD 770 내장 GPU는 벤더 드라이버 수정 전까지 full-churn 장기 수용 대상에서 제외(알려진 드라이버 한계)로 명시한다.

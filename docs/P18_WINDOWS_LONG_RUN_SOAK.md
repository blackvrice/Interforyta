# P18-15 Windows D3D12 신규 제품 3종 장시간 Soak (60초 + 10초 유휴 정리) 실측

- **작업 ID:** `P18-15` (상위 `P18-08` Windows D3D12 신규 제품 3종 고정 표면 장시간 Soak 범위)
- **기준일:** 2026-12-02
- **계측 대상:** [ide/main.cpp](../examples/ide/main.cpp) · [designer/main.cpp](../examples/designer/main.cpp) · [game-hud/main.cpp](../examples/game-hud/main.cpp)
- **러너:** [run_p18_windows_soak.py](../tools/run_p18_windows_soak.py)
- **원시 증거:** [soak_manifest.json](../benchmarks/results/phase18/2026-12-02/win-d3d12-soak-01/soak_manifest.json) · [SUMMARY.md](../benchmarks/results/phase18/2026-12-02/win-d3d12-soak-01/SUMMARY.md)

## 1. 실행 조건

- **환경:** Windows 11 (`out/p15-18-sdk-win`, MSVC Release), 숨김 HWND + D3D12 물리 GPU SwapChain, 직렬 실행
- **워크로드:** 각 제품 앱 60초 반복 실행(워밍업 3프레임 후 기준선 채집) + 10초 `GetMessageW` 유휴 정리 구간:
  - **IDE (`gui_sdk_ide.exe --soak-sec 60`):** 활성 탭 삽입/백스페이스 교대 + 20프레임마다 워크스페이스 검색 + D3D12 Present
  - **Visual Designer (`gui_sdk_designer.exe ... --soak-sec 60`):** 자체 제작 시작 화면 최소 패치 드래그 이동 + Undo 교대 + D3D12 Present
  - **Game Runtime HUD (`gui_sdk_game_hud.exe --soak-sec 60`):** 3D 씬 카메라 회전 + 입력 소유권 전환 + HUD 합성 + D3D12 Present

## 2. 실측 결과 (3/3 PASS, 총 1,111 프레임)

| 제품 | PASS | 프레임 수 | Frame P50 (ms) | Frame P95 (ms) | Frame P99 (ms) | WS Start → End → Idle (MiB) | WS Drift (MiB) | GDI 핸들 | USER 핸들 | Idle Wakeups |
|---|---:|---:|---:|---:|---:|---|---:|---|---|---:|
| `ide` | PASS | 697 | 8.810 | 268.301 | 327.098 | 83.43 → 84.98 → 84.49 | **+1.062** | 4→4 | 5→6 | **1** |
| `designer` | PASS | 193 | 260.048 | 347.392 | 403.982 | 82.98 → 85.26 → 84.73 | **+1.758** | 4→4 | 5→6 | **1** |
| `game_hud` | PASS | 221 | 311.603 | 515.006 | 598.950 | 82.75 → 83.29 → 83.28 | **+0.531** | 4→4 | 5→6 | **1** |

- **메모리·핸들·유휴 정리 안정성:** 3종 앱 모두 60초 연속 편집/3D 렌더 후 10초 유휴 정리 구간에서 Working Set이 감소(`-0.01 ~ -0.53 MiB`)하며 전체 드리프트 `+0.531 ~ +1.758 MiB` 이내로 안정화되었다. GDI 핸들은 전 제품 `4→4`(누수 0), 10초 유휴 중 wakeup은 종료 타이머 `1`회만 발생했다. USER 핸들 `5→6`(+1)은 10초 유휴 종료 타이머 생성 후 `DestroyWindow` 이전 시점 계측치로 원자료 그대로 보존한다.
- **미측정 항목:** `gpu_timestamp_ms`, `vram_dedicated_bytes`는 미계측으로 `null` 기록.

## 3. 회귀 검증 및 한계

- **기존 D3D12 WARP 회귀:** `ctest --test-dir out/p15-18-sdk-win -R "sdk_(ide|designer|game_hud)"` **4/4 PASS**
- **상위 `P18-08` 잔여:** 원래 `P9-06` 300+20초 물리 GPU full-churn(반복 swapchain resize) 게이트와 `P11-09` 원인 수용 및 validation-on/off 쌍 300초 장시간 수용은 별도 미충족으로 남아 `P18-08`은 `planned` 상태를 유지한다.

# P15-20: Windows Native IDE 실시간 프로파일러(CPU/WorkingSet) 및 디버거/DAP 패널 연동

## 1. 목적 및 경계

- **작업 ID:** `P15-20` (원본 `P15-07` `Debugger/DAP adapter` 및 `P15-08` `CPU/GPU/Memory Profiler 통합`의 Windows Win32 + D3D12 IDE 패널 연동 범위)
- **범위:**
  - [examples/ide/main.cpp](../examples/ide/main.cpp) (`gui_sdk_ide.exe`)에 하단 5탭 완성(`Output` / `Search` / `Git` / `Profiler` / `Debugger`)과 실제 Windows 프로세스 메모리(`GetProcessMemoryInfo` Working Set)·CPU 프레임 시간 계측(`ProfilerSessionModel`) 및 에디터 중단점 도트(`F9`)·DAP 세션 제어(`F10`, `DebugSessionModel`)를 통합.
  - 원본 `P15-07`의 실제 설치 DAP 어댑터 프로세스(`lldb-dap`/`cppdbg`) 타깃 디버깅 E2E와 원본 `P15-08`의 Settings/IDE 실워크로드 ON/OFF 및 GPU 타임스탬프 쿼리 실측 기준은 그대로 보존(`planned` 유지).

## 2. 구현 요약

- **실시간 `Profiler` 패널 (`ProfilerSessionModel` + `steady_clock` + `GetProcessMemoryInfo`):**
  - `Start Capture` / `Stop Capture` 버튼으로 실제 `buildFrame()`·`render()` CPU 소요 시간(`us`)과 Windows 현재 프로세스 Working Set 메모리(`psapi`)를 프레임별로 수집한다.
  - `ProfilerProvenance`(백엔드·어댑터·워크로드 ID)와 CPU P50/P95, 미지원 GPU Pass `null (unsupported)`, Peak Process Working Set(MiB), Core PMR 바이트를 패널에 실시간 렌더링한다.
- **실시간 `Debugger` 패널 및 에디터 중단점 (`DebugSessionModel`):**
  - `F9` 또는 `Toggle BP (F9)` 버튼으로 현재 커서 줄에 중단점을 토글하고, 에디터 좌측 줄 번호 영역에 빨간 중단점 도트(`FillRect`)를 D3D12로 렌더링한다.
  - `Launch DAP` / `Step (F10)` / `Terminate` 버튼으로 `DebugSessionModel` 상태 머신(`launched_owned` 소유권), DAP `Content-Length` 아웃바운드 프레임 카운트 및 콜스택 프레임을 실시간 표시한다.

## 3. 검증 증거 (2026-12-01)

| 환경 | 명령 / 대상 | 결과 |
| --- | --- | --- |
| Windows MSVC 19.44 Release + D3D12 WARP (`out/p15-18-sdk-win`, validation-on) | `ctest --test-dir out/p15-18-sdk-win --output-on-failure -R "^(sdk_ide_mvp_warp\|sdk_designer_mvp_warp)$"` | **2/2 PASS** (`sdk_ide_mvp_warp` 5.75s, validation errors 0) |
| Windows MSVC 19.44 Release + 물리 D3D12 GPU (`out/p15-18-sdk-win`) | `out\p15-18-sdk-win\gui_sdk_ide.exe --verify` | **PASS** (`changed_pixels=67053`, `search_hits=1`, `git_mutations=2`, `diagnostics=1`, `dap_frames=6`, `prof_frames=2`; 실제 CPU/WorkingSet 프로파일링 보고서 + 미지원 GPU `nullopt` + 중단점/DAP 6프레임 + D3D12 렌더링 전체 통과) |

## 4. 한계 및 후속

- 본 작업은 Windows Win32 + D3D12 IDE 내부의 실시간 CPU/WorkingSet 프로파일러 패널 및 `DebugSessionModel` 중단점/DAP 제어 UI 통합에 한정된다.
- 실제 외부 DAP 어댑터 프로세스(`lldb-dap`/`cppdbg`) 파이프 연동, 실제 GPU 타임스탬프 쿼리 ON/OFF 오버헤드 실측 및 3 OS 수용은 원본 `P15-07`/`P15-08`/`P15-10`에서 이어서 수용한다.

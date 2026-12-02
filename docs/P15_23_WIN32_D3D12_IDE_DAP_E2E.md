# P15-23 Windows Native IDE 실제 DAP 어댑터(`lldb`) · 소형 실행 파일 디버깅 E2E 보고서

## 1. 작업 범위 및 `P15-07`과의 경계
- **`P15-23` (완료 — Windows Win32+D3D12 범위):** `P15-07`("Debugger/DAP adapter")의 Windows Native IDE 실제 DAP 어댑터(`tools/dap_adapter.py` + 실제 설치된 `lldb.exe`) 연동 및 소형 PDB 실행 파일 디버깅 E2E 검증을 독립 ID로 분리 완료했다.
- **`P15-07` (미진행 유지):** 다중 OS 공통 편집기/빌드 선행(`P15-03`/`P15-05`) 요건은 우회하지 않고 `planned` 상태로 보존한다.

## 2. 구현 내용
- [tools/dap_adapter.py](../tools/dap_adapter.py):
  - 표준 DAP (`Content-Length` stdio JSON-RPC) 어댑터 구현(`--backend auto|lldb|fake`).
  - `lldb` 백엔드: 실제 설치된 `lldb.exe` (`lldb 9.0.0`)를 제어해 MSVC `/Zi /DEBUG` PDB 포함 `.exe`에 중단점 설정(`breakpoint set`), 실행(`run`), 콜스택 조회(`bt`), 로컬 변수 평가(`frame variable`), 스텝 오버(`next`), 강제 종료(`kill`/`quit`)를 수행한다.
  - `fake` 백엔드: 외부 디버거 미설치 환경에서도 DAP 생명주기 및 `attached_external` vs `launched_owned` 소유권 분리를 결정적으로 검증한다.
- [examples/ide/main.cpp](../examples/ide/main.cpp) & [CMakeLists.txt](../CMakeLists.txt):
  - Win32 익명 파이프 + Core `encodeDapFrame` / `DapFrameDecoder` 기반 **`DapProcessBridge`** 통합.
  - 하단 `Debugger` 패널(`BottomPanelTab::debugger`)에 콜스택 + 워치 평가 결과(`Watch: counter = 41 (int)`) D3D12 렌더링 추가.
  - `gui_sdk_ide.exe --verify-dap` 및 CTest `sdk_ide_dap_e2e_warp` 등록:
    1. Fake DAP 어댑터로 `attached_external` 세션 `requestTerminate(sid, false)` → `disconnect` 발행(강제 kill 금지) 검증.
    2. 소형 C++ 타깃(`src/debug_target.cpp`) 실제 CMake Debug PDB 빌드 → 실제 `lldb.exe` DAP 어댑터 연동 → 7번 줄 중단점 검증(`bp_verified=true`) → 실제 중단점 정지 → `main()` 콜스택 조회 → `counter` 워치 평가(`41`) → `step_over` → `terminate` 클린 종료 및 D3D12 Debugger 패널 렌더링 검증.

## 3. 실제 검증 결과 (`gui_sdk_ide.exe --verify-dap`)

| 검증 항목 | 환경 / 조건 | 결과 | 핵심 수치 |
|---|---|---|---|
| `sdk_ide_dap_e2e_warp` (CTest) | Windows D3D12 WARP (`validation=true`) + Fake DAP + 실제 `lldb 9.0.0` | **PASS** | `11.73s`, `backend=lldb`, `bp_verified=true`, `watch_counter=41`, `step_over=true`, `terminated=true` |
| `gui_sdk_ide.exe --verify-dap` | Windows 물리 GPU (`NVIDIA GeForce GTX 1660 SUPER`) + Fake DAP + 실제 `lldb 9.0.0` | **PASS** | `backend=lldb`, `bp_verified=true`, `watch_counter=41`, `step_over=true`, `terminated=true` |
| `py tools/audit_public_api.py --check` | 공개 Core API 경계 감사 | **PASS** | `41 headers, 428 symbols, violations=0` |

# P15-21 Windows Native IDE 실제 GXML LSP(`tools/gxml_lsp.py`) & `clangd` C++ LSP 연동 보고서

## 1. 작업 범위 및 `P15-03`과의 경계
- **`P15-21` (완료 — Windows Win32+D3D12 범위):** `P15-03`("IDE Code Editor — C++/GXML/GCSS editor, completion/diagnostics and source navigation")의 Windows Native IDE 실전 언어 서비스 연동 범위를 독립 ID로 분리 완료했다.
- **`P15-03` (미진행 유지):** 3 OS 공통 워크스페이스/편집기(`P15-02`/`P13-08`/`P14-08`) 선행 및 다중 OS 수용 요건은 우회하지 않고 `planned` 상태로 보존한다.

## 2. 구현 내용 ([examples/ide/main.cpp](../examples/ide/main.cpp))
- **`LspProcessBridge` (Win32 익명 파이프 기반 실제 외부 LSP 프로세스 통신기):**
  - `GraphicsUI::Core` `LspClientSession`과 직접 결합하여 `CreateProcessA`(숨김 콘솔, `CREATE_NO_WINDOW`) + `PeekNamedPipe` / `ReadFile` 타임아웃 보호 루프로 외부 LSP 서버와 실시간 JSON-RPC (`Content-Length`) 통신을 수행한다.
  - 종료 시 `shutdown` → `exit` → `stdin` 닫기 → 프로세스 정상 종료 대기 → `stdout` 닫기 순서로 클린 셧다운을 보장한다.
  - `findGxmlLspScript()` (`tools/gxml_lsp.py`) 및 `findClangdExecutable()` (PATH / CLion LLVM / `C:\Program Files\LLVM`) 자동 탐색 지원.
- **`NativeIdeApp` 실제 LSP 통합:**
  - `runRealGxmlLspCheck()`: 실제 `py tools/gxml_lsp.py` 프로세스 기동 → `initialize` → `openDocument("ui/view.gxml")` → `requestCompletion` + `requestHover` → 의도적 오류 문서 `changeDocument` → `VersionedDiagnostics` 수신 검증.
  - `runRealCppClangdCheck()`: 실제 `clangd.exe --log=error --background-index=false` 프로세스 기동 → `openDocument("src/main.cpp")` → `helperValue` 심볼 `requestDefinition` → 크로스 파일 `src/helper.hpp` 정의 위치 수신 → `lspPositionToUtf8Byte`로 로컬 바이트 오프셋 변환 및 실제 IDE 탭(`src/helper.hpp`)·커서 이동 검증.
  - 하단 `LSP` 탭 (`BottomPanelTab::lsp`) 추가: 연결된 서버 요약, 자동완성 수, 호버 내용, 크로스 파일 정의 링크, 진단 위치/메시지를 D3D12로 실시간 렌더링.

## 3. 실제 검증 결과 (`gui_sdk_ide.exe`)

| 검증 항목 | 환경 / 조건 | 결과 | 핵심 수치 |
|---|---|---|---|
| `sdk_ide_mvp_warp` (CTest) | Windows D3D12 WARP (`validation=true`) + 실제 `tools/gxml_lsp.py` + 실제 `clangd` | **PASS** | `changed_pixels=220,482`, `lsp_completions=1`, `lsp_defs=1`, `lsp_diags=1`, `search_hits=1`, `git_mutations=2`, `diagnostics=1`, `dap_frames=6`, `prof_frames=2` |
| `gui_sdk_ide.exe --verify` | Windows 물리 GPU (`NVIDIA GeForce GTX 1660 SUPER`) + 실제 `tools/gxml_lsp.py` + 실제 `clangd` | **PASS** | `changed_pixels=220,359`, `lsp_completions=1`, `lsp_defs=1`, `lsp_diags=1` (stderr 오류 0) |
| `py tools/audit_public_api.py --check` | 공개 Core API 경계 감사 | **PASS** | `41 headers, 428 symbols, violations=0` |

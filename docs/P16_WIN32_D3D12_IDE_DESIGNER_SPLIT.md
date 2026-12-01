# P16-13: Windows Native IDE 내장 Visual Designer Split Preview 및 양방향 GXML 연동

## 1. 목적 및 경계

- **작업 ID:** `P16-13` (원본 `P16-08` `Designer 상태 저장/복구·IDE 연동`의 Windows Win32 + D3D12 실제 IDE 내장 연동 범위)
- **범위:**
  - [examples/ide/main.cpp](../examples/ide/main.cpp) (`gui_sdk_ide.exe`) 내부에 IDE 비의존 `DesignerEngine`을 내장 연동하여, 열린 `.gxml` 탭을 우측 Live Designer Split Canvas로 실시간 프리뷰하고 위젯 선택·`+ Button` 삽입 결과를 IDE 문서 탭 버퍼(`IdeWorkspaceShell`)와 실제 디스크 파일에 양방향 동기화.
  - 원본 `P16-08`의 선택/줌/패널 상태 디스크 영속화, 공개 소비자 패키지 검증 및 3 OS 수용 기준은 그대로 보존(`planned` 유지).

## 2. 구현 요약

- **툴바 `Designer Split` 토글 및 중앙 분할 렌더링 (`setDesignerSplit`):**
  - `Designer Split` 활성화 시 중앙 에디터 우측 44% 영역에 `EMBEDDED DESIGNER` 캔버스를 D3D12로 실시간 렌더링한다.
- **IDE ↔ Designer 양방향 GXML 동기화 (`syncDesignerFromActiveTab`, `insertDesignerButtonInIde`):**
  - 활성 `.gxml` 탭의 내용을 `DesignerEngine::loadDocument`로 동기화하고, 내장 캔버스에서 위젯 클릭 선택 및 `+ Button` 클릭 삽입 시 `DesignerEngine::applyPatches`로 최소 패치를 적용한 뒤 `IdeWorkspaceShell::editDocument`로 IDE 문서 탭에 즉시 반영(dirty `*` 표시 및 `Ctrl+S` 디스크 저장 연동)한다.

## 3. 검증 증거 (2026-12-01)

| 환경 | 명령 / 대상 | 결과 |
| --- | --- | --- |
| Windows MSVC 19.44 Release + D3D12 WARP (`out/p15-18-sdk-win`, validation-on) | `ctest --test-dir out/p15-18-sdk-win --output-on-failure -R "^(sdk_ide_mvp_warp\|sdk_designer_mvp_warp)$"` | **2/2 PASS** (`sdk_ide_mvp_warp` 5.05s, validation errors 0) |
| Windows MSVC 19.44 Release + 물리 D3D12 GPU (`out/p15-18-sdk-win`) | `out\p15-18-sdk-win\gui_sdk_ide.exe --verify` | **PASS** (`changed_pixels=219955`, `search_hits=1`, `git_mutations=2`, `diagnostics=1`, `dap_frames=6`, `prof_frames=2`; IDE 내 `ui/view.gxml` 탭 → Embedded Designer Split → 위젯 삽입 → IDE 문서 동기화 & 디스크 저장 → D3D12 렌더링 전체 통과) |

## 4. 한계 및 후속

- 본 작업은 Windows Win32 + D3D12 `gui_sdk_ide.exe` 내부의 `.gxml` Split Preview 및 양방향 삽입/저장 연동에 한정된다.
- Designer 선택/줌/패널 상태 영속화, 독립 공개 패키지 소비자 및 3 OS 수용은 원본 `P16-08`/`P16-09`에서 이어서 수용한다.

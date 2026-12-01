# P15-19: Windows Native IDE 커서/스크롤 편집·전체 프로젝트 검색·실제 로컬 Git Stage/Commit UI 연동

## 1. 목적 및 경계

- **작업 ID:** `P15-19` (원본 `P15-03`/`P15-04`/`P15-06`의 Windows Win32 + D3D12 실제 실행·로컬 Git 워크플로 연동 범위)
- **범위:**
  - [examples/ide/main.cpp](../examples/ide/main.cpp) (`gui_sdk_ide.exe`)를 확장해 탭별 커서·줄 중간 편집·마우스 휠 스크롤·하단 3탭(`Output` / `Search` / `Git`)을 실제 D3D12 UI 및 실제 로컬 `git` CLI에 통합.
  - 원본 `P15-03`/`P15-04`/`P15-06`의 3 OS(Linux/macOS) 수용, 외부 LSP/clangd 인라인 완성 UI, 비동기 취소 및 터미널 PTY 수용 기준은 그대로 보존(`planned` 유지).

## 2. 구현 요약

- **커서·줄 중간 편집·마우스 휠 스크롤 (`EditorViewState`):**
  - 열린 탭별로 `cursor_byte`와 `scroll_line`을 관리하고, 활성 줄 배경 하이라이트와 세로 커서 바(`FillRect`)를 D3D12로 렌더링한다.
  - `Left`/`Right`/`Up`/`Down` UTF-8 경계 커서 이동, 에디터 행 클릭 점프, `WM_MOUSEWHEEL` 스크롤, 현재 커서 위치의 문자 삽입·Backspace·Enter를 지원한다.
- **전체 프로젝트 검색 탭 (`WorkspaceIndex` 실제 연동):**
  - `Ctrl+F` 또는 `Search` 탭 클릭으로 검색어를 입력하면 `WorkspaceIndex::search()` 결과를 실시간 표시하고, 검색 결과 행 클릭 시 해당 파일을 탭으로 열어 일치 줄로 커서·스크롤을 이동한다.
- **실제 로컬 Git 명시적 Stage/Unstage/Commit (`GitWorkspaceModel` + `git` CLI):**
  - `Git` 탭에서 `git status --porcelain=v1` 항목과 각 파일의 `Stage`/`Unstage` 버튼 및 `Commit Staged` 버튼을 제공한다.
  - 버튼 클릭 시 `GitWorkspaceModel::proposeStage` / `proposeUnstage` / `proposeCommit`으로 프로포절을 생성한 뒤 실제 `git add -- <path>` / `git reset HEAD -- <path>` / `git commit -m <msg>`를 실행하고 `confirmAction` 및 `refreshGitStatus`로 확정한다(읽기 시 암묵적 변경 0).

## 3. 검증 증거 (2026-12-01)

| 환경 | 명령 / 대상 | 결과 |
| --- | --- | --- |
| Windows MSVC 19.44 Release + D3D12 WARP (`out/p15-18-sdk-win`, validation-on) | `ctest --test-dir out/p15-18-sdk-win --output-on-failure -R "^(sdk_ide_mvp_warp\|sdk_designer_mvp_warp)$"` | **2/2 PASS** (`sdk_ide_mvp_warp` 4.74s, validation errors 0) |
| Windows MSVC 19.44 Release + 물리 D3D12 GPU (`out/p15-18-sdk-win`) | `out\p15-18-sdk-win\gui_sdk_ide.exe --verify` | **PASS** (`changed_pixels=57203`, `search_hits=1`, `git_mutations=2`, `diagnostics=1`; 임시 `git init` 저장소 대상 검색→줄 점프→중간 삽입→저장→실제 `git add`→실제 `git commit`→빌드/진단→D3D12 렌더링 전체 통과) |

## 4. 한계 및 후속

- 본 작업은 Windows Win32 + D3D12 IDE의 커서·스크롤·전체 검색·명시적 로컬 Git Stage/Commit 연동에 한정된다.
- 다중 선택/드래그 선택, IMM32 인라인 조합 UI, 외부 `clangd`/GXML LSP 인라인 자동완성, 실제 DAP 디버거/프로파일러 패널 및 3 OS 수용은 원본 `P15-03`~`P15-10`에서 이어서 수용한다.

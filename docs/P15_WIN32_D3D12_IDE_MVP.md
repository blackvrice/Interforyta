# P15-18: Windows Native IDE MVP (Win32 + D3D12 SdkRenderer + 실제 디스크/프로세스/Git 연동)

## 1. 목적 및 경계

- **작업 ID:** `P15-18` (원본 `P15-01`~`P15-06`의 Windows Win32 + D3D12 실제 실행·연동 범위 선행 구현)
- **범위:**
  - [examples/ide/main.cpp](../examples/ide/main.cpp)에 실제 실행 가능한 Windows Native IDE MVP 실행 파일 `gui_sdk_ide.exe`를 구현하고, `GUI_BUILD_SDK_ADAPTER=ON` + `GUI_BUILD_CORE_EXAMPLES=ON` 조건에서 `GraphicsUI::SdkRenderer`(D3D12 + DirectWrite)와 연결.
  - 그동안 구현된 `GraphicsUI::Core` 모델들(`IdeWorkspaceShell`, `TextDocument`, `SyntaxHighlighter`, `WorkspaceIndex`, `BuildPipelineModel`, `GitWorkspaceModel`)을 실제 Win32 창, D3D12 스왑체인/오프스크린 렌더러, 실제 디스크 파일 I/O 및 실제 Windows 자식 프로세스(`CreateProcessA`)에 통합.
  - 원본 `P15-01`~`P15-06`의 3 OS(Linux/macOS) 수용 및 고급 UI/디버거/프로파일러 통합 기준은 그대로 보존(`planned` 유지).

## 2. 구현 요약

- **실제 Win32 창 + D3D12 (`GraphicsUI::SdkRenderer`) + DirectWrite 렌더링:**
  - `gui_sdk_ide.exe [project_dir]`로 실행 시 1280×720 Win32 창(`WS_OVERLAPPEDWINDOW`)을 열고 D3D12 스왑체인(`attachSurface`/`resizeSurface`/`presentSurface`)과 DirectWrite(`Segoe UI`, `Consolas`)로 4패널 IDE(Toolbar · Explorer · 문서 탭/구문 강조 코드 에디터 · Output/Build · Status Bar)를 실시간 렌더링한다.
  - 마우스 클릭(탐색기 파일 열기, 탭 전환, `Save`/`Build`/`Git Refresh` 버튼) 및 키보드 입력(`WM_CHAR`, `Backspace`, `Enter`, `Ctrl+S` 실제 디스크 저장, `F7` 실제 빌드 실행, `F5` Git 상태 새로고침)을 처리한다.
- **실제 OS 자원 연동:**
  - **디스크 프로젝트/파일:** `std::filesystem`으로 프로젝트 디렉터리를 스캔(`out/`, `build/`, `.git/`, `.deps/`, `node_modules/` 제외)해 `IdeWorkspaceShell`과 `WorkspaceIndex`에 로드하고, 편집 후 `saveDocument`로 실제 디스크 파일에 기록한다.
  - **실제 빌드 프로세스:** 프로젝트 열기 시 자동 실행하지 않으며(`runCount() == 0`), 사용자가 명시적으로 `Build`/`F7`을 호출할 때만 `CreateProcessA`(숨김 콘솔 파이프)로 빌드 명령을 실행해 `BuildPipelineModel::appendOutput`으로 출력과 구조화 진단을 수집한다.
  - **읽기 전용 Git 상태:** `git rev-parse --abbrev-ref HEAD`와 `git status --porcelain=v1`을 읽기 전용으로 실행해 `GitWorkspaceModel`에 반영한다(암묵적 변경 `mutationCount() == 0`).

## 3. 검증 증거 (2026-12-01)

| 환경 | 명령 / 대상 | 결과 |
| --- | --- | --- |
| Windows MSVC 19.44 Release + D3D12 WARP (`out/p15-18-sdk-win`, validation-on) | `ctest --test-dir out/p15-18-sdk-win --output-on-failure -R "^sdk_ide_mvp_warp$"` | **1/1 PASS** (1.08s, validation errors 0, 임시 프로젝트 디스크 저장 + 실제 프로세스 빌드/경고 진단 1건 + D3D12 1280×720 오프스크린 렌더링) |
| Windows MSVC 19.44 Release + 물리 D3D12 GPU (`out/p15-18-sdk-win`) | `out\p15-18-sdk-win\gui_sdk_ide.exe --verify` | **PASS** (`changed_pixels=19991`, `diagnostics=1`, 편집·빌드 전후 실제 D3D12 픽셀 변화 검증) |
| Windows Core-only 기본 OFF 회귀 (`out/p13-02-win`) | `ctest --test-dir out/p13-02-win --output-on-failure -R "^core_ide_workspace_contracts$"` | **PASS** (기본 OFF 구성 무영향) |

## 4. 직접 실행 방법

```powershell
# 현재 GraphicsUI 저장소를 실제 Native IDE 창으로 열기 (D3D12 하드웨어 GPU)
.\out\p15-18-sdk-win\gui_sdk_ide.exe D:\source\GraphicsUI

# 소프트웨어 WARP D3D12로 실행
.\out\p15-18-sdk-win\gui_sdk_ide.exe --warp D:\source\GraphicsUI
```

## 5. 한계 및 후속

- 본 작업은 Windows Win32 + D3D12 MVP 연동(단일 창, 4패널, 실제 디스크 저장·단발 빌드 프로세스·읽기 전용 Git 상태)에 한정된다.
- 비동기 스트리밍 빌드 취소, 다중 줄 커서/스크롤/IME 인라인 편집 UI, Git Stage/Commit UI, 실제 DAP 디버거/프로파일러 패널 및 Linux/macOS 네이티브 지원은 원본 `P15-01`~`P15-10`에서 이어서 수용한다.

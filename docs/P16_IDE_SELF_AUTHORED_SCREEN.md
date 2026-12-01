# P16-14: IDE 자체 시작/설정 화면 GXML 0.2/GCSS 제작·AOT IR 컴파일·D3D12 Designer 검증

## 1. 목적 및 경계

- **작업 ID:** `P16-14` (원본 `P16-09` `IDE 자체 화면 Designer 제작`의 Windows Win32 + D3D12 + AOT IR 실제 제작·검증 범위)
- **범위:**
  - GraphicsUI Native IDE 자체의 시작/설정 화면을 표준 GXML 0.2/GCSS/Model JSON ([examples/ide/screens/start_screen.gxml](../examples/ide/screens/start_screen.gxml), [start_screen.gcss](../examples/ide/screens/start_screen.gcss), [start_screen.model.json](../examples/ide/screens/start_screen.model.json))으로 선언적 제작.
  - `tools/gxmlc.py` 스키마 검증(`--validate`)과 AOT IR(`.guir`)·소스맵 컴파일(`--compile-ir --source-map`)을 검증.
  - `gui_sdk_designer.exe --verify-file`에 GXML 0.2 태그 및 `background-color` 렌더링을 지원해 실제 저장소의 IDE 시작 화면을 D3D12 WARP(validation-on) 및 물리 GPU에서 렌더링·메모리 상 최소 패치(주석 보존)·Undo/Redo·픽셀 변화까지 검증.
  - 원본 `P16-09`의 생산성 정량 측정, Hot Reload 런타임 교체 및 3 OS 수용 기준은 그대로 보존(`planned` 유지).

## 2. 구현 요약

- **자체 제작 IDE 시작/설정 화면 (`examples/ide/screens/`):**
  - `start_screen.gxml`: 16개 노드, 4개 리소스(`ide-surface`, `ide-accent`, `ide-ink`, `ide-font`), 헤더·빠른 실행 3버튼(`open-project`, `new-project`, `open-designer`)·최근 워크스페이스 입력(`TwoWay` 바인딩) 구성.
  - `start_screen.gcss`: `:root` 리소스 토큰 연동 및 컨트롤별 폭/높이/`background-color` 선언.
  - `start_screen.model.json`: `format: 1` 필드(`workspace_status`, `recent_project_path`) 및 커맨드 4종 선언.
- **Visual Designer GXML 0.2 & `--verify-file` 검증 경로:**
  - `examples/designer/main.cpp`가 `background-color` 및 GXML 0.2 컨테이너/리소스 태그(`Window`/`Panel`/`StackPanel`/`Grid`/`Resource` 등)를 처리하고, `--verify-file` 모드에서 원본 파일을 수정하지 않고 메모리 상 최소 패치·주석 보존·D3D12 픽셀 변화·Undo/Redo를 검증한다.

## 3. 검증 증거 (2026-12-01)

| 환경 | 명령 / 대상 | 결과 |
| --- | --- | --- |
| GXML 0.2 스키마 검증 (`tools/gxmlc.py`) | `py tools/gxmlc.py --validate --markup examples/ide/screens/start_screen.gxml --model examples/ide/screens/start_screen.model.json` | **PASS** (`nodes: 16`, `resources: 4`) |
| AOT IR + 소스맵 컴파일 (`tools/gxmlc.py`) | `py tools/gxmlc.py --compile-ir ... --output out/p16-14-aot/start_screen.guir --source-map out/p16-14-aot/start_screen.sourcemap.json` | **PASS** (`start_screen.guir` 1,342 B, `start_screen.sourcemap.json` 3,258 B) |
| Windows MSVC 19.44 Release + D3D12 WARP (`out/p15-18-sdk-win`, validation-on) | `ctest --test-dir out/p15-18-sdk-win --output-on-failure -R "^(sdk_ide_mvp_warp\|sdk_designer_mvp_warp\|sdk_designer_ide_start_screen_warp)$"` | **3/3 PASS** (`sdk_designer_ide_start_screen_warp` 0.52s, validation errors 0) |
| Windows MSVC 19.44 Release + 물리 D3D12 GPU (`out/p15-18-sdk-win`) | `out\p15-18-sdk-win\gui_sdk_designer.exe --verify-file examples\ide\screens\start_screen.gxml examples\ide\screens\start_screen.gcss` | **PASS** (`nodes=16`, `changed_pixels=19553`) |

## 4. 한계 및 후속 (`P16-09`)

- 본 작업은 IDE 자체 시작/설정 화면의 GXML 0.2/GCSS 제작, AOT IR 컴파일 및 Windows D3D12 Designer 렌더링/편집 검증에 한정된다.
- 런타임 Hot Reload 교체, 생산성 비교 계측 및 3 OS 수용은 원본 `P16-09`의 잔여 수용 기준으로 유지된다.

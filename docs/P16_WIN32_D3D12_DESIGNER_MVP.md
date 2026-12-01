# P16-11: Windows Native Visual Designer MVP (Win32 + D3D12 SdkRenderer + DesignerEngine 실시간 프리뷰/소스 분할)

## 1. 목적 및 경계

- **작업 ID:** `P16-11` (원본 `P16-02` `Native Designer Canvas MVP` 및 `P16-06` `Design/Source Split View`의 Windows Win32 + D3D12 실제 실행·연동 범위 선행 구현)
- **범위:**
  - [examples/designer/main.cpp](../examples/designer/main.cpp)에 실제 실행 가능한 Windows Native Visual Designer MVP 실행 파일 `gui_sdk_designer.exe`를 구현하고 `GraphicsUI::SdkRenderer`(D3D12 + DirectWrite) 및 IDE 비의존 `DesignerEngine`과 연결.
  - 원본 `P16-02`/`P16-06`의 3 OS 수용, 전체 드래그·리사이즈 기즈모 및 IDE 통합 수용 기준은 그대로 보존(`planned` 유지).

## 2. 구현 요약

- **실제 Win32 창 + D3D12 + DirectWrite 4패널 Visual Designer:**
  - **좌측 Component Tree:** `DesignerEngine::nodes()`의 부모-자식 계층을 실시간 렌더링하고 클릭으로 노드를 선택한다.
  - **상단 Toolbox & History Toolbar:** `+ Button`, `+ Label`, `Undo`, `Redo`, `Save` 버튼을 제공하며 클릭 시 `DesignerEngine::applyPatches`/`undo`/`redo` 및 실제 디스크 `.gxml`/`.gcss` 저장을 수행한다.
  - **중앙 Live Preview Canvas:** 현재 GXML 노드와 GCSS `#id { background: ... }` 규칙을 D3D12로 실시간 렌더링하고, 선택된 위젯에 파란색 선택 프레임 + 4개 코너 핸들을 표시하며 캔버스 위젯 클릭 선택을 지원한다.
  - **우측 Property & GCSS Inspector:** 선택 노드의 `text` 속성을 키보드 입력(`WM_CHAR`/`Backspace`)으로 실시간 패치하고, 4종 GCSS 색상 토큰 스와치 클릭으로 `setStyleProperty` 최소 패치를 적용한다.
  - **하단 Live GXML / GCSS Split View:** `SyntaxHighlighter` 구문 강조로 주석·들여쓰기가 보존된 실제 GXML/GCSS 소스를 실시간 표시한다.

## 3. 검증 증거 (2026-12-01)

| 환경 | 명령 / 대상 | 결과 |
| --- | --- | --- |
| Windows MSVC 19.44 Release + D3D12 WARP (`out/p15-18-sdk-win`, validation-on) | `ctest --test-dir out/p15-18-sdk-win --output-on-failure -R "^(sdk_ide_mvp_warp\|sdk_designer_mvp_warp)$"` | **2/2 PASS** (`sdk_designer_mvp_warp` 2.90s, validation errors 0, 주석 보존 최소 패치 디스크 저장 + Undo/Redo + 1280×720 D3D12 렌더링) |
| Windows MSVC 19.44 Release + 물리 D3D12 GPU (`out/p15-18-sdk-win`) | `out\p15-18-sdk-win\gui_sdk_designer.exe --verify` | **PASS** (`changed_pixels=25087`, `nodes=4`, 편집·색상 변경·위젯 추가 전후 실제 D3D12 픽셀 변화 검증) |

## 4. 직접 실행 방법

```powershell
# 기본 샘플 화면으로 실제 D3D12 Visual Designer 창 열기
.\out\p15-18-sdk-win\gui_sdk_designer.exe

# 실제 디스크 .gxml / .gcss 파일 열기 및 편집·저장(Ctrl+S)
.\out\p15-18-sdk-win\gui_sdk_designer.exe path\to\screen.gxml path\to\screen.gcss
```

## 5. 한계 및 후속

- 본 작업은 Windows Win32 + D3D12 MVP(트리/캔버스 선택, Toolbox 추가, 텍스트/색상 토큰 양방향 최소 패치, Undo/Redo, 디스크 저장, 실시간 소스 분할 뷰)에 한정된다.
- 드래그·리사이즈·스냅 가이드, 다중 선택 정렬, 반응형 해상도/DPI 매트릭스 프리뷰 및 3 OS 수용은 원본 `P16-02`~`P16-09`에서 이어서 수용한다.

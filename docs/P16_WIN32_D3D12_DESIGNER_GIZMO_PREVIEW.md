# P16-12: Windows Native Visual Designer 드래그 이동/리사이즈 기즈모·8px 그리드 스냅·반응형 프리뷰 연동

## 1. 목적 및 경계

- **작업 ID:** `P16-12` (원본 `P16-03` `배치 DnD/move/resize/multi-select` 및 `P16-07` `해상도/DPI/theme/runtime Preview`의 Windows Win32 + D3D12 실제 실행·연동 범위)
- **범위:**
  - [examples/designer/main.cpp](../examples/designer/main.cpp) (`gui_sdk_designer.exe`)에 마우스 드래그 이동, 우하단 핸들 리사이즈 기즈모, 8px 그리드 스냅 + 16px 캔버스 그리드·드래그 정렬 가이드, 반응형 해상도 프리셋(`Desktop` / `Tablet 520px` / `Mobile 340px`) 및 GCSS 기하 속성(`left`/`top`/`width`/`height`) 양방향 최소 패치를 통합.
  - 원본 `P16-03`/`P16-07`의 다중 선택 정렬, 레이아웃 vs 절대 배치 전환 UI, 격리 프로세스 런타임 프리뷰 및 3 OS 수용 기준은 그대로 보존(`planned` 유지).

## 2. 구현 요약

- **GCSS 기하 속성 양방향 패치 및 8px 그리드 스냅 (`commitDragMove`, `commitResize`):**
  - `#id` 블록의 `left`/`top`/`width`/`height` (`px`)를 파싱해 Live Preview Canvas에 배치하고 Inspector에 `Bounds: (x, y) WxH`를 실시간 표시한다.
  - 위젯 본체 드래그(`WM_LBUTTONDOWN` → `WM_MOUSEMOVE` → `WM_LBUTTONUP`) 시 스냅 가이드 라인을 실시간 렌더링하고, 드롭 시 8px 스냅된 `left`/`top`을 `DesignerEngine::setStyleProperty`로 최소 패치한다.
  - 선택 위젯의 우하단 핸들(`resize_br`) 드래그 시 최소 크기(`64×24`) 클램프와 8px 그리드 스냅을 적용해 `width`/`height`를 GCSS 최소 패치로 반영한다.
- **반응형 해상도 프리뷰 프리셋 (`PreviewPreset`):**
  - 툴바의 `Desktop` / `Tablet` (520px) / `Mobile` (340px) 및 `Snap: 8px` 토글 버튼으로 아트보드 폭과 그리드 스냅을 즉시 전환한다.

## 3. 검증 증거 (2026-12-01)

| 환경 | 명령 / 대상 | 결과 |
| --- | --- | --- |
| Windows MSVC 19.44 Release + D3D12 WARP (`out/p15-18-sdk-win`, validation-on) | `ctest --test-dir out/p15-18-sdk-win --output-on-failure -R "^(sdk_ide_mvp_warp\|sdk_designer_mvp_warp)$"` | **2/2 PASS** (`sdk_designer_mvp_warp` 1.00s, validation errors 0) |
| Windows MSVC 19.44 Release + 물리 D3D12 GPU (`out/p15-18-sdk-win`) | `out\p15-18-sdk-win\gui_sdk_designer.exe --verify` | **PASS** (`changed_pixels=215210`, `nodes=4`; 8px 스냅 이동 `left: 48px; top: 96px;` + 리사이즈 `width: 304px; height: 56px;` + `Mobile` 프리뷰 + 주석 보존 디스크 저장 + Undo/Redo + D3D12 렌더링 통과) |

## 4. 한계 및 후속

- 본 작업은 Windows Win32 + D3D12 Designer의 단일 노드 드래그 이동/우하단 리사이즈·8px 그리드 스냅·3종 반응형 아트보드 프리뷰에 한정된다.
- 다중 선택 정렬, 8방향 리사이즈 핸들, DPI/테마 매트릭스 및 격리 런타임 프리뷰, 3 OS 수용은 원본 `P16-03`~`P16-09`에서 이어서 수용한다.

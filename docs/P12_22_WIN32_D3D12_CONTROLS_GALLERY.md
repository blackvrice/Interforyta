# P12-22 Windows Win32 + D3D12 확장 컨트롤 갤러리 통합 보고서

## 1. 작업 범위 및 `P12-01`~`P12-11`과의 경계
- **`P12-22` (완료 — Windows Win32+D3D12 범위):** 기존 P12 Core 계층(`P12-12`~`P12-21`)으로 구현된 **10종 확장 컨트롤 전부**를 실제 Windows Win32 + D3D12 `GraphicsUI::SdkRenderer` 통합 갤러리 앱([examples/controls-gallery/main.cpp](../examples/controls-gallery/main.cpp), `gui_sdk_controls_gallery.exe`)에 통합하고 WARP 및 물리 GPU(GTX 1660 SUPER)에서 렌더링·입력·시맨틱·픽셀 검증을 완료했다.
- **`P12-01`~`P12-11` (미진행 유지):** 3 OS 공통 `ApplicationHost`(`P11-11`), Linux/macOS 네이티브 수용, 실제 OS AT(스크린 리더) 등 다중 OS 선행 요건은 우회하지 않고 `planned` 상태로 보존한다.

## 2. 통합된 10종 P12 Core 컨트롤 및 검증 시퀀스
1. **MenuBar / Overlay (`OverlayManager`):** MenuBar 드롭다운 열기 → 최상위 오버레이 렌더링 픽셀 변화 → `Esc` 닫기 및 포커스 복원.
2. **CommandBars (`CommandRegistry`, `ToolbarModel`, `RibbonModel`, `StatusBarModel`):** 활성 커맨드 실행·비활성 커맨드 거부·리본 탭 전환·상태바 텍스트 갱신 및 픽셀 변화.
3. **Splitter & TabControl (`SplitterModel`, `TabControlModel`):** 3패널 스플리터 드래그 리사이즈 + `Ctrl+Tab` 탭 전환(`NodeGraph` ↔ `VirtualCanvas`).
4. **VirtualCanvas 100k 행 & MultiSelection (`VirtualCanvasModel`, `MultiSelectionModel`):** 100,000행 스크롤(`virtual_rows_realized=27`, 유계 실체화 검증) + 다중 범위 선택(`12`개) 및 픽셀 변화.
5. **Drag & Drop (`DragDropManager`):** `ComponentTree` 세대 검증 기반 드래그 시작 + `Ctrl` copy 협상 + 프리뷰 배지/타깃 강조 렌더링 및 커밋.
6. **PropertyGrid (`PropertyGridModel`):** 범위 초과 속성 쓰기 원자 롤백(`revision` 불변) + 정상 편집 + Undo 및 픽셀 변화.
7. **NodeGraph (`NodeGraphModel`):** 노드/엣지 뷰포트 컬링 + `zoomAt` + 선택 노드 이동 및 픽셀 변화.
8. **Tooltip & Modal Dialog (`TooltipController`, `DialogManager`):** 툴팁 `non-interactive` 불변식 및 지연 표시(`500ms`) + 모달 다이얼로그 배경 입력 차단·최상위 오버레이 렌더링 → `Esc` 닫기 및 포커스 복원.
9. **SemanticTree (`SemanticTree`):** 10종 컨트롤 전체 시맨틱 노드 등록, 모달 포커스 트랩(`navigateFocus`), 액션 수행(`performAction`), 결정적 시맨틱 스냅샷 검증.
10. **종료 정리:** `detachSurface()` + `resetGlyphAtlas()` 후 `active_surfaces=0`, `pending_frames=0`, `native_resources=0`.

## 3. 실제 검증 결과 (`validation=true`)

| 검증 항목 | 환경 / 조건 | 결과 | 핵심 수치 |
|---|---|---|---|
| `sdk_controls_gallery_warp` (CTest) | Windows D3D12 WARP (`Microsoft Basic Render Driver`), `validation=true` | **PASS** | `controls=10`, `virtual_rows_realized=27`, `total_changed_pixels=1,092,269`, `semantic_nodes=9`, `native_resources=0` |
| `gui_sdk_controls_gallery.exe --verify --hardware --validation` | Windows 물리 GPU (`NVIDIA GeForce GTX 1660 SUPER`), `validation=true` | **PASS** | `controls=10`, `virtual_rows_realized=27`, `total_changed_pixels=1,092,269`, `semantic_nodes=9`, `native_resources=0` |
| `py tools/audit_public_api.py --check` | 공개 Core API 경계 감사 | **PASS** | `41 headers, 428 symbols, violations=0` |

# GraphicsUI 범용 GUI 프레임워크 지원 매트릭스

- **기준일:** `2026-12-07`
- **기준 버전:** `GraphicsUI 1.0.0` (`GraphicsSDK 0.5.0` verified pin, Sandbox 의존성 **0**)
- **상태 구분 원칙:**
  - `Not Started`: 미착수
  - `Planned`: 로드맵(`P11~P26`) 등록 및 범위 확정
  - `In Progress`: 현재 구현 진행 중
  - `Partial`: 일부 플랫폼 또는 일부 기능만 구현·검증
  - `Implemented`: 소스 구현 완료 (실기/통합 검증 대기)
  - `Tested`: 단위·자동화·WARP/헤드리스 테스트 통과
  - `Verified`: 실제 물리 GPU·네이티브 플랫폼 환경까지 검증 완료
  - `Unsupported`: 해당 플랫폼/범위에서 의도적으로 미지원 (명시적 오류 또는 Fallback 제공)

---

## 1. Platform Support Matrix

| 플랫폼 | 렌더링 백엔드 | 윈도잉·입력 | 텍스트·IME | 접근성 | 현재 상태 | 로드맵 ID |
| --- | --- | --- | --- | --- | --- | --- |
| **Windows x64** | DirectX 12 (`GraphicsSDK 0.5.0`) | Win32 (`ApplicationHost`, Multi-Window, DPI) | DirectWrite + IMM32 + COLR/CPAL | Windows UI Automation | **Verified** (5종 앱 GTX 1660 SUPER 실기 + 포터블 번들 9/9) | `P19-15`, `P19-16` |
| **Linux x64** | Vulkan (`GraphicsSDK`, SPIR-V 11종) | X11/XCB + XIM callback (Wayland 예정) | PangoFT2 grayscale + XIM | AT-SPI (예정) | **Partial** (lavapipe/Xvfb 검증, 물리 GPU/Wayland 이연) | `P11-05`, `P11-14~18`, `v1.1.0` |
| **macOS** | Metal (`GraphicsSDK`) | AppKit | CoreText + NSTextInputClient | NSAccessibility | **Planned** (`v1.2.0` 예정, Core ABI 변경 없음) | `P11-06`, `P11-11`, `v1.2.0` |

---

## 2. Architecture & Feature Matrix

| 책임 영역 | 핵심 모듈 (Public Core / Platform / SDK) | 상태 | 비고 |
| --- | --- | --- | --- |
| **Core / Tree / State** | `core.hpp`, `component_tree.hpp`, `state_store.hpp` | **Verified** | OS·GPU 의존성 0, 세대/소유 스레드 검증 |
| **Layout** | `layout.hpp`, `scroll.hpp`, `virtual_canvas.hpp` | **Verified** | Flex/Grid/Anchor/반응형 브레이크포인트/Fenwick 10만 행 가상화 |
| **Rendering / GPU** | `render.hpp`, `sdk/renderer.hpp`, `sdk/external_context.hpp` | **Verified (Win D3D12)** | Push Constants + Dynamic Offsets, Stencil Clipping, Concurrent Upload, 외부 Device/Surface zero-copy |
| **Styling & Resources** | `style.hpp`, `resources.hpp` | **Tested** | 계층 스코프, 별칭 순환 검출, 원자적 롤백 |
| **Theme Engine & Tokens** | `theme_engine.hpp` (`P21-01`) | **Tested** | `ThemeManager`, Design Tokens, 1단계 6종 공식 테마, 런타임 전환/상속/오버라이드, `SystemAdaptiveTheme` |
| **GPU Material & Effects** | `theme_engine.hpp` + `sdk/renderer.hpp` (`renderMaterialPanels`, `P22-01`) | **Verified (Win D3D12)** | Rounded SDF, 9/13-tap Kawase Backdrop Blur, Acrylic/Mica/Frosted/Glossy, Noise/Rim, Quality Auto/Disabled Fallback (WARP & GTX 1660 SUPER 0.67ms 통과) |
| **Dialogs (Native/Custom/Auto)** | `dialog_tooltip.hpp`, `native_file_dialog.hpp`, `unified_dialog.hpp` (`P20-01`), `win32_native_services.hpp` | **Tested (Win COM + Core)** | Native/Custom/Auto 모드, Capability 조회, 테마 상속, Custom 13종 모델, Win32 COM `IFileDialog` |
| **Text / Code / Complex Script** | `text.hpp`, `text_document.hpp`, `code_editor.hpp`, `syntax.hpp`, `language_service.hpp`, `complex_text.hpp` | **Tested** | Piece Table 100MiB, 다중 커서/접기, GXML/clangd LSP, BiDi/RTL/아랍어 연결형/DirectWrite COLR/CPAL |
| **GXML / GCSS / AOT** | `document.hpp`, `document_ir.hpp`, `gxml_advanced.hpp` (`P25-01`), `tools/gxmlc.py`, `tools/gxml_lsp.py` | **Verified** | Two-Way/ValueConverter/Validation, `g:if`/`g:for`/Dynamic Theme Resource, GCSS Pseudo/Specificity/`@keyframes`/Material Reference, 바이너리 AOT `GUIA` v1(2.35x 가속) & Hot Reload |
| **Designer & IDE** | `designer_engine.hpp`, `theme_designer.hpp` (`P24-02`), `ide_workspace.hpp`, `debugger_dap.hpp`, `profiler.hpp` | **Verified (Win)** | 5종 제품 앱 물리 GPU 통과, Theme Designer 양방향 GCSS 동기화 및 AOT 내보내기 완료 |
| **Platform Integration** | `platform_integration.hpp` (`P20-03`), `win32_native_services.hpp`, `docking.hpp` (`P20-04`) | **Verified (Win D3D12 + Core)** | `PlatformIntegrationService` Capability 조회·URL 보안·Win32 실기(테마/강조색/로케일/218폰트) + 다중 창/Docking Auto-Hide·교차 창 드래그·창별 테마/DPI(WARP+GTX 1660 SUPER 10라운드 누수 0) |
| **Desktop Extensions** | `rich_text.hpp`, `charts.hpp`, `pdf_export.hpp`, `webview_host.hpp` | **Tested** | Markdown, Bar/Line/Area/Pie 차트, PDF 1.4, WebView 보안/브릿지 계약 |

---

## 3. Control Support Matrix

| 분류 | 구현·테스트 완료 (`Tested` / `Verified`) | 추가 확장 예정 (`Planned`) |
| --- | --- | --- |
| **기본 컨트롤** | Panel, Label, TextBlock, Button, Toggle/CheckBox, RadioButton, TextBox/TextInput, PasswordBox, NumericUpDown, Slider, RangeSlider, ProgressBar, Spinner, Expander, Image | RepeatButton, Separator, Icon, Hyperlink (네이티브 템플릿 통합 `P21-02`) |
| **선택·데이터 컨트롤** | ComboBox, ListView, TreeView, DataGrid (10만 행 가상화), PropertyGrid (mixed value), TabControl, MultiSelection, Date/Time/Calendar, ColorPicker, FontPicker, SearchBox/AutoComplete, Breadcrumb | TreeGrid, ListBox 전용 뷰 통합 (`P25-02`) |
| **레이아웃** | Grid, StackPanel, WrapPanel, FlexPanel, DockPanel, UniformGrid, SplitView, AbsoluteLayout(+AspectRatio), ScrollView, Splitter, OverlayPanel, VirtualizingPanel, Anchor | GPU 부분 레이아웃 캐시 고도화 (`P26-03`) |
| **메뉴·고급 컨트롤** | MenuBar, ContextMenu, ToolBar, StatusBar, Ribbon, CommandPalette, Tooltip, Popup, Modal Dialog, Toast/NotificationPanel, Drawer, Accordion, Wizard, DockingPanel | Flyout 네이티브 앵커링 (`P21-02`) |
| **전문 편집·시각화** | CodeEditor(+Minimap/Completion/Diagnostic), RichTextEditor, MarkdownViewer, ImageViewer, TableEditor(100k행), PlotView(100k포인트), GraphView, ZoomableCanvas, NodeGraphEditor, Timeline(Media), Chart(Bar/Line/Area/Pie), PDF Export | 완료 (`P25-02`) |

---

## 4. Dialog Support Matrix

| 다이얼로그 종류 | Core Custom Model (`P20-01`) | Windows Native (`Win32/COM`) | Linux Native (`XDG Portal`) | macOS Native (`AppKit`) |
| --- | --- | --- | --- | --- |
| Open File / Multi Open | **Tested** | **Tested** (`IFileOpenDialog` COM) | **Planned** (`v1.1.0`) | **Planned** (`v1.2.0`) |
| Save File | **Tested** | **Tested** (`IFileSaveDialog` COM) | **Planned** (`v1.1.0`) | **Planned** (`v1.2.0`) |
| Select Folder | **Tested** | **Tested** (`FOS_PICKFOLDERS` COM) | **Planned** (`v1.1.0`) | **Planned** (`v1.2.0`) |
| Message / Confirm / Error | **Tested** | **Implemented** (Fallback/TaskDialog 예정) | **Planned** | **Planned** |
| Color / Font / Input / Progress / Settings / Wizard / Custom | **Tested** (Custom 모드 + 테마 상속) | **Fallback to Custom** (`Auto` 모드) | **Fallback to Custom** | **Fallback to Custom** |

---

## 5. Theme & Material Support Matrix

| 단계 | 테마 / 소재 | 상태 | 로드맵 ID |
| --- | --- | --- | --- |
| **1단계 (기반)** | `Graphics Modern Light/Dark`, `Graphics Classic Light/Dark`, `High Contrast Light/Dark` + `ThemeManager` / Design Tokens / `SystemAdaptiveTheme` | **Tested** | `P21-01` |
| **2단계 (핵심 디자인 시스템)** | `Material 3 (Light/Dark/Dynamic)`, `Fluent 2 (Light/Dark)`, `macOS Modern (Light/Dark)`, `GNOME Adwaita (Light/Dark)`, `KDE Breeze (Light/Dark)` (`official_themes.hpp`) | **Verified (Win D3D12)** | `P23-01` |
| **3단계 (GPU 소재·추가 OS)** | `Aero Glass/Basic`, `Aqua Classic/Brushed Metal`, `macOS Glass Light/Dark`, `Metro Light/Dark`, `GTK Classic`, `Qt Fusion` + Kawase/Gaussian Blur, Acrylic/Mica/Glass GPU 패스 | **Verified (Win D3D12)** | `P22-01`, `P23-02` |
| **4단계 (인기·전문·접근성)** | `Material 2`, `Carbon`, `Ant Design`, `Bootstrap`, `Primer`, `Shadcn`, `Nord`, `Catppuccin`, `Dracula`, `VS/JetBrains Inspired`, `Game Editor`, `Industrial Control`, `Data Analytics`, `Large Text`/`Reduced Motion`/`Low Resource` | **Verified (Win D3D12)** | `P23-03` |
| **5단계 (생태계)** | 외부 Theme Package 규격/보안/AOT(`P24-01`), Theme Designer 양방향 GCSS 동기화(`P24-02`), 공식 Theme Gallery 앱(`P24-03`, `gui_sdk_theme_gallery` WARP+GTX 검증) | **Verified (Win D3D12)** | `P24-01~03` |

# P27-00. GraphicsUI 기존 구현 및 프레임워크 통합 경로 전수 감사

- **기준일:** `2026-12-07`
- **기준 커밋:** `c60c59376474b546e027ea6b034f0da465dadd7d` (`GraphicsUI 1.0.0` Windows GA, `GraphicsSDK 0.5.0` verified pin)
- **목적:** `P0~P26` 기존 구현의 실제 통합 성숙도를 8단계 상태로 구분 감사하고, `P27~P35` 프레임워크 통합 완성 및 공식 테마 GCSS/GXML 전환의 정확한 출발점을 확정한다.

---

## 1. 8단계 성숙도 상태 정의

1. `Design Ready`: 아키텍처/명세 확정
2. `Model Ready`: OS·GPU 독립 Core 데이터/상태 모델 구현 및 단위 계약 검증
3. `API Ready`: 공개 헤더(`include/graphics-ui/core/*.hpp`, `c_api/graphics_ui_c.h`) 감사 0 위반 및 설치 export
4. `UI Integrated`: `ComponentTree → Property → Binding → Style → Theme → ControlTemplate → Layout → Render` 공통 파이프라인 연결
5. `Input Verified`: Hit Testing, Pointer Capture, Focus, Keyboard Navigation, IME, Event Routing 실동작 검증
6. `GPU Verified`: WARP(`validation=true`) 및 물리 GPU(D3D12/Vulkan/Metal) 렌더링 검증
7. `Native Platform Verified`: 실제 OS 창, 네이티브 다이얼로그, DPI, Clipboard, Tray/Notification, 접근성 실기 검증
8. `Packaging Verified`: 외부 독립 프로젝트 `find_package(GraphicsUI)` 및 배포 번들 검증

---

## 2. 모듈별 통합 성숙도 전수 감사

| 영역 / 핵심 파일 | 현재 성숙도 | 실제 연결된 경로 | 미연결 갭 및 후속 ID |
| --- | --- | --- | --- |
| **Core Tree / Layout / Render / Input** (`component_tree.hpp`, `layout.hpp`, `render.hpp`, `input_dispatcher.hpp`) | `GPU Verified` / `Packaging Verified` | Settings·IDE·Designer·Media·Game Editor 5종 제품 앱 및 GTX 1660 SUPER 검증 완료 | 신규 `P20`/`P25` 컨트롤을 공통 컨트롤 트리에 통합 필요 (`P27-01`) |
| **기본·선택 확장 컨트롤** (`extended_controls.hpp`, `extended_layouts.hpp`) | `Model Ready` / `API Ready` | 16종 컨트롤·4종 레이아웃 Core 모델 및 단위 테스트 완료 | 공통 UI Tree·Input Routing·GXML 선언·GPU 템플릿 렌더링 연결 필요 (`P27-02`) |
| **전문 편집·시각화 컨트롤** (`specialized_controls.hpp`, `code_editor.hpp`, `charts.hpp`, `rich_text.hpp`) | `Model Ready` / `API Ready` | 100k행 Minimap/Table, 100kpt Plot, ImageViewer, GraphView 모델·성능 완료 | 실제 GPU 렌더링·키보드/마우스 입력·IME·Clipboard 연결 필요 (`P27-04`) |
| **통합 Dialog** (`unified_dialog.hpp`, `native_file_dialog.hpp`, `win32_native_services.cpp`) | `Model Ready` / `Native Platform Verified (Win File COM)` | Windows COM `IFileDialog` 3종 검증 | **[긴급 P0 결함]** `UnifiedDialogService::execute()`가 `custom_executor_` 부재 시 `fallback.accepted = true` 자동 승인 반환 → 즉시 제거 및 실행 정책 분리 (`P27-05`) |
| **GXML / GCSS 엔진** (`document.hpp`, `document_ir.hpp`, `gxml_advanced.hpp`, `tools/gxmlc.py`) | `API Ready` / `GPU Verified (기존 Document)` | 기존 `Document`/`gxmlc` + `gxml_advanced` AOT(`GUIA` v1, 2.35x 가속) | `gxml_advanced`의 평탄화 파서를 계층 AST로 통합, 선택자·속성·진단 단일화 필요 (`P28-01~06`) |
| **공식 테마 & GPU 소재** (`theme_engine.hpp`, `official_themes.cpp`, `control_templates.hpp`, `sdk/renderer.cpp`) | `GPU Verified (Win D3D12)` | 50종 정적 등록 테마 + Material 3 Dynamic + Kawase Blur/Acrylic/Mica GTX 1660 SUPER 검증 | 공식 테마가 C++에 하드코딩됨 → GCSS/GXML 단일 원본 전환 (`P29-00~14`) |
| **Theme Package & AOT** (`theme_package.hpp/.cpp`) | `API Ready` / `Packaging Verified` | 보안 로더 + `.guit` AOT (FNV-1a 체크섬) | `appendPod`/`readPod` 구조체 직접 직렬화 → Endian/Padding 독립 필드 직렬화 및 통합 Resource Compiler 필요 (`P30-01~05`) |
| **Designer & Theme Designer** (`designer_engine.hpp`, `theme_designer.hpp`, `examples/designer/`) | `Model Ready` / `GPU Verified (Designer MVP)` | `ThemeDesignerSession` 2-way GCSS + AOT 완료 | 실제 GUI Theme Designer 화면 및 GCSS/GXML 원본 동기화 UI 필요 (`P31-01~04`) |
| **공식 예제 스위트** (`examples/official-suite/`, `examples/theme-gallery/`) | `Packaging Verified (Core API 19/19)` | `official-suite` 19종 `find_package` 빌드/실행 100% 통과 | Core API Smoke와 실제 대화형 Native Window GUI 예제(`interactive-suite`) 분리 구축 필요 (`P32-00~04`) |
| **플랫폼 통합 & Multi-Window/Docking** (`platform_integration.hpp`, `docking.hpp`, `win32_native_services.cpp`) | `Native Platform Verified (Win Read-Only OS)` / `GPU Verified (Offscreen)` | Win32 테마/로케일/218폰트 실기 + 10라운드 Offscreen GPU 누수 0 | 실제 OS Native Floating Window 생성·교차 창 드래그·Tray/Notification/Hotkey 백엔드 완성 필요 (`P33-01~04`) |
| **C ABI** (`include/graphics-ui/c_api/graphics_ui_c.h`, `src/core/c_api.cpp`) | `API Ready` / `Packaging Verified` | `GUI_C_ABI_VERSION=1` ThemeManager + `.guit` AOT 외부 소비자 통과 | Owner-Thread 검증, 범용 GUI C API 확장, 순수 `.c` C11 소비자 예제 추가 필요 (`P34-01~03`) |
| **대규모 성능·안정성** (`tests/sdk_p26_perf_soak_bench.cpp`) | `GPU Verified (Win Offscreen 1080p/4K)` | GTX 1660 SUPER 1080p/4K + 60-step Soak 봉인 완료 | 실제 1k/10k Component 트리, Native Swapchain Present(Readback 제외), 30분+ 장기 Soak, Linux/macOS 실기 필요 (`P35-00~07`) |

---

## 3. 즉시 조치 결론

1. **`P27-05` 긴급 수정 최우선 착수:** `UnifiedDialogService::execute()`의 `fallback.accepted = true` 자동 승인 동작을 즉시 제거하고, 실행기 부재 시 명시적 오류를 반환하도록 수정하며 회귀 테스트를 추가한다.
2. **로드맵 정본 확장:** `docs/DEVELOPMENT_TASKS.json`에 `P27~P35` 세부 작업을 등록하고, `tools/development_roadmap.py`의 `신규 P11~P19` 고정 표기를 실제 확장 범위(`신규 P11~P35`)로 수정한다.
3. **기존 증거 100% 보존:** `P0~P26`의 완료/차단 상태, `examples/official-suite/` 19/19 통과 결과, `benchmarks/results/phase26/` 원자료를 수정·삭제하지 않고 `P27~P35`를 그 위에 누적한다.

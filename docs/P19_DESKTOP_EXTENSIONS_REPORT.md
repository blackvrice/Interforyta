# GraphicsUI 데스크톱 공통 확장 기능 보고서 (`P19-16`)

- **작성일:** `2026-12-03`
- **버전:** `GraphicsUI 1.0.0` (Core ABI 하위 호환 확장: 공개 헤더 `41 → 47`, 공개 심볼 `428 → 464`, OS/GPU/CP949 경계 위반 **0건**)
- **구현 범위:**
  1. **복합 스크립트 & 컬러 이모지 (`complex_text.hpp/.cpp` + Windows DirectWrite `win32_native_services.hpp/.cpp`)**
     - UAX #9 기반 문단 기본 방향 자동 감지(`detectBaseDirection`), BiDi LTR/RTL 런 분리 및 L2 시각적 순서 재배열(`resolveBidiRuns`), 아랍어 문맥 연결형(`isolated`/`initial`/`medial`/`final_form`), RTL 괄호 미러링, 히브리어·데바나가리·태국어·한글·컬러 이모지(기본 + 국기 Regional Indicator + ZWJ 시퀀스) 셰이핑(`shapeComplexText`), 시각↔논리 히트 테스트·캐럿 역매핑(`hitTestComplexText`, `caretXForOffset`), 포터블 RGBA8 컬러 이모지 폴백 래스터라이저(`rasterizeFallbackColorEmoji`).
     - Windows 플랫폼 서비스(`GraphicsUI::Win32Services`): 실제 DirectWrite `IDWriteFactory2::TranslateColorGlyphRun`으로 시스템 `Segoe UI Emoji` 폰트의 COLR/CPAL 컬러 레이어 분석(`analyzeWin32ColorEmojiRun`) 구현 및 실기 검증(`😀` → **6개 컬러 레이어**).
  2. **OS 네이티브 파일 열기/저장 다이얼로그 공통 API (`native_file_dialog.hpp/.cpp` + Windows COM `IFileDialog`)**
     - OS 독립 `NativeFileDialogSpec`, `FileDialogFilter`, `NativeFileDialogResult`, `NativeFileDialogHost`, `NativeFileDialogService`(UTF-8/제어문자/필터/확장자 검증 및 `save_file` 기본 확장자 보정), 헤드리스 `MockNativeFileDialogHost`.
     - Windows 플랫폼 서비스(`GraphicsUI::Win32Services`): 실제 COM `IFileOpenDialog` / `IFileSaveDialog` (`FOS_ALLOWMULTISELECT`, `FOS_PICKFOLDERS`, `FOS_OVERWRITEPROMPT`, `COMDLG_FILTERSPEC` UTF-16 변환, `SHCreateItemFromParsingName`, 취소 구분) 구현 및 비대화형 COM 바인딩 프로브(`probeWin32FileDialogConfiguration`) 3종(OpenMulti/Save/Folder) `S_OK` 실기 검증.
  3. **범용 앱 부가 기능 4종 (Core OS·GPU 독립, 외부 의존성 0)**
     - **Markdown 리치텍스트 (`rich_text.hpp/.cpp`):** H1~H6, 굵게/기울임/인라인 코드/취소선/링크/펜스드 코드 블록/목록/인용문/구분선 파싱, 레이아웃, `DrawCommand` 생성, 링크 히트 테스트(`hitTestRichTextLink`).
     - **차트 시각화 엔진 (`charts.hpp/.cpp`):** Bar/Line/Area/Pie 차트, 자동 축 눈금, `DrawCommand` 생성, 툴팁 히트 테스트(`hitTestChart`), NaN/음수 파이 거부.
     - **표준 PDF 1.4 내보내기 (`pdf_export.hpp/.cpp`):** 외부 라이브러리 없이 표준 `%PDF-1.4` 바이트 스트림(Catalog/Pages/Page/Helvetica Font/xref/trailer/`%%EOF`) 생성, GraphicsUI `DisplayList`→PDF 직접 변환(`addDisplayListPage`), 구조 무결성 검증(`validatePdfBytes`).
     - **WebView 임베딩 호스트 계약 (`webview_host.hpp/.cpp`):** `WebViewSecurityPolicy`(`javascript:`/`file:` 차단 및 호스트 화이트리스트), `WebViewBackend` 추상 인터페이스, 히스토리 Back/Forward/Reload, JS↔C++ 양방향 메시지 브릿지, close 후 `stale_handle` 거부, `MockWebViewBackend`.

## 실제 검증 결과

- `core_desktop_extensions_contracts`: **PASS** (복합 스크립트·컬러 이모지, 파일 다이얼로그 Core, Markdown, 차트, PDF 1.4, WebView 세션 전 항목 통과)
- `win32_native_services_contracts`: **PASS** (실제 Windows COM `IFileOpenDialog`/`IFileSaveDialog`/`FolderPicker` 비대화형 구성 프로브 3/3 `S_OK`, 실제 DirectWrite `Segoe UI Emoji` `😀` COLR/CPAL 6개 레이어 추출)
- 기존 Core 회귀 포함 CTest: **7/7 PASS** (`core_layout_contracts`, `core_api_compat_probe`, `core_render_contracts`, `core_dialog_tooltip_contracts`, `core_desktop_extensions_contracts`, `win32_native_services_contracts`, `core_text_contracts`)
- 공개 API 감사 (`audit_public_api.py --check`, `test_p19_public_api_audit.py`): **3/3 PASS** (`headers=47`, `symbols=464`, `violations=0`)
- 설치 Core & 오프라인 문서·튜토리얼 (`test_p19_docs_and_tutorial.py`): **4/4 PASS**

## 범위 경계 및 보존 사항

- Windows COM `IFileDialog`의 실제 대화형 `Show()` 사용자 클릭 및 Linux Portal / macOS `NSOpenPanel` 백엔드, 그리고 실제 WebView2/WebKitGTK/WKWebView 런타임 임베딩과 복합 스크립트 전체 HarfBuzz/DirectWrite 렌더링 파이프라인 실기는 기존 미충족 ID(`P12-03`, `P13-06`, `v1.1.0+`)에 보존합니다.

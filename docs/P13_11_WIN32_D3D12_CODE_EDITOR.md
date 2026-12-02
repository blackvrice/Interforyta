# P13-11 Windows Win32 + D3D12 독립 다중 줄 CodeEditor 통합 보고서

## 1. 작업 범위 및 `P13-03` / `P13-04` / `P13-08`과의 경계
- **`P13-11` (완료 — Windows Win32+D3D12 범위):** `P13-03`(다중 줄 Editor control)·`P13-04`(다중 커서/검색/치환/접기)·`P13-08`(코드 편집기 통합)의 Windows Win32 + D3D12 네이티브 독립 컨트롤 앱([examples/code-editor/main.cpp](../examples/code-editor/main.cpp), `gui_sdk_code_editor.exe`) 구현 및 WARP/물리 GPU 검증을 독립 ID로 분리 완료했다.
- **`P13-03` / `P13-04` / `P13-08` (미진행 유지):** 다중 OS 공통 Host(`P11-11`) 및 3 OS 포터블 셰이핑/글꼴 대체(`P13-06`) 선행 요건은 우회하지 않고 `planned` 상태로 보존한다.

## 2. 구현 및 검증 항목 ([examples/code-editor/main.cpp](../examples/code-editor/main.cpp), [CMakeLists.txt](../CMakeLists.txt))
1. **C++ / GXML / GCSS 3개 언어 독립 구문 강조 + 비오염 데코레이션:**
   - `CodeEditorModel` + `SyntaxHighlighter` 동기화 및 언어 중립 `SyntaxTokenKind` → 테마 색상 렌더링.
   - 진단 밑줄 데코레이션 추가·렌더링 시 `TextDocument::revision()` 불변(문서 비오염) 및 GPU 픽셀 변화 검증.
2. **다중 커서 / 검색·치환 / 들여쓰기 / 코드 접기 / 원자 Undo·Redo (`P13-04`):**
   - `addCursor` 2커서 동시 삽입 + 단일 원자 `undo()`/`redo()` 라운드트립.
   - `findAll` / `replaceAll` (whole-word) + `indentSelectedLines` / `outdentSelectedLines`.
   - `foldRange(1, 5)` 코드 접기(`isLineHidden(3)==true`) 및 접힘 상태 GPU 픽셀 변화 → `unfoldAll()`.
3. **격리된 IME 조합 및 포커스 상실 자동 취소 (`P13-03`/`P13-08`):**
   - `beginComposition` → `updateComposition("한글조합")` 동안 `TextDocument::revision()` 불변(문서·Undo 비오염) + preedit 시각 표시 픽셀 변화 확인 → `commitComposition` 시에만 문서 반영.
   - `setFocused(false)` 시 활성 IME 조합 자동 취소 및 문서 불변 검증.
4. **100,000행 대용량 문서 visible-only 레이아웃 (`P13-03`):**
   - 100,000행 C++ 문서 로드 후 50,000행으로 스크롤 → 실체화 행 **`large_100k_realized=37`** (뷰포트+overscan 유계) D3D12 렌더링 검증.
5. **종료 정리:** `detachSurface()` + `resetGlyphAtlas()` 후 `active_surfaces=0`, `pending_frames=0`, `native_resources=0`.

## 3. 실제 검증 결과 (`validation=true`)

| 검증 항목 | 환경 / 조건 | 결과 | 핵심 수치 |
|---|---|---|---|
| `sdk_code_editor_warp` (CTest) | Windows D3D12 WARP (`Microsoft Basic Render Driver`), `validation=true` | **PASS** | `languages=3`, `large_100k_realized=37`, `total_changed_pixels=12,439`, `native_resources=0` |
| `gui_sdk_code_editor.exe --verify --hardware --validation` | Windows 물리 GPU (`NVIDIA GeForce GTX 1660 SUPER`), `validation=true` | **PASS** | `languages=3`, `large_100k_realized=37`, `total_changed_pixels=12,439`, `native_resources=0` |
| `py tools/audit_public_api.py --check` | 공개 Core API 경계 감사 | **PASS** | `41 headers, 428 symbols, violations=0` |

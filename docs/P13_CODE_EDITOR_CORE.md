# P13-09: Core 다중 줄 CodeEditor 모델 Portable 계약

- **작업 ID**: `P13-09` (`P13-03`의 OS·GPU 독립 `GraphicsUI::Core` 선행 계약 분리)
- **대상 계층**: `GraphicsUI::Core` (OS·GPU·외부 UI 프레임워크 의존성 없음)
- **원래 작업 보존**: `P13-03`은 `planned` 상태를 유지하며, `P11-11` 네이티브 연결 및 실제 GPU 캐럿/클립 픽셀 테스트 수용 기준을 그대로 보존한다.

## 1. 구현 범위

### 공개 헤더 및 구현
- [code_editor.hpp](file:///D:/source/GraphicsUI/include/graphics-ui/core/code_editor.hpp)
- [code_editor.cpp](file:///D:/source/GraphicsUI/src/core/code_editor.cpp)
- [core_code_editor_tests.cpp](file:///D:/source/GraphicsUI/tests/core_code_editor_tests.cpp)
- [tests/core-consumer/main.cpp](file:///D:/source/GraphicsUI/tests/core-consumer/main.cpp)

### 핵심 계약 (`CodeEditorModel`)
1. **그래핌 캐럿·선택·편집·클립보드·Undo/Redo**
   - `TextDocument` 기반 UTF-8 확장 그래핌 경계 검증(`setSelection`의 비그래핌 중간 바이트 거부).
   - `moveCaret`: 좌/우 그래핌 이동, 상/하/페이지 이동 시 `preferred_column` 유지 및 짧은 행 clamp, `line_start`/`line_end`/`document_start`/`document_end`.
   - `insertText`, `backspace`, `deleteForward`, `copy`/`cut`/`paste`(잘못된 UTF-8 거부 시 기존 문서·선택 불변), `undo`/`redo`.
2. **IME 조합 세션 격리 및 포커스 계약**
   - 포커스 없이 `beginComposition()` 거부.
   - `updateComposition(token, ...)` 중에는 `TextDocument`와 Undo 이력을 변경하지 않고 뷰포트 프레임에만 프리뷰 합성, `stale_handle` 토큰 및 범위 초과 feedback 거부.
   - 포커스 상실(`setFocused(false)`) 시 문서·Undo 이력 오염 없이 조합 자동 취소; `commitComposition(token, utf8)` 시 원자 반영.
3. **100MiB 대용량 버퍼 가시 행 전용 레이아웃 및 클리핑**
   - 100MiB(1,048,576행 × 100B) 문서에서 500,000행 스크롤 및 국소 편집 후 `layoutViewport(viewport)`가 오직 `visible + 2 * overscan` (28행)만 실체화.
   - `buildClippedCommands(viewport)`로 `PushClip`/`FillRect`/`DrawText`/`PopClip`을 생성해 `MockRenderer` 리플레이 시 모든 draw의 `visible_bounds`가 `viewport` 내부에 엄격히 클리핑됨을 검증.

## 2. 검증 결과 (2026-11-30)

- **Windows MSVC Release (`out/p13-02-win`)**:
  - `ctest --test-dir out/p13-02-win --output-on-failure -R "^core_"`: **45/45 PASS** (`core_code_editor_contracts` 100MiB 버퍼 포함)
  - Core 설치(`out/p13-09-win-install`) + `tests/core-consumer` (`out/p13-09-win-consumer/core_consumer.exe`): **PASS** (exit 0)
- **Linux GCC 13.3 Docker (`graphicsui-linux-host-validation:20261129`, `--network none`)**:
  - Release (`-O2 -DNDEBUG`): `core_code_editor_contracts` + `core_text_document_contracts` **2/2 PASS**, Core 설치 + `core_consumer` **PASS**
  - ASan+UBSan+LSan (`Debug`, `-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer`): **2/2 PASS** (`core_code_editor_contracts` 1.96s, 100MiB 버퍼 메모리/UB 오류 0)

## 3. 범위 한계 (P13-03 잔여 항목)

- 본 작업은 CPU/portable `GraphicsUI::Core` `CodeEditorModel` 계약 검증이며, 실제 GPU 글리프·캐럿 픽셀 테스트 및 `P11-11` 네이티브 연결은 `P13-03`에서 수행한다.

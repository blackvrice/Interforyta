# P13-10: Core 다중 커서 · 검색/치환 · 들여쓰기 · 접기 Portable 계약

- **작업 ID**: `P13-10` (`P13-04`의 OS·GPU 독립 `GraphicsUI::Core` 선행 계약 분리)
- **대상 계층**: `GraphicsUI::Core` (`CodeEditorModel` 확장, OS·GPU·외부 프레임워크 의존성 없음)
- **원래 작업 보존**: `P13-04`는 `planned` 상태를 유지하며, `P13-03` 네이티브 에디터 컨트롤 통합 수용 기준을 그대로 보존한다.

## 1. 구현 범위

### 공개 헤더 및 구현
- [code_editor.hpp](file:///D:/source/GraphicsUI/include/graphics-ui/core/code_editor.hpp)
- [code_editor.cpp](file:///D:/source/GraphicsUI/src/core/code_editor.cpp)
- [core_code_editor_advanced_tests.cpp](file:///D:/source/GraphicsUI/tests/core_code_editor_advanced_tests.cpp)
- [tests/core-consumer/main.cpp](file:///D:/source/GraphicsUI/tests/core-consumer/main.cpp)

### 핵심 계약
1. **다중 커서 및 결정적 겹침 병합**
   - `selections()`, `setSelections()`, `addCursor()`, `clearSecondaryCursors()`.
   - 역순·중복·겹침 선택을 `start()` 오름차순 정렬 후 결정적으로 병합하여 항상 비겹침 불변식 유지.
   - 다중 커서 `insertText`/`backspace`/`deleteForward`를 `TextDocument::applyEdits` 단일 원자 배치로 실행(1회 `undo()`/`redo()`로 전체 복원).
2. **검색 및 전체 치환**
   - `findAll(query, {case_sensitive, whole_word})`: 빈 쿼리·잘못된 UTF-8 거부, ASCII 대소문자 무시 및 단어 경계 지원.
   - `replaceAll(query, replacement, options)`: 단일 원자 배치 치환 및 1회 `undo()` 원복.
3. **들여쓰기 / 내어쓰기**
   - `indentSelectedLines(use_spaces)` / `outdentSelectedLines()`: 다중 선택이 걸친 고유 행 집합에 원자적 삽입/제거.
4. **코드 접기 및 시각↔문서 행 매핑 안정성**
   - `foldRange(start_line, end_line)`, `unfoldAt`, `unfoldAll`, `foldedRanges`, `isLineHidden`, `visibleLineCount`, `visualToDocumentLine`, `documentToVisualLine`.
   - `reconcileFolds`: 반열림 편집 결과 `[first_changed_line, old_end_line)`에 맞춰 접기 구간을 자동 시프트/정리하여 항상 `start_line < end_line < lineCount()` 및 비겹침 불변식 보존.
   - `layoutViewport`: 접힌 행을 건너뛰고 가시 행만 실체화.
5. **무작위 차등 불변식 테스트**
   - 고정 seed(`20261130`) 300스텝 무작위 다중 커서 편집·들여쓰기·Undo/Redo 수행 중 매 스텝마다 선택 비겹침, fold 비겹침, `visualToDocumentLine` ↔ `documentToVisualLine` 역함수 일치 검증.

## 2. 검증 결과 (2026-11-30)

- **Windows MSVC Release (`out/p13-02-win`)**:
  - `ctest --test-dir out/p13-02-win --output-on-failure -R "^core_"`: **46/46 PASS** (`core_code_editor_advanced_contracts` 포함)
  - Core 설치(`out/p13-10-win-install`) + `tests/core-consumer` (`out/p13-10-win-consumer/core_consumer.exe`): **PASS** (exit 0)
- **Linux GCC 13.3 Docker (`graphicsui-linux-host-validation:20261129`, `--network none`)**:
  - Release (`-O2 -DNDEBUG`): `core_code_editor_contracts` + `core_code_editor_advanced_contracts` **2/2 PASS**, Core 설치 + `core_consumer` **PASS**
  - ASan+UBSan+LSan (`Debug`, `-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer`): **2/2 PASS** (`core_code_editor_advanced_contracts` 0.05s, 메모리/UB 오류 0)

## 3. 범위 한계 (P13-04 잔여 항목)

- 본 작업은 CPU/portable `GraphicsUI::Core` `CodeEditorModel` 계약 검증이며, `P13-03` 네이티브/GPU 에디터 뷰에서의 다중 캐럿·접기 마커 렌더링 통합은 `P13-04`에서 수행한다.

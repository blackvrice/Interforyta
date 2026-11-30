# P14-09: GXML/GCSS 확장 컨트롤 스키마 · IR · C++/GXML Parity Portable 계약

- **작업 ID**: `P14-09` (`P14-01`의 OS·GPU 독립 `GraphicsUI::Core` + GXML/GCSS/IR 선행 계약 분리)
- **대상 계층**: `GraphicsUI::Core` (`DocumentKind`/`DocumentSession`/`loadDocumentIr`) + `tools/gxml_schema.py`, `tools/gcss_core.py`, `tools/gxml_core.py`, `tools/gxml_ir.py`
- **원래 작업 보존**: `P14-01`은 `planned` 상태를 유지하며, `P12-11` 네이티브 컨트롤 갤러리 통합 수용 기준을 그대로 보존한다.

## 1. 구현 범위

### 수정 및 신규 파일
- [gxml_schema.py](file:///D:/source/GraphicsUI/tools/gxml_schema.py) · [gcss_core.py](file:///D:/source/GraphicsUI/tools/gcss_core.py) · [gxml_core.py](file:///D:/source/GraphicsUI/tools/gxml_core.py) · [gxml_ir.py](file:///D:/source/GraphicsUI/tools/gxml_ir.py)
- [document.hpp](file:///D:/source/GraphicsUI/include/graphics-ui/core/document.hpp) · [document.cpp](file:///D:/source/GraphicsUI/src/core/document.cpp) · [document_ir.cpp](file:///D:/source/GraphicsUI/src/core/document_ir.cpp)
- [test_p14_09_gxml_schema_extension.py](file:///D:/source/GraphicsUI/tests/test_p14_09_gxml_schema_extension.py) · [core_document_schema_tests.cpp](file:///D:/source/GraphicsUI/tests/core_document_schema_tests.cpp) · [tests/core-consumer/main.cpp](file:///D:/source/GraphicsUI/tests/core-consumer/main.cpp)

### 핵심 계약
1. **P12 확장 컨트롤 13종 스키마·GCSS·IR 통합 등록 (기존 0~7 인덱스 100% 하위 호환)**
   - 추가 타입: `MenuBar`, `MenuItem`, `Toolbar`, `StatusBar`, `Ribbon`, `Dialog`, `Splitter`, `TabControl`, `TabItem`, `PropertyGrid`, `NodeGraph`, `VirtualCanvas`, `CodeEditor`.
   - 기존 `DocumentKind` 0~7(`window`~`button`) 및 `.guir` `KINDS[:8]` 순서를 그대로 보존해 기존 문서·바이너리 IR과 완전 호환.
2. **부정 속성·값·바인딩 모드 검증**
   - 미지원 속성(`Toolbar`의 `columns`), 잘못된 `bool`/`axis` 리터럴, 알 수 없는 태그, `CodeEditor`의 `OneWay` 바인딩(TwoWay 필수) 거부(`Diagnostic`).
3. **C++ 직접 구성 ↔ GXML 컴파일 IR Parity**
   - Python으로 컴파일한 `.guir`를 C++ `loadDocumentIr`로 디코딩한 `Document`가 C++ 직접 구성 `Document`와 노드 ID·부모·타입·방향이 일치하고, `DocumentSession::create`/`render`/`MockRenderer` 리플레이 및 `CodeEditor` 포커스·텍스트 편집 계약까지 통과.

## 2. 검증 결과 (2026-11-30)

- **Windows MSVC Release (`out/p13-02-win`)**:
  - `ctest --test-dir out/p13-02-win --output-on-failure -R "^(core_|gxml_schema_extension_contracts$)"`: **51/51 PASS** (`core_document_schema_contracts` + `gxml_schema_extension_contracts` 포함)
  - Core 설치(`out/p14-09-win-install`) + `tests/core-consumer` (`out/p14-09-win-consumer/core_consumer.exe`): **PASS** (exit 0)
- **Linux GCC 13.3 Docker (`graphicsui-linux-host-validation:20261129`, `--network none`)**:
  - Release (`-O2 -DNDEBUG`): `core_document_schema_contracts` + `gxml_schema_extension_contracts` + `core_semantic_tree_contracts` **3/3 PASS**, Core 설치 + `core_consumer` **PASS**
  - ASan+UBSan+LSan (`Debug`, `-O0 -g -fsanitize=address,undefined`, `-j2`): **2/2 PASS** (0.25s, 메모리/UB 오류 0)

## 3. 범위 한계 (P14-01 잔여 항목)

- 본 작업은 portable Core + GXML/GCSS/IR 계층 검증이며, `P12-11` 네이티브 컨트롤 갤러리 및 전체 제품 렌더링 프레임 대조는 `P14-01`에서 수용한다.

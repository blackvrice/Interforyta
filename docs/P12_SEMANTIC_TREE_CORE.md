# P12-21: Core 공개 Control Semantic & Accessible Tree 통합 계약

- **작업 ID**: `P12-21` (`P12-11`의 OS·GPU 독립 `GraphicsUI::Core` 선행 계약 분리)
- **대상 계층**: `GraphicsUI::Core` (OS·GPU·외부 UI 프레임워크·OS AT API 의존성 없음)
- **원래 작업 보존**: `P12-11`은 `planned` 상태를 유지하며, 전체 네이티브 컨트롤 갤러리 및 실제 OS AT(`P19-05`) 수용 기준을 그대로 보존한다.

## 1. 구현 범위

### 공개 헤더 및 구현
- [semantic_tree.hpp](file:///D:/source/GraphicsUI/include/graphics-ui/core/semantic_tree.hpp)
- [semantic_tree.cpp](file:///D:/source/GraphicsUI/src/core/semantic_tree.cpp)
- [core_semantic_tree_tests.cpp](file:///D:/source/GraphicsUI/tests/core_semantic_tree_tests.cpp)
- [tests/core-consumer/main.cpp](file:///D:/source/GraphicsUI/tests/core-consumer/main.cpp)

### 핵심 계약 (`SemanticTree`)
1. **P12 전체 컨트롤 역할·상태·액션 통합**
   - `SemanticRole` 25종(`window`, `menu_bar`, `toolbar`, `status_bar`, `ribbon`, `dialog`, `tooltip`, `tab_list`/`tab`, `splitter`, `property_grid`/`property_row`, `tree`/`tree_item`, `list`/`list_item`, `node_graph`/`graph_node`, `canvas`, `code_editor` 등).
   - `SemanticState` / `SemanticAction` 비트마스크, `ComponentHandle` 연동 필드, UTF-8 이름/값/설명 검증.
2. **트리 무결성 및 모달 포커스 트랩**
   - `id == 0`, 존재하지 않는 `parent_id`(`stale_handle`), 자기·조상 순환 참조 거부.
   - `removeNode(id)` 시 자손 서브트리 전체 원자 삭제 및 포커스 자동 정리.
   - `navigateFocus(forward)`: 깊이 우선 순서로 `enabled && !hidden && focus` 노드만 순환; 활성 `SemanticState::modal` 노드가 있으면 해당 모달 서브트리 내부로 포커스 트랩 및 외부 `setFocus`/`performAction` 거부.
3. **결정적 Semantic Snapshot**
   - `snapshot()` 및 `formatSnapshotText()`로 자동화 시맨틱 스냅샷 비교 검증 지원.

## 2. 검증 결과 (2026-11-30)

- **Windows MSVC Release (`out/p13-02-win`)**:
  - `ctest --test-dir out/p13-02-win --output-on-failure -R "^core_"`: **49/49 PASS** (`core_semantic_tree_contracts` 포함)
  - Core 설치(`out/p12-21-win-install`) + `tests/core-consumer` (`out/p12-21-win-consumer/core_consumer.exe`): **PASS** (exit 0)
- **Linux GCC 13.3 Docker (`graphicsui-linux-host-validation:20261129`, `--network none`)**:
  - Release (`-O2 -DNDEBUG`): `core_semantic_tree_contracts` + `core_dialog_tooltip_contracts` **2/2 PASS**, Core 설치 + `core_consumer` **PASS**
  - ASan+UBSan+LSan (`Debug`, `-O0 -g -fsanitize=address,undefined -fno-omit-frame-pointer`, `-j2`): **2/2 PASS** (0.02s, 메모리/UB 오류 0)

## 3. 범위 한계 (P12-11 잔여 항목)

- 본 작업은 CPU/portable `GraphicsUI::Core` `SemanticTree` 계약 검증이며, 네이티브 컨트롤 갤러리 UI 통합 및 실제 OS 접근성(UIA/NSAccessibility/AT-SPI) 브리지는 `P12-11` 및 `P19-05`에서 수행한다.

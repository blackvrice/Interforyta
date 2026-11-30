# P12-18: Core Canvas/Scroll/가상화 Portable 계약

- **작업 ID**: `P12-18` (`P12-10`의 OS·GPU 독립 `GraphicsUI::Core` 선행 계약 분리)
- **대상 계층**: `GraphicsUI::Core` (OS·GPU·외부 UI 프레임워크 의존성 없음)
- **원래 작업 보존**: `P12-10`은 `planned` 상태를 유지하며, 실제 네이티브/GPU 픽셀 오라클 수용 기준을 그대로 보존한다.

## 1. 구현 범위

### 공개 헤더 및 구현
- [virtual_canvas.hpp](file:///D:/source/GraphicsUI/include/graphics-ui/core/virtual_canvas.hpp)
- [virtual_canvas.cpp](file:///D:/source/GraphicsUI/src/core/virtual_canvas.cpp)
- [core_virtual_canvas_tests.cpp](file:///D:/source/GraphicsUI/tests/core_virtual_canvas_tests.cpp)
- [tests/core-consumer/main.cpp](file:///D:/source/GraphicsUI/tests/core-consumer/main.cpp)

### 핵심 계약 (`VirtualCanvasModel`)
1. **100k+ 가변 높이 행 가상화 (Fenwick tree O(log N))**
   - `setRowCount(100000, 24.0)` + `setRowHeight(idx, h)`로 100,000행의 누적합 및 가시 시작/끝 행 탐색을 O(log N)으로 수행.
   - `realizeRows(region, overscan_rows, on_materialize)`: `[first_visible - overscan, last_visible + overscan]` 범위만 실체화하며 숨김 행 materialization 콜백 0회 보장.
   - `hitTestRow(region, screen_point)`: 클립 영역 밖은 `nullopt`, 클립 내부에서 가변 높이 행 인덱스 및 `local_y` 오라클 정확성 보장.
2. **뷰포트 변환 및 스크롤 경계 clamp**
   - `scrollTo` / `scrollBy`(음수 및 초과 스크롤을 `[0, max(0, content - view/zoom)]`로 clamp), `zoomAt`(고정점 월드 좌표 불변), `worldToScreen` / `screenToWorld`.
3. **2D 가상 캔버스 아이템 및 클리핑**
   - 균일 셀 공간 해시 그리드(`spatial_cell_size`)로 10,000개 2D 아이템 중 가시 셀(`visited_cells`)만 순회.
   - `visible == false` 숨김 아이템은 `realizeItems` materialization 및 `hitTestItem`에서 완전히 제외(`skipped_hidden` 계측).
   - `buildClippedCommands(region, overscan_px)`로 `PushClip`/`FillRect`/`PopClip` 명령을 생성해 `MockRenderer` 리플레이 시 모든 draw의 `visible_bounds`가 `region` 내부에 엄격히 클리핑됨을 검증.

## 2. 검증 결과 (2026-11-30)

- **Windows MSVC Release (`out/p13-02-win`)**:
  - `ctest --test-dir out/p13-02-win --output-on-failure -R "^core_"`: **44/44 PASS** (`core_virtual_canvas_contracts` 100k 행 + 10k 캔버스 아이템 포함)
  - Core 설치(`out/p12-18-win-install`) + `tests/core-consumer` (`out/p12-18-win-consumer/core_consumer.exe`): **PASS** (exit 0)
- **Linux GCC 13.3 Docker (`graphicsui-linux-host-validation:20261129`, `--network none`)**:
  - Release (`-O2 -DNDEBUG`): `core_virtual_canvas_contracts` + `core_node_graph_contracts` **2/2 PASS**, Core 설치 + `core_consumer` **PASS**
  - ASan+UBSan+LSan (`Debug`, `-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer`): **2/2 PASS** (`core_virtual_canvas_contracts` 0.02s, 메모리/UB 오류 0)

## 3. 범위 한계 (P12-10 잔여 항목)

- 본 작업은 CPU/portable `GraphicsUI::Core` 가상화·클리핑·히트 오라클 검증이며, 실제 GPU/네이티브 스크롤 픽셀 오라클 검증은 `P12-10`에서 수행한다.

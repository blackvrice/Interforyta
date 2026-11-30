# P12-17: Core NodeGraph 공개 라이브러리 Portable 계약

- **작업 ID**: `P12-17` (`P12-09`의 OS·GPU·도메인 독립 `GraphicsUI::Core` 선행 계약 분리)
- **대상 계층**: `GraphicsUI::Core` (OS·GPU·외부 UI 프레임워크·게임 에디터 도메인 의존성 없음)
- **원래 작업 보존**: `P12-09`는 `planned` 상태를 유지하며, `P12-04` 네이티브 드래그&드롭 및 게임 에디터 뷰 통합 수용 기준을 그대로 보존한다.

## 1. 구현 범위

### 공개 헤더 및 구현
- [node_graph.hpp](file:///D:/source/GraphicsUI/include/graphics-ui/core/node_graph.hpp)
- [node_graph.cpp](file:///D:/source/GraphicsUI/src/core/node_graph.cpp)
- [core_node_graph_tests.cpp](file:///D:/source/GraphicsUI/tests/core_node_graph_tests.cpp)
- [tests/core-consumer/main.cpp](file:///D:/source/GraphicsUI/tests/core-consumer/main.cpp)

### 핵심 계약 (`NodeGraphModel`)
1. **노드·포트·엣지 정합성**
   - `addNode` / `removeNode` / `moveNode` / `addEdge` / `removeEdge`.
   - `id == 0`, 중복 `node_id`/`port_id`/`edge_id`, 잘못된 UTF-8, 음수 크기 거부.
   - `dangling node`/`dangling port` (`stale_handle`), `self-loop`, 잘못된 방향(`input->output`, `output->output`, `input->input`), 포트 `type_tag` 불일치, 중복 엣지, `max_connections` 초과 거부(기존 상태 및 `revision` 불변).
   - `removeNode` 시 연결된 모든 `incident_edges` 원자적 정리(dangling edge 0).
2. **공간 인덱스 및 10k/19,800 스케일 뷰포트 컬링**
   - 균일 셀 공간 해시 그리드(`spatial_cell_size`, 기본 256.0)로 `visibleFrame(region)`가 가시 셀(`visited_cells`)만 순회.
   - `P9-05` 기준선과 동일한 100×100 격자 토폴로지(**10,000 노드 / 19,800 엣지**)에서 1280×720 뷰포트 컬링, `hitTestNode`(상위 `z_order` 우선), `hitTestPort`(화면 픽셀 반경 기준) 검증.
3. **뷰포트 변환 및 다중 선택**
   - `worldToScreen` / `screenToWorld`, `panBy` / `panTo`, `zoomAt`(고정점 월드 좌표 불변).
   - `selectNode` (`replace`/`add`/`toggle`), `selectInRect`, `clearSelection`, `moveSelectedNodes`(공간 인덱스 즉시 갱신).
4. **버전형 바이너리 스냅샷 (`GNGR` v1)**
   - `save()` / `restore()`: 손상/잘림/dangling port/중복 ID 스냅샷 거부 시 기존 상태 및 `revision` 불변.

## 2. 검증 결과 (2026-11-30)

- **Windows MSVC Release (`out/p13-02-win`)**:
  - `ctest --test-dir out/p13-02-win --output-on-failure -R "^core_"`: **43/43 PASS** (`core_node_graph_contracts` 10k/19,800 워크로드 포함)
  - Core 설치(`out/p12-17-win-install`) + `tests/core-consumer` (`out/p12-17-win-consumer/core_consumer.exe`): **PASS** (exit 0)
- **Linux GCC 13.3 Docker (`graphicsui-linux-host-validation:20261129`, `--network none`)**:
  - Release (`-O2 -DNDEBUG`): `core_node_graph_contracts` + `core_splitter_tabs_contracts` **2/2 PASS**, Core 설치 + `core_consumer` **PASS**
  - ASan+UBSan+LSan (`Debug`, `-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer`): **2/2 PASS** (`core_node_graph_contracts` 0.26s, 메모리/UB 오류 0)

## 3. 범위 한계 (P12-09 잔여 항목)

- 본 작업은 CPU/portable `GraphicsUI::Core` `NodeGraphModel` 계약 및 10k/19,800 스케일·외부 CMake 소비자 검증이며, 실제 게임 에디터 UI/네이티브 드래그&드롭(`P12-04`) 연동은 `P12-09`에서 수행한다.

# P12-16: Core Splitter / TabControl Portable 계약

- **작업 ID**: `P12-16` (`P12-08`의 OS/GPU 독립 `GraphicsUI::Core` 선행 계약 분리)
- **대상 계층**: `GraphicsUI::Core` (OS·GPU·외부 UI 프레임워크 의존성 없음)
- **원래 작업 보존**: `P12-08`은 `planned` 상태를 유지하며, 실제 네이티브 창 리사이즈 및 멀티 DPI 렌더링 스크린샷 수용 기준을 그대로 보존한다.

## 1. 구현 범위

### 공개 헤더 및 구현
- [splitter_tabs.hpp](file:///D:/source/GraphicsUI/include/graphics-ui/core/splitter_tabs.hpp)
- [splitter_tabs.cpp](file:///D:/source/GraphicsUI/src/core/splitter_tabs.cpp)
- [core_splitter_tabs_tests.cpp](file:///D:/source/GraphicsUI/tests/core_splitter_tabs_tests.cpp)
- [tests/core-consumer/main.cpp](file:///D:/source/GraphicsUI/tests/core-consumer/main.cpp)

### 핵심 계약
1. **`SplitterModel`**
   - 가로(`horizontal`) / 세로(`vertical`) 분할, `min_size` / `max_size` 제약 분배(water-filling), 가용 공간 부족 시 비례 축소, 핸들 rect 생성.
   - `collapsible` 패널 접기/펼치기(`setCollapsed`), 비접힘 패널·존재하지 않는 `pane_id` 거부(`invalid_argument` / `stale_handle`).
   - 포인터 드래그(`dragHandle`) 및 키보드 방향키 리사이즈(`handleKey`: 가로 `Left`/`Right`, 세로 `Up`/`Down`): 인접 패널 쌍의 제약(`min_size`/`max_size`)과 다른 패널의 현재 비율을 보존하며 가중치 갱신.
   - 버전형 바이너리 스냅샷(`save()` / `restore()`, magic `GSPL`, version 1): 손상/잘림/중복 `pane_id`/trailing bytes 거부 시 기존 상태 및 `revision` 불변.

2. **`TabControlModel`**
   - 안정 `TabId`(0·중복 거부), UTF-8 제목 검증, `pinned` 탭 선행 배치 불변식 유지.
   - `selectTab`, `setDirty`, `setPinned`, `reorderTab`(pinned/unpinned 그룹 경계 내 자동 clamp).
   - `requestCloseTab(id, guard)`: `closable == false` -> `refused_not_closable`, `CloseGuard` 거부 -> `refused_by_guard` (상태 불변), 닫기 성공 시 활성 탭을 오른쪽/왼쪽 이웃으로 자동 복구.
   - 키보드 탐색(`handleKey`): `Ctrl+Tab`, `Ctrl+Shift+Tab`, `Left`/`Right`, `Home`/`End`, `Ctrl+W` (`close_requested_tab`).
   - 버전형 바이너리 스냅샷(`save()` / `restore()`, magic `GTAB`, version 1): 손상/잘림/pinned 순서 위반/누락 `active_tab` 거부 시 기존 상태 불변.

## 2. 검증 결과 (2026-11-30)

- **Windows MSVC Release (`out/p13-02-win`)**:
  - `ctest --test-dir out/p13-02-win --output-on-failure -R "^core_"`: **42/42 PASS** (`core_splitter_tabs_contracts` 포함)
  - `cmake --install out/p13-02-win --prefix out/p12-16-win-install --component Core` + `tests/core-consumer` (`out/p12-16-win-consumer/core_consumer.exe`): **PASS** (exit 0)
- **Linux GCC 13.3 Docker (`graphicsui-linux-host-validation:20261129`, `--network none`)**:
  - Release (`-O2 -DNDEBUG`): `core_splitter_tabs_contracts` + `core_property_grid_contracts` **2/2 PASS**, Core 설치 + `core_consumer` **PASS**
  - ASan+UBSan+LSan (`Debug`, `-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer`): **2/2 PASS** (메모리/UB 오류 없음)

## 3. 범위 한계 (P12-08 잔여 항목)

- 본 작업은 CPU/portable `GraphicsUI::Core` 모델·계약 검증이며, 실제 OS 네이티브 창에서의 드래그 커서·리사이즈 애니메이션·실제 GPU 스크린샷 검증은 `P12-08`에서 수행한다.

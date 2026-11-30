# P12-19: Core Toolbar / StatusBar / Ribbon & Shared CommandRegistry Portable 계약

- **작업 ID**: `P12-19` (`P12-02`의 OS·GPU 독립 `GraphicsUI::Core` 선행 계약 분리)
- **대상 계층**: `GraphicsUI::Core` (OS·GPU·외부 UI 프레임워크 의존성 없음)
- **원래 작업 보존**: `P12-02`는 `planned` 상태를 유지하며, `P12-01` 네이티브 오버레이/팝업 통합 및 스냅샷 수용 기준을 그대로 보존한다.

## 1. 구현 범위

### 공개 헤더 및 구현
- [command_bars.hpp](file:///D:/source/GraphicsUI/include/graphics-ui/core/command_bars.hpp)
- [command_bars.cpp](file:///D:/source/GraphicsUI/src/core/command_bars.cpp)
- [core_command_bars_tests.cpp](file:///D:/source/GraphicsUI/tests/core_command_bars_tests.cpp)
- [tests/core-consumer/main.cpp](file:///D:/source/GraphicsUI/tests/core-consumer/main.cpp)

### 핵심 계약
1. **`CommandRegistry` (공유 커맨드 상태 저장소)**
   - `registerCommand`, `setEnabled`, `setChecked`, `setLabel`, `invoke`, `dispatchShortcut`.
   - `id == 0`/중복 ID/비checkable의 `checked=true`/잘못된 UTF-8 거부; 비활성 커맨드의 `invoke` 및 `dispatchShortcut` 무시(콜백 미호출).
2. **`ToolbarModel`**
   - 공유 `CommandRegistry` 상태(`enabled`/`checked`/`label`)를 반영해 배치.
   - 좁은 창에서 넘치는 항목을 `overflow_commands`로 이동하고 `overflow_button_bounds` 배치(끝 separator 자동 정리).
   - 키보드 `Left`/`Right`로 비활성 항목을 건너뛰어 포커스 이동, `Enter`/`Space`로 실행.
3. **`StatusBarModel`**
   - 좌/우 정렬 세그먼트 배치 및 좁은 창에서 낮은 `priority` 세그먼트부터 `hidden_segments`로 숨김/축약.
   - `setSegmentText` UTF-8 검증 및 없는 ID `stale_handle` 거부.
4. **`RibbonModel`**
   - 다중 탭·그룹 배치; 좁은 창에서 오른쪽 그룹부터 `collapsed = true`로 축소하고 추가 부족 시 `overflow_groups`로 이동.
   - 키보드 `Left`/`Right` 탭 전환 및 공유 `CommandRegistry` 단축키 디스패치.

## 2. 검증 결과 (2026-11-30)

- **Windows MSVC Release (`out/p13-02-win`)**:
  - `ctest --test-dir out/p13-02-win --output-on-failure -R "^core_"`: **47/47 PASS** (`core_command_bars_contracts` 포함)
  - Core 설치(`out/p12-19-win-install`) + `tests/core-consumer` (`out/p12-19-win-consumer/core_consumer.exe`): **PASS** (exit 0)
- **Linux GCC 13.3 Docker (`graphicsui-linux-host-validation:20261129`, `--network none`)**:
  - Release (`-O2 -DNDEBUG`): `core_command_bars_contracts` + `core_overlay_contracts` **2/2 PASS**, Core 설치 + `core_consumer` **PASS**
  - ASan+UBSan+LSan (`Debug`, `-O0 -g -fsanitize=address,undefined -fno-omit-frame-pointer`; `-O1`은 기존 `layout.cpp` GCC 13.3 ICE 회피): **2/2 PASS** (메모리/UB 오류 0)

## 3. 범위 한계 (P12-02 잔여 항목)

- 본 작업은 CPU/portable `GraphicsUI::Core` 모델·계약 검증이며, `P12-01` 네이티브 오버레이/팝업 연동 및 실제 렌더링 스냅샷은 `P12-02`에서 수행한다.

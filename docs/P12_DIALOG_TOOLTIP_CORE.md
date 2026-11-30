# P12-20: Core Modal / Dialog / Tooltip Portable 계약

- **작업 ID**: `P12-20` (`P12-03`의 OS·GPU 독립 `GraphicsUI::Core` 선행 계약 분리)
- **대상 계층**: `GraphicsUI::Core` (OS·GPU·외부 UI 프레임워크 의존성 없음)
- **원래 작업 보존**: `P12-03`은 `planned` 상태를 유지하며, `P12-01` 및 실제 네이티브 호스트 다이얼로그 수용 기준을 그대로 보존한다.

## 1. 구현 범위

### 공개 헤더 및 구현
- [dialog_tooltip.hpp](file:///D:/source/GraphicsUI/include/graphics-ui/core/dialog_tooltip.hpp)
- [dialog_tooltip.cpp](file:///D:/source/GraphicsUI/src/core/dialog_tooltip.cpp)
- [core_dialog_tooltip_tests.cpp](file:///D:/source/GraphicsUI/tests/core_dialog_tooltip_tests.cpp)
- [tests/core-consumer/main.cpp](file:///D:/source/GraphicsUI/tests/core-consumer/main.cpp)

### 핵심 계약
1. **`DialogManager`**
   - 중첩 Modal/Modeless 다이얼로그 스택(`openDialog`/`closeDialog`/`arrange`), 결과 분류(`accepted`/`rejected`/`cancelled`/`closed_by_host`) 및 UTF-8 payload 전달.
   - `hasActiveModal()` / `isInputBlockedFor()`: 최상위 모달 아래 계층(기본 호스트 창 및 하위 다이얼로그)에 대한 키보드·포인터 입력 차단.
   - `Esc` 키 닫기(`close_on_escape`), 바깥 클릭 닫기(`close_on_backdrop`), 마지막 다이얼로그 종료 시 `restore_focus_target` 포커스 복원, 이미 닫힌 다이얼로그 `stale_handle` 거부.
   - **콜백 수명 및 재진입 안전성**: `closeDialog` 시 스택에서 먼저 제거·콜백 move-out 후 호출하여 콜백 내부에서 `openDialog` 재진입 시에도 반복자 무효화/이중 호출 방지.
2. **`TooltipController`**
   - 시간 기반 상태 머신(`hidden` -> `pending_show` -> `visible` -> `pending_hide` -> `hidden`, `show_delay_ms`/`hide_delay_ms`).
   - **Non-interactive 불변식**: `isInteractive() == false`, `TooltipFrame::interactive == false`.
   - **앵커 배치**: 앵커 하단 우선 배치, 뷰포트 하단 초과 시 상단 자동 반전(`flipped_above`) 및 좌우 경계 클램프.

## 2. 검증 결과 (2026-11-30)

- **Windows MSVC Release (`out/p13-02-win`)**:
  - `ctest --test-dir out/p13-02-win --output-on-failure -R "^core_"`: **48/48 PASS** (`core_dialog_tooltip_contracts` 포함)
  - Core 설치(`out/p12-20-win-install`) + `tests/core-consumer` (`out/p12-20-win-consumer/core_consumer.exe`): **PASS** (exit 0)
- **Linux GCC 13.3 Docker (`graphicsui-linux-host-validation:20261129`, `--network none`)**:
  - Release (`-O2 -DNDEBUG`): `core_dialog_tooltip_contracts` + `core_command_bars_contracts` **2/2 PASS**, Core 설치 + `core_consumer` **PASS**
  - ASan+UBSan+LSan (`Debug`, `-O0 -g -fsanitize=address,undefined -fno-omit-frame-pointer`): **2/2 PASS** (0.02s, 메모리/UB 오류 0)

## 3. 범위 한계 (P12-03 잔여 항목)

- 본 작업은 CPU/portable `GraphicsUI::Core` 모델·계약 검증이며, 실제 OS 네이티브 호스트 다이얼로그 연동은 `P12-03`에서 수행한다.

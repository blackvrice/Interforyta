# P12-12 — Core Overlay / Popup · MenuBar · ContextMenu Portable 계약

## 범위 및 분리 사유

`P12-01`(메뉴와 overlay foundation)의 선행 작업인 `P11-11`이 macOS AppKit 및 `P11-18`(libX11) 환경 제약으로 차단되어 있으므로, [AGENTS.md](../AGENTS.md) 규칙 2.4에 따라 OS 독립 `GraphicsUI::Core` 오버레이/메뉴 계층을 독립 ID(`P12-12`)로 분리 구현·검증했다. 네이티브 다중 창 연동 및 클립된 중첩 메뉴 픽셀 오라클 수용은 원래 `P12-01`에 그대로 보존한다.

- 공개 헤더: [overlay.hpp](../include/graphics-ui/core/overlay.hpp)
- 구현: [overlay.cpp](../src/core/overlay.cpp)
- 단위·헤드리스 입력·리플레이 테스트: [core_overlay_tests.cpp](../tests/core_overlay_tests.cpp)
- 설치 Core 소비자 검증: [core-consumer/main.cpp](../tests/core-consumer/main.cpp)

## 핵심 계약

1. **결정적 배치 반전·클램프 (`computeOverlayBounds`):**
   - 드롭다운/컨텍스트 메뉴는 하단 우선 배치 후 뷰포트 하단 초과 시 상단으로 반전, 서브메뉴는 우측 우선 배치 후 우측 초과 시 좌측으로 반전하며, 항상 `[0, viewport.width] × [0, viewport.height]` 내부로 클램프한다.
2. **최상위(Topmost) 라우팅·입력·포커스 스택 (`OverlayManager`):**
   - **바깥 클릭:** 열린 모든 오버레이 바깥 클릭 시 `dismiss_on_outside_click == true`이면 전체 스택을 닫고 저장된 `restore_focus`(`ComponentHandle`)를 반환한다. `modal`처럼 `dismiss_on_outside_click == false`인 경우 이벤트만 소비(차단)한다.
   - **Esc 계층 닫기:** 최상위 오버레이 한 단계만 닫는다(열린 서브메뉴 우선 닫기 → 부모 메뉴 닫기 및 포커스 복원).
   - **키보드·포인터 탐색:** `Up`/`Down`은 비활성 항목·구분선을 건너뛰며 순환 탐색하고, `Right`/`Left`는 서브메뉴 열기/닫기 및 `MenuBar` 메뉴 간 전환(`saved_focus` 보존)을 처리한다. `Enter`/`Space` 또는 포인터 클릭은 활성 항목의 `command_id`를 실행하고 스택을 닫으며 포커스를 복원한다.
   - **단축키 (`matchShortcut`):** 활성 항목의 `KeyChord`만 매칭하며 비활성 항목의 단축키는 무시한다.
   - **수명 검증:** 이미 닫혔거나 존재하지 않는 `OverlayId`에 대한 `closeOverlay()`는 `ErrorCode::stale_handle`을 반환한다.
3. **Painter Order 및 클립된 디스플레이 리스트 (`buildDisplayList`):**
   - 최하위 오버레이부터 최상위 오버레이 순서로 `PushClip(viewport)` / `PushClip(layer.bounds)` / `FillRect` / `DrawText` / `PopClip`을 방출해 `MockRenderer` 리플레이 시 최상위 서브메뉴가 항상 마지막에 그려짐을 검증했다.

## 검증 결과 (2026-11-30)

- **Windows 11 MSVC 19.44 Release (`/W4 /permissive-`):** `core_*` **38/38 PASS** (`core_overlay_contracts` 포함, 신규 파일 경고 0), `--install --component Core` + `tests/core-consumer` **1/1 PASS**.
- **Linux Ubuntu 24.04 Docker GCC 13.3 Release (`-O2`):** `core_controls_contracts` / `core_overlay_contracts` **2/2 PASS**, 설치 `core_consumer` **1/1 PASS**.
- **Linux GCC 13.3 ASan+UBSan+LSan (`-O1 -g`):** **2/2 PASS** (메모리 오류·UB·누수 0).

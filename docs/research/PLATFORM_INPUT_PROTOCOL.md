# P2-10 플랫폼 입력·접근성 의미 구조 검증 규약

공통 입력 모델과 Windows 경계를 분리한다. 실험은 숨긴 전용 Windows desktop에서 실행하며 현재 사용자 desktop을 전환하지 않는다.

| 항목 | 통과 조건 |
|---|---|
| 이벤트 | 포인터는 중첩 범위와 상위 clip을 적용해 역순 hit test를 한다. capture → target → bubble 순으로 경로를 반환한다. |
| 포커스 | 키보드는 현재 포커스에 라우팅한다. Tab은 선언 순서를 따르고 숨김·비활성 subtree를 건너뛴다. 역방향·순환·교체·창간 격리를 확인한다. |
| 캡처 | press에 의해 시작된 캡처는 영역 밖 move/release에도 우선한다. release·캡처 탈취·취소·창 포커스 상실·대상 제거에서 해제한다. |
| 조합 입력 | start/update/commit/end/cancel을 독립 처리한다. 조합 문자열은 임시 상태에 보존한다. commit은 유효한 token과 동일한 편집 대상에 한 번만 반영한다. focus/대상 변경 뒤 오래된 token과 잘못된 UTF-16을 거부한다. |
| 접근성 | role/name/value·계층·안정 식별자·bounds·focus·enabled를 snapshot으로 내보낸다. 숨김 subtree는 제외한다. Windows UI Automation은 root와 fragment, 읽기 전용 Value pattern을 질의할 수 있어야 한다. 삭제한 fragment는 available 상태를 잃는다. |

Windows probe는 실제 HWND, WndProc, User32 포커스 및 캡처 전환, WM_GETOBJECT를 통과하는 UI Automation 클라이언트를 검증한다.
IME 회귀는 재현 가능한 `WM_IME_*` 및 Unicode payload로 같은 어댑터 경로를 실행한다. 운영 어댑터의 payload 경로는 IMM32의 `ImmGetCompositionStringW`를 사용한다.
후보창 표시·TSF·물리 키보드와 실제 사용자 IME 세션, 스크린 리더 조작, 다른 OS 어댑터는 제품 검증 범위에서 관리한다.

검사는 독립 native process로 실행한다. 실제 메시지·포커스·캡처·UIA API 결과와 입력 회귀 결과를 JSON으로 기록하고, configure/build 및 전체 회귀 원문에 연결한다.
[Windows IME 메시지](https://learn.microsoft.com/en-us/windows/win32/intl/wm-ime-composition) · [UI Automation provider](https://learn.microsoft.com/en-us/windows/win32/winauto/uiauto-serversideprovider)

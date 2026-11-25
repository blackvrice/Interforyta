# P7-05 Settings의 Windows 접근성

Win32 Settings는 현재 `ComponentTree`, `LayoutFrame`, `StateStore`, `InputDispatcher`에서 접근성 노드를 만든다. 창, 제목, 볼륨, 알림, 언어, 이름, 테마, 저장, 상태 문구를 노출한다. 배치용 행은 탐색 대상에서 제외한다. 각 UI Automation 자식의 런타임 ID는 컴포넌트 세대에서 만들고, 컨트롤 제거 뒤에는 이전 provider가 `UIA_E_ELEMENTNOTAVAILABLE`을 반환한다.

| Settings 컨트롤 | UI Automation 동작 |
|---|---|
| 이름 | `Value`로 UTF-16 조회·변경. `TextInput`의 UTF-8·길이 검증, 값 게시와 실행 취소를 공유한다. |
| 볼륨 | `RangeValue`로 0~100 범위의 정수 값을 읽고 변경한다. |
| 알림·어두운 테마 | `Toggle`로 현재 상태를 읽고 전환한다. |
| 저장 | `Invoke`가 기존 저장 동작을 호출한다. 빈 이름으로 저장이 비활성화되면 실행과 포커스 요청을 거부한다. |
| 언어 | 현재 값을 읽을 수 있다. 언어 목록의 열기와 옵션 선택은 Settings 키보드 입력을 사용한다. |

`WM_GETOBJECT`가 `IRawElementProviderFragmentRoot`를 반환한다. UI Automation 조회는 불변 스냅샷을 사용한다. 값 변경과 포커스 요청은 메시지로 창의 소유 스레드에 전달하고 현재 컴포넌트 세대를 다시 확인한다. 알림은 처리된 변경을 창 메시지로 게시한 뒤 보낸다. 이름, 활성·포커스 가능·포커스 상태, 화면 밖 상태, 편집·토글·범위 값, 저장 실행과 자식 구조 변경을 전달한다. 화면 좌표는 클라이언트 영역에 잘린 레이아웃을 창의 DPI로 변환한다. [Microsoft Win32 UI Automation provider](https://learn.microsoft.com/en-us/windows/win32/winauto/uiauto-serversideprovider) · [속성 변경 이벤트](https://learn.microsoft.com/en-us/windows/win32/api/uiautomationcoreapi/nf-uiautomationcoreapi-uiaraiseautomationpropertychangedevent)

## 검증 결과

- Windows x64 Release 62개, 설치 소비자 1개와 예제 15개, AddressSanitizer 7개, SDK·WARP 회귀 8개가 통과했다.
- 별도 Win32 데스크톱의 UI Automation 클라이언트에서 역할·값·좌표·포커스 조회, 값 쓰기와 오류 거부, 토글·저장 동작, 이름 변경과 저장 실행 알림을 검증했다. 저장 버튼 재삽입 뒤 이전 provider의 실행을 거부하고 새 런타임 ID를 확인했다. [원자료와 범위](../benchmarks/results/phase7/2026-11-25/windows-accessibility-01/summary.json)

## 재현

Windows에서 고정 GraphicsSDK와 `BUILD_TESTING=ON`, `GUI_BUILD_SDK_ADAPTER=ON`, `GUI_BUILD_CORE_EXAMPLES=ON`으로 구성한 뒤 실행한다. [SDK 구성과 빌드](SDK_RENDERER.md)

```powershell
cmake --build build --config Release --target gui_core_settings gui_sdk_settings
ctest --test-dir build -C Release -R '^(core_settings_accessibility_contracts|sdk_settings_accessibility)$' --output-on-failure
```

`sdk_settings_accessibility`는 다른 데스크톱을 생성하고 그 위에서 Settings 창과 별도의 UI Automation 클라이언트 스레드를 실행한다. 사용자의 전경을 전환할 필요가 없다. 이름 변경과 저장 실행 알림은 실제 COM 이벤트 구독으로 확인한다. 테스트 클라이언트는 `AutoSetFocus`를 끄고 값 변경과 명시적 포커스 이동을 각각 검사한다. Windows 클라이언트는 이 옵션의 기본값으로 패턴 동작 전에 대상에 포커스를 줄 수 있다. [Microsoft AutoSetFocus 규약](https://learn.microsoft.com/en-us/windows/win32/api/uiautomationclient/nf-uiautomationclient-iuiautomation2-put_autosetfocus)

실제 스크린 리더 확인에는 일반 모드의 `gui_sdk_settings` 창을 사용한다. Tab과 Shift+Tab으로 이동하면서 Name의 이름과 값, Volume의 범위, 체크박스 상태를 듣고, 빈 이름에서 Save 비활성 안내를 확인한다. 이 수용 결과와 Linux·macOS 접근성 어댑터 검증은 로드맵에서 추적한다. [P7-05 상세 상태](ROADMAP_STATUS.md#p7-05)

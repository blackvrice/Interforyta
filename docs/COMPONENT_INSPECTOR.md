# P8-01 컴포넌트 인스펙터

인스펙터는 실행 중인 `ComponentTree`에서 계층과 세대 ID, 키, 타입, 가시성을 읽는다. `LayoutFrame`을 함께 공급하면 배치 사각형, 조상에 의해 잘린 히트 영역과 overflow도 보여준다. 좌표로 고를 때는 화면 호스트의 `LayoutFrame::hitTest()`와 같은 규칙을 사용한다.

## Settings에서 사용

- Windows에서는 `gui_sdk_settings`를 일반 모드로 실행한 뒤 `F12`를 누른다. 소유 창의 포커스를 유지하는 인스펙터 패널이 열린다. 패널이 열린 동안 Settings 컨트롤을 `Ctrl+클릭`하면 선택된 노드의 정보를 본다. `Ctrl+클릭`은 Settings의 값 변경이나 저장 동작을 실행하지 않는다. [Win32 비활성 창 스타일](https://learn.microsoft.com/en-us/windows/win32/winmsg/extended-window-styles)
- 콘솔에서는 `gui_core_inspector`를 실행한다. `tree`로 계층을 보고, `select <세대 ID>` 또는 `pick <x> <y>`로 노드를 고른다. `resize <너비> <높이>`는 배치와 잘린 히트 영역을 갱신한다.
- 콘솔의 `remove-save`와 `restore-save`는 예제의 실제 Settings 트리에서 Save를 제거하고 다시 마운트한다. 제거 시 선택이 해제되며 새 Save에는 다른 세대 ID가 지정된다.

## Core 계약

`ComponentInspector::refresh()`는 트리의 소유 스레드에서 호출한다. 캡처한 데이터와 배치 프레임은 인스펙터가 소유한다. 반환한 span과 포인터는 해당 인스펙터의 다음 성공 갱신 또는 파괴 전까지 유효하다. 과거 프레임을 보존하려면 인스펙터를 값으로 복사한다. 읽기와 갱신은 호출자가 직렬화한다.

선택은 전체 `ComponentHandle`을 사용한다. 숨긴 노드는 트리에 남아 있으므로 직접 선택할 수 있고, 히트 영역은 제공되지 않는다. 제거한 세대는 다음 유효한 캡처에서 선택을 잃는다. 같은 키의 재삽입도 새 세대다. 다른 트리 또는 다른 트리 개정의 배치는 거부하며, 실패한 갱신은 직전 캡처와 선택을 보존한다. 동일 트리 개정에서 창 크기만 바뀌어도 배치 갱신을 반영한다.

## 검증

`BUILD_TESTING=ON`으로 구성한 뒤 실행한다. Windows 패널 검증 대상에는 `GUI_BUILD_SDK_ADAPTER=ON`과 `GUI_BUILD_CORE_EXAMPLES=ON`도 필요하다.

```powershell
cmake --build build --config Release --target gui_core_inspector
ctest --test-dir build -C Release -R '^core_inspector_contracts$' --no-tests=error --output-on-failure
cmake --build build --config Release --target gui_sdk_settings
ctest --test-dir build -C Release -R '^sdk_settings_inspector$' --no-tests=error --output-on-failure
```

Core 테스트는 Settings의 실제 트리와 배치에서 히트 선택, 클립, 제거·재삽입을 확인한다. 별도 트리로 상위 노드 숨김, 수명 종료 뒤 값 복사 유지와 잘못된 스레드 호출의 거부를 확인한다. Windows 테스트는 격리 데스크톱의 네이티브 패널에서 보고서와 선택 갱신, 포커스 유지, 패널 닫기와 재열기를 검증한다.

Windows Release 63개, 설치 소비자 1개와 설치 예제 16개, AddressSanitizer 8개, SDK·Settings 회귀 11개를 통과했다. 콘솔 실행에서 Save 세대 10을 선택하고 제거했다. 세대 10의 선택이 거부됐고 재삽입된 Save는 세대 11로 표시됐다. [검증 원자료와 콘솔 기록](../benchmarks/results/phase8/2026-11-25/component-inspector-01/summary.json)

macOS 러너의 표준 라이브러리 환경에 맞춰 스레드 위반 검사는 `std::thread`로 실행한다. [최초 CI 진단과 수정 후 Windows 재검증](../benchmarks/results/phase8/2026-11-25/component-inspector-02/summary.json)

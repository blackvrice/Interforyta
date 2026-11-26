# P9-01 Dock·레이아웃 저장

`GraphicsUI::Core`의 `<graphics-ui/core/docking.hpp>`는 가로·세로 분할, 탭 그룹과 활성 패널, 분리 창 배치 및 포커스를 관리한다. Dock 예제는 Scene·Viewport·Inspector·Console을 가진 독립 작업 공간이다.

## 실행

```powershell
cmake -S . -B out/docking -DGUI_BUILD_CORE_EXAMPLES=ON -DBUILD_TESTING=ON
cmake --build out/docking --config Release --target gui_core_docking_tests gui_docking_demo gui_docking_win32
ctest --test-dir out/docking -C Release -R '^(core_docking|docking_(demo|win32))_contracts$' --no-tests=error --output-on-failure
& ./out/docking/examples/docking/Release/gui_docking_win32.exe --layout "$PWD/out/docking/workspace.layout"
```

Windows 예제에서 탭 가장자리로 끌면 탭 순서를 바꾸고, 패널 내용의 가장자리로 끌면 새 분할을 만든다. 중앙으로 놓으면 다른 탭 그룹에 합류한다. 메인 창 밖으로 탭을 끌면 분리 창을 만들고, 분리 창의 탭을 메인 창으로 끌거나 분리 창을 닫으면 재도킹한다. 분할선을 드래그하는 동안 가이드를 표시하고 버튼을 놓을 때 배치를 적용한다. Esc와 캡처 손실은 진행 중인 드래그를 취소한다.

Tab과 Shift+Tab은 도킹된 탭을 순회한다. `--layout`으로 지정한 파일은 시작 시 읽으며 F2로 저장하고 F5로 복원한다. 저장은 같은 폴더에서 만든 임시 파일을 완성한 뒤 교체한다.

## Core 계약

앱은 비어 있지 않은 고유 `DockPaneId` 목록을 `DockLayout::create()`에 전달한다. 순서대로 하나의 탭 그룹이 생긴다. `dock()`으로 기준 탭의 앞·뒤 또는 그룹의 가로·세로 가장자리로 패널을 옮긴다. 빈 메인 작업 공간에는 0을 대상으로 새 탭 그룹을 만들 수 있다. `undock()`은 한 패널을 분리하고 `moveFloating()`은 그 창의 위치와 크기를 갱신한다. 빈 그룹은 합쳐지고, 활성 탭이 빠지면 인접 탭을 활성화한다. 포커스는 안정 ID로 유지한다.

`arrange()`는 논리 좌표의 그룹·탭·분할선·분리 창 상태를 반환한다. 축소 시 분할선과 남은 영역을 나누며, 공간이 부족하면 하위 그룹의 최소 크기 비율로 축소한다. 분할 토큰은 작업 공간과 개정에 연결되어 `resize()`에서 다른 작업 공간의 토큰 또는 이전 개정의 토큰을 거부한다. API는 생성 스레드에서 호출한다.

`save()`는 파일 I/O와 독립적인 바이트를 반환한다. 버전 1은 `GUIDOCK`과 버전 바이트, 부모 우선 분할·탭 레코드, 분리 창 목록, 활성 포커스, 앞선 전체 바이트의 SHA-256을 저장한다. 정수는 리틀 엔디언이고 분할 비율은 10,000분율이다. `restore()`는 원래 등록한 패널이 정확히 한 번씩 있고, 활성 탭·포커스·창 크기가 유효한지 확인한 뒤 게시한다. 최대 패널 128개, 깊이 32, 바이트 16 KiB를 적용한다.

Win32 호스트는 분리 창의 좌표를 메인 클라이언트의 화면 원점 기준으로 저장하고, 크기는 분리 창 자체 DPI의 논리 단위로 저장한다. 창이 움직이면 화면 위치를 현재 기준으로 다시 변환한다. DPI 변경에서는 Windows가 전달한 외곽 크기를 적용한 뒤 논리 좌표를 다시 계산한다. [WM_DPICHANGED 계약](https://learn.microsoft.com/en-us/windows/win32/hidpi/wm-dpichanged)

## 검증 범위

플랫폼 독립 데모에서 가로·세로 분할, 탭 재정렬, 취소, 분리된 레이아웃의 복원과 재도킹을 확인했다. Windows 자동 검증은 숨긴 실제 HWND에 96·120·192 DPI 메시지와 마우스·키 메시지를 보냈다. 분리 창의 HWND 소유 관계, 실제 위치 변경, 다른 DPI에서 논리 크기 유지, 파일 저장·복원, 손상 파일 거부 및 재도킹을 확인했다. 물리 모니터 간 이동과 사용자의 실제 마우스 캡처 관찰은 P7-06 실기 범위에 남아 있다.

2026-11-26 Windows x64 Release 직렬 회귀 84/84, AddressSanitizer 5/5, 설치 Core의 독립 데모 2/2가 통과했다. 원본 빌드와 설치 데모가 같은 레이아웃 바이트를 저장했다. [검증 결과와 저장 샘플](../benchmarks/results/phase9/2026-11-26/dock-layout-01/manifest.json)

# P7-06 Windows 다중 창·DPI·텍스트 전송

Win32 Settings는 각 HWND에 별도의 Settings 모델, 입력 디스패처, IME 세션, D3D12 렌더러, swapchain, UI Automation provider와 OLE 드롭 대상을 연결한다. `Ctrl+N`은 새 Settings 창을 연다. `--multi-window`를 지정하면 두 창으로 시작한다. 창을 닫으면 해당 창의 드롭 등록과 입력 세션을 해제하고 표면을 분리한다. 남은 창은 계속 입력과 렌더링을 처리한다.

Per-Monitor DPI Awareness V2를 사용한다. 새 창은 해당 모니터에서 초기 논리 클라이언트 크기를 유지한다. `WM_DPICHANGED`는 제안된 창 크기와 위치를 적용하며, 같은 배율을 렌더링, 포인터, 드롭 위치, IME 후보창, UI Automation의 좌표 변환에 사용한다. 다른 창의 배율과 제출은 해당 창의 이벤트까지 유지된다. [Win32 DPI 변경 규약](https://learn.microsoft.com/en-us/windows/win32/hidpi/wm-dpichanged)

이름 필드는 OLE `CF_UNICODETEXT` 복사 드롭을 받아 전체 값을 교체한다. 성공한 드롭은 한 번의 실행 취소로 복원한다. 다른 컨트롤, 이동 전용 소스, 취소된 드래그, 줄바꿈, 손상된 UTF-16 또는 Settings의 길이 한계를 넘는 값은 거부한다. 붙여넣기도 동일한 UTF-16 읽기 및 Settings 검증을 사용한다. 영어 레이블 안에서 히브리어, 한국어, 숫자, 결합 문자와 이모지가 포함된 이름의 값과 그래핌 경계가 유지되는지 확인한다. [Win32 OLE 드롭 대상](https://learn.microsoft.com/en-us/windows/win32/api/oleidl/nn-oleidl-idroptarget) · [윈도우 스테이션별 클립보드](https://learn.microsoft.com/en-us/windows/win32/winstation/window-stations)

**2026-11-29 P11-13 후속:** 실제 SettingsWindows는 하나의 ApplicationHost를 공유하고 각 HWND의 tree/dispatcher·metrics·focus/capture·composition token을 독립적으로 관리한다. WARP/GTX 두 창과 3개 DPI, minimize/restore protocol, stale common session 및 clipboard fixture를 확인했다. [제품 연동](P11_WIN32_SETTINGS_HOST.md). 물리 모니터 이동 및 실제 사용자 clipboard 조건은 그대로다.

## 검증 결과

- Windows x64 Release Core 62개와 SDK·Settings 테스트 10개가 통과했다. 새 WARP 검증에서 100%·125%·200% DPI의 두 swapchain, 창별 프레임 티켓, 캡처 해제, 늦은 IME 결과 거부, OLE 드롭과 창 간 Unicode 편집을 확인했다.
- GTX 1660 SUPER에서 같은 플랫폼 검증을 실행했다. D3D12 검증 오류는 0개였다. [원자료와 검증 범위](../benchmarks/results/phase7/2026-11-25/windows-platform-02/summary.json)
- 각 실물 모니터에 숨긴 Per-Monitor V2 조회창을 하나씩 만들었다. 두 창 모두 96 DPI를 보고해 배율이 다른 실물 모니터 사이의 이동은 실행 조건을 확보하지 못했다. [모니터 DPI 조회 결과](../benchmarks/results/phase7/2026-11-25/windows-platform-01/monitor-dpi.json)

## 실행과 재현

고정 GraphicsSDK와 `GUI_BUILD_SDK_ADAPTER=ON`, `GUI_BUILD_CORE_EXAMPLES=ON`, `BUILD_TESTING=ON`으로 구성한다. [SDK 구성](SDK_RENDERER.md)

```powershell
cmake --build build --config Release --target gui_sdk_settings
ctest --test-dir build -C Release -R '^sdk_settings_warp_platform$' --no-tests=error --output-on-failure
```

- `sdk_settings_warp_platform`은 별도 데스크톱에 두 HWND와 swapchain을 만든다. 100%·125%·200% DPI 메시지를 전달해 제안된 창 사각형이 적용됐는지, readback 크기가 운영체제가 보고한 실제 클라이언트 크기와 일치하는지 각각 검사한다. 픽셀, 프레임 티켓 수명, 포커스·캡처 이전, 등록된 `IDropTarget`도 확인한다. 드롭 데이터는 `IDataObject` fixture에서 공급한다.
- 같은 테스트는 메모리에 둔 UTF-16 데이터로 창 간 복사·붙여넣기와 수신 창의 입력 세션을 검사한다. 별도 윈도우 스테이션은 이름 지정에 필요한 권한이 없었고, 이름 생략 시 이미 존재하는 스테이션이 반환될 조건이었다. 활성 시스템 클립보드를 사용한 테스트는 대기 상태다. [Windows 윈도우 스테이션 생성 규약](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-createwindowstationw)
- `gui_sdk_settings --verify-platform --validation`은 플랫폼 검사를 물리 GPU의 D3D12 검증과 함께 실행한다. `gui_sdk_settings --multi-window`로 일반 창 두 개를 열 수 있다.

P7-06 완료에는 서로 다른 실물 배율의 모니터 사이에서 창을 직접 이동한 결과, 다른 애플리케이션에서 마우스로 드롭한 결과, 시스템 클립보드와 Linux·macOS에서의 동작 확인이 남아 있다. [P7-06 상세 상태](ROADMAP_STATUS.md#p7-06)

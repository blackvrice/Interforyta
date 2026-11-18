# P2-10 플랫폼 입력·접근성 의미 구조 검증 결과

2026-11-18에 Windows 경계 실험을 완료했다. 공통 입력 모델은 노드 트리에서 대상과 이벤트 경로를 결정하고, Win32 어댑터는 메시지를 변환한다. UI Automation provider는 모델에서 게시한 불변 의미 구조를 조회한다. [검증 규약](PLATFORM_INPUT_PROTOCOL.md)

| 범위 | 확인한 결과 |
|---|---|
| 이벤트와 포커스 | 상위 영역에 의해 잘린 hit test, 겹친 노드의 역순 탐색, capture → target → bubble, 현재 포커스로 전달되는 키 이벤트를 검증했다. Tab은 숨김·비활성 노드를 건너뛰며 정방향·역방향으로 순환했다. |
| 포인터 캡처 | 실제 Win32 캡처를 획득하고 창 밖 좌표가 잡힌 대상으로 전달되는 것을 확인했다. release, 다른 HWND의 캡처 탈취, `WM_CANCELMODE`, 캡처 대상 비활성화에서 해제했다. |
| IME와 Unicode | 주입한 `WM_IME_*`와 UTF-16으로 조합 상태와 확정 값을 분리했다. 조합 확정 1회, 늦은 결과 2건 거부, 창 포커스 상실·대상 제거·취소, 손상된 UTF-16과 최대 길이 초과 거부를 확인했다. `WM_CHAR` surrogate pair까지 받아 확정 값은 `초기:한글🙂`이었다. |
| 접근성 의미 구조 | 별도 COM 스레드의 UI Automation 클라이언트가 HWND의 `WM_GETOBJECT`를 통해 root와 자식을 조회했다. 편집기와 버튼의 role/name, 편집기 Value·포커스, 버튼의 잘린 영역, 상위 비활성 상태 상속, 숨김 노드 제외를 확인했다. 같은 ID를 재삽입하면 runtime ID가 바뀌며 기존 편집기 fragment는 사용할 수 없었다. |

Windows 전용 desktop에 창을 띄우고 해당 desktop을 입력 desktop으로 전환하지 않았다. 독립 프로세스 3회에서 공통 6개와 Windows 7개 검증이 매번 통과했다. 각 실행에서 테스트 HWND의 focus 획득 4회, 상실 3회, 캡처 변경 4회, UI Automation root 요청 2회를 관찰했다. Release 전체 CTest 127개와 Python 430개도 통과했다.

## 적용 범위

- Win32 포커스·캡처 전환과 UI Automation은 Windows API로 직접 확인했다. 포인터 좌표·키·IME 이벤트는 메시지를 직접 넣어 재현했다. IMM32 경로는 유휴 상태에서 확정 텍스트가 없음을 확인했으며 실제 한글 조합·후보창·caret 위치·TSF와 물리 키보드 입력은 Phase 7 제품 검증에 남아 있다. [Win32 IME 메시지](https://learn.microsoft.com/en-us/windows/win32/intl/wm-ime-composition) · [Microsoft IME 처리 절차](https://learn.microsoft.com/en-us/windows/desktop/intl/processing-the-wm-ime-composition-message)
- UI Automation은 의미 조회와 읽기 전용 Value를 검증했다. 접근성 액션·이벤트 알림, 실제 스크린 리더, Linux/macOS 입력 및 접근성 어댑터, GraphicsUI 제품 Core 통합은 후속 범위다. [Microsoft UI Automation provider](https://learn.microsoft.com/en-us/windows/win32/winauto/uiauto-serversideprovider) · [WM_GETOBJECT 연결](https://learn.microsoft.com/en-us/windows/win32/winauto/uiauto-howto-expose-serverside-uiautomation-provider)

## 재현과 원시 기록

격리 desktop을 만들 수 있는 Windows 세션에서 실행한다. CMake 옵션을 켜면 전용 실행 파일과 CTest 검사가 추가된다.

```powershell
cmake -S . -B out/platform-input-review -G "Visual Studio 17 2022" -A x64 -DBUILD_TESTING=ON -DGUI_BUILD_PLATFORM_INPUT_STUDY=ON
cmake --build out/platform-input-review --config Release --target gui_platform_input_study
ctest --test-dir out/platform-input-review -C Release -R '^platform_input_native_contracts$' --output-on-failure
```

실행 결과는 빌드 대상·소스 커밋과 SHA-256으로 연결했다. [감사 인덱스](../../benchmarks/results/authoring-prototypes/2026-11-18/platform-input-01/audit.json) · [독립 실행 1](../../benchmarks/results/authoring-prototypes/2026-11-18/platform-input-01/native-01.json) · [독립 실행 2](../../benchmarks/results/authoring-prototypes/2026-11-18/platform-input-01/native-02.json) · [독립 실행 3](../../benchmarks/results/authoring-prototypes/2026-11-18/platform-input-01/native-03.json) · [전체 회귀 원문](../../benchmarks/results/authoring-prototypes/2026-11-18/platform-input-01/contracts.json)

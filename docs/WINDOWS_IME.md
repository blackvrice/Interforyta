# Windows Settings IME 조합

`gui_sdk_settings`의 이름 입력에서 Win32 IMM32 조합을 사용한다. `WM_IME_STARTCOMPOSITION`은 현재 TextInput 포커스 세션과 선택 범위를 잡는다. `GCS_COMPSTR`과 `GCS_CURSORPOS`는 밑줄과 캐럿을 포함한 화면 미리보기를 갱신한다. 원본 값과 실행 취소 이력은 `GCS_RESULTSTR`이 현재 세션의 범위에 게시될 때 바뀐다. 그림은 입력 컨트롤에 클립된다. [Win32 조합 메시지](https://learn.microsoft.com/en-us/windows/win32/intl/wm-ime-composition) · [IMM32 문자열 조회](https://learn.microsoft.com/en-us/windows/win32/api/imm/nf-imm-immgetcompositionstringw)

후보 목록이 열리거나 DPI가 바뀌면 DirectWrite 캐럿의 논리 사각형을 클라이언트 픽셀로 변환한다. 조합 창의 기본 표시는 비활성화하고 OS 후보 목록에는 캐럿을 가리지 않는 사각형을 전달한다. 포인터를 누르거나 포커스가 떠나면 조합을 취소한다. 이미 종료한 세션의 결과는 거부한다. 종료 메시지 직후 큐에 확정 결과가 있는 순서는 같은 세션에 한해 처리한다. [Win32 IME 표시 제어](https://learn.microsoft.com/en-us/windows/win32/intl/wm-ime-setcontext) · [후보창 배치](https://learn.microsoft.com/en-us/windows/win32/api/imm/nf-imm-immsetcandidatewindow) · [한국어 IME 메시지 순서 관측](https://chromium.googlesource.com/chromium/src/+/636e4e8cc471856b0a2aa1fe992b0ceddcbd4ca6/ui/base/ime/input_method_win_imm32.cc)

**2026-11-29 P11-13 후속:** 실제 Settings 제품의 IMM32 GCS_COMPSTR/CURSORPOS/RESULTSTR를 공통 Host의 UTF-8 composition token 계약에 연결했다. 결합 결과+새 preedit에서 token 갱신 및 stale 거부, 원래 undo/픽셀/candidate geometry의 WARP/GTX validation-on 회귀를 확인했다. [제품 연동](P11_WIN32_SETTINGS_HOST.md). 아래 초기 실행 증거와 실제 IME 미완료 조건은 유지한다.

## 검증 범위

숨긴 창의 제품 메시지 경로에 한국어·일본어·중국어 데이터를 주입했다. 조합 미리보기, UTF-16 커서, 확정 1회와 실행 취소, 종료 뒤 큐에 있는 결과, 잘못된 문자열과 포커스·선택 변경 뒤의 결과 거부를 검사했다. DPI 100%·125%·200%의 후보창 사각형과 D3D12 화면 밖 픽셀을 비교했다. 숨긴 창의 IMM 컨텍스트에 입력한 후보창 사각형도 같은 값으로 읽혔다. [자동 실행 원자료](../benchmarks/results/phase7/2026-11-25/windows-imm32-bridge-01/summary.json)

전체 로드맵 항목은 **실제 IME 확인 대기** 상태다. 자동 실행에서 확인한 로드 레이아웃은 한국어 IMM뿐이었다. 세 언어의 실제 키 입력과 OS 후보창 표시는 별도 실기 판정에 해당한다. [P7-03 상태](ROADMAP_STATUS.md#p7-03)

## 재현

고정 GraphicsSDK 입력이 준비된 Windows에서 구성하고 실행한다. [GraphicsSDK 호환성 설정](GRAPHICSSDK_COMPATIBILITY.md)

```powershell
$imeBuild = 'out/settings-ime'
cmake -S . -B $imeBuild -DBUILD_TESTING=ON -DGUI_BUILD_CORE_EXAMPLES=ON -DGUI_BUILD_SDK_ADAPTER=ON
cmake --build $imeBuild --config Release --target gui_sdk_settings
ctest --test-dir $imeBuild -C Release -R '^sdk_settings_warp_ime$' --no-tests=error --output-on-failure
```

실기에서는 `gui_sdk_settings`를 인자 없이 열고 이름 필드를 선택한다. 각 Windows 입력기에서 `한글`, `日本語`, `中文`을 만든다. 조합 중 밑줄과 캐럿, Space/Enter로 후보 확정과 중복 없는 삽입, Escape 및 포커스 이동 후 취소를 확인한다. 후보 목록이 열리는 입력기는 모니터 배율을 바꾼 상태에서 후보창이 현재 캐럿을 따라가는지도 확인한다. 한국어는 조합 중 Space로 확정하는 순서도 확인한다.

# P7-04 Linux·macOS 텍스트 입력

Settings 이름 필드의 선택형 네이티브 예제는 Linux의 GTK4와 macOS의 AppKit 입력 시스템을 Core `TextInput`과 연결한다. 조합 중에는 이름 필드에 미리보기를 표시하고, 입력기가 결과를 확정하면 Settings의 StateStore에 한 번 반영한다. 모든 확정 편집은 그래핌 경계를 검증한다. 명시적 범위를 교체한 뒤 실행을 취소하면 편집 직전의 값과 선택을 복원한다.

- Linux에서 사용자 입력기는 `GtkIMMulticontext`로 연결된다. GTK preedit 커서의 문자 인덱스를 UTF-8 바이트로 변환하고, 주변 텍스트 조회에는 선택의 anchor와 caret을 바이트 단위로 제공한다. 주변 텍스트 삭제가 그래핌을 분할할 경우 거부한다. Pango 캐럿의 위젯 좌표를 GTK 입력기에 전달한다. [GTK IMContext](https://docs.gtk.org/gtk4/class.IMContext.html) · [GTK의 주변 텍스트 선택](https://docs.gtk.org/gtk4/method.IMContext.set_surrounding_with_selection.html)
- macOS에서 이름 필드는 `NSTextInputClient`를 구현한다. AppKit의 UTF-16 범위를 Core의 UTF-8 바이트로 변환하고 surrogate 쌍 내부의 오프셋을 거부한다. `unmarkText`는 남은 조합을 확정한다. 포커스 이동과 Escape는 미리보기를 취소한다. 후보창 앵커는 Core Text로 배치한 캐럿에서 계산해 화면 좌표로 반환한다. [AppKit NSTextInputClient](https://developer.apple.com/documentation/appkit/nstextinputclient) · [AppKit unmarkText](https://developer.apple.com/documentation/appkit/nstextinputclient/unmarktext())
- `GUI_BUILD_NATIVE_TEXT_EXAMPLE`의 기본값은 `OFF`다. GTK4, AppKit, Core Text는 예제의 비공개 링크 의존성이다. Core 단독 설치 소비자는 기존 `GraphicsUI::Core`만 필요하다.

## 검증 결과

| 환경 | 실제 실행 |
|---|---|
| Ubuntu 24.04 · GTK4 · Docker/Xvfb | 네이티브 및 공통 조합 테스트 2개 통과. `GtkIMContextSimple`에 Ctrl+Shift+U와 `d55c` 키를 전달해 preedit 콜백과 `한` 확정을 확인했다. 주변 선택 바이트 오프셋, 삭제, 포커스를 잃은 뒤 확정 거부도 확인했다. |
| GitHub Actions Ubuntu 24.04 · macOS 15 | 두 네이티브 작업 통과. AppKit 숨긴 창에서 UTF-16 조합 범위, 부분 교체, 조합을 가로지르는 확정, 후보 위치 계산과 responder 이탈을 확인했다. |
| Windows x64 MSVC | Release 61개, 설치 소비자 1개와 설치 예제 14개, AddressSanitizer 6개, 기존 Win32 IME·SDK/WARP 회귀 8개 통과. |

Linux 컨테이너는 Xvfb의 DRI3와 데스크톱 세션 버스가 없다는 경고를 남겼다. 내장 GTK 입력과 AppKit 클라이언트의 자동 호출을 검증했다. 실제 Linux 데스크톱의 입력기 모듈과 macOS의 시스템 입력 소스에서 언어별 후보창을 관찰하는 작업이 남아 있다. [원자료와 검증 범위](../benchmarks/results/phase7/2026-11-25/native-text-bridge-01/summary.json)

## 재현

Linux는 GTK 4.6 이상과 pkg-config가 필요하다. macOS는 Xcode Command Line Tools가 필요하다. 저장소 루트에서 실행한다.

```sh
cmake -S . -B build/native-text -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON -DGUI_BUILD_NATIVE_TEXT_EXAMPLE=ON
cmake --build build/native-text --target gui_native_text_input gui_core_settings
ctest --test-dir build/native-text -R '^core_settings_composition_contracts$' --output-on-failure
```

Linux의 가상 디스플레이에서는 `xvfb-run -a ctest --test-dir build/native-text -R '^native_text_input_contracts$' --output-on-failure`를 실행한다. 숨긴 네이티브 위젯에서 GTK 내장 Unicode 입력 경로와 선택·주변 텍스트 콜백을 확인한다. macOS에서는 같은 `ctest` 명령을 `xvfb-run -a` 없이 실행한다. 숨긴 창의 AppKit responder와 텍스트 입력 클라이언트 메서드로 조합, 확정, 선택, 취소와 후보 위치 계산을 확인한다.

실제 입력기를 확인할 때는 `build/native-text/examples/native-text/gui_native_text_input`을 연다. 각 플랫폼에서 한국어·일본어·중국어 입력기를 선택하고 조합 표시와 후보 선택, 한 번만 확정되는지, Escape와 포커스 이동 뒤 남은 조합이 반영되는지 확인한다. 후보 위치를 확인할 때는 입력기가 후보창을 표시하는 입력 시퀀스를 사용한다. 결과에 OS, 입력기와 버전, 디스플레이 배율을 기록한다.

# R4 구성 요소 검증과 성능 예비 측정

[P1-13 계측 설정 대응 비교](RUNTIME_OBSERVER_REPORT.md)에서 리소스 조회, GPU 쿼리, draw/upload 계수를 각각 켜고 같은 장면의 경과를 대조했다.

[P1-11 후속 화면 밖 단계별 계측](RUNTIME_COMPONENT_PHASES_REPORT.md)에서 어댑터 시작, 요청·관찰, 렌더 준비·그리기·RGB 반환을 별도 표식으로 검증했다.

실행일 **2026-10-29 · Asia/Seoul**. 구현 source는 `04a8140`이다.
[사전 규약](RUNTIME_COMPONENTS_PROTOCOL.md)과 [JSON 과제](../../fixtures/runtime-components.json)를 고정했다.
**공통 C++ 작업 모델과 관찰 기록 검사, 실행 계획 생성까지 구현·검증했다.**
네 native host의 CREATE/LAYOUT/STATE 성능 수집은 아직 실행하지 않았다.

## 구현

`include/graphics-ui/research/runtime_components.hpp`의 `ComponentWorkload`는
100/1,000/10,000개 domain 객체, stable ID/label/version, 4열→2열의 예상 bounds, state update와
destroy 이후 접근 거부를 제공한다. 생성한 domain 객체 전체의 배치/label을 C++ 검사에서 확인했다.
update version 재사용·범위 밖 ID·잘못된 폭/count와 제거 후 조작은 거부한다.
이는 제품 Core나 native layout engine이 아니며 headless 실행 시간을 framework 성능으로 사용하지 않는다.
destroy는 domain 원소 제거이며 allocator capacity나 OS working set 감소를 주장하지 않는다.

`tools/runtime_components.py`는 다음을 제공한다.

- 고정 JSON의 타입/값 검사와 C++ fixture header 생성. generated header 재생성은 멱등이다.
- 회차별 framework 회전과 크기 순서 교차를 적용한 본/예비 계획. 계획은 항상 `status=not_run`이다.
- 미래 native trace의 순서·개수·warmup·유한 시간·deadline, 관찰 count/geometry와 갱신 label/version 검사.
- 갱신 target과 첫/중간/마지막 probe의 stale/누락/중복·잘못된 배치·제거 잔존을 거부하는 계약.
- warmup을 원시에 남기면서 설명 통계에서 제외하는 run별 집계.

주어진 JSON의 구조 검사가 실제 native 실행을 인증하지는 않는다.
`--validate`의 성공 출력도 `native_execution_verified=false`와 `ranking_allowed=false`다.
테스트에서 만든 가상 trace는 임시 디렉터리에서만 사용했으며 벤치마크 표본으로 보관하지 않았다.
native unit/frame 조회·source/binary/exit·capture·실제 renderer 확인은 후속 collector에서 연결해야 한다.

## 검증과 증거

네 competitor와 SDK probe를 모두 OFF로 지정한 별도 Windows/Release/MSVC 19.44 build다.
창을 띄우는 검사와 성능 수집은 실행하지 않았다.

| 항목 | 결과 | 근거 |
|---|---|---|
| headless configure/build | 통과 | [configure](../../benchmarks/results/runtime-components/2026-10-29/configure-01.json), [build](../../benchmarks/results/runtime-components/2026-10-29/build-01.json) |
| CTest | **10/10 통과** | [receipt](../../benchmarks/results/runtime-components/2026-10-29/contracts-01.json), [로그](../../benchmarks/results/runtime-components/2026-10-29/contracts-01.log) |
| Python | **104개 통과** | 위 CTest에 등록된 도구 검사, R4 추가 15개 포함 |
| C++ R4 계약 | 통과 | `runtime_components_model_contracts`: 세 크기의 전체 domain 원소·배치·갱신·수명 검사 |
| 본 계획 생성 | 36 jobs, 측정 요청 14,400개/준비 요청 2,880개 **계획** | [계획](../../benchmarks/results/runtime-components/2026-10-29/plan-01.json) |
| pilot 계획 생성 | 12 jobs, 측정 요청 96개/준비 요청 48개 **계획** | [pilot 계획](../../benchmarks/results/runtime-components/2026-10-29/pilot-plan-01.json) |

계획의 요청 개수는 실행한 측정 개수가 아니다.
[보관 감사](../../benchmarks/results/runtime-components/2026-10-29/validation-01.json)에 receipt/source와
출력 파일 hash, GUI OFF 설정 및 계획 개수 확인을 남겼다.

이전 source `5a1cc73`의 전체 CTest 12/12와 UI 304개는 [R3 기록](RUNTIME_IDLE_REPORT.md)에 있다.
2026-10-29 검증 범위는 위 headless 10개다.
GraphicsSDK와 Sandbox는 수정하지 않았고 사용자 ROADMAP 수정도 보존했다.

## 2026-11-10 프레임워크 연결

Qt Quick, Slint, Dear ImGui, RmlUi의 독립 R4 실행 파일을 추가했다. 공통 C++ 모델에서 ID·버전·라벨을
만들고, 각 실행 파일의 어댑터가 실제 항목을 생성한다. 관찰은 프레임워크의 항목이나 제출 결과에서
수집한다. C++ 검사와 기존 Python trace 계약을 모두 통과해야 수집기가 실행을 합격으로 기록한다.

| 프레임워크 | 배치와 관찰 경계 |
|---|---|
| Qt Quick | QML Grid가 Repeater 항목을 배치한다. QQuickItem과 Text 속성에서 좌표와 문구를 읽는다. |
| Slint | 메모리 플랫폼의 Repeater에서 항목을 생성하고 수동 좌표를 바인딩한다. 고정 버전의 item tree vtable에서 geometry와 접근성 속성을 읽는다. |
| Dear ImGui | 수동 좌표의 버튼을 실제 ImGui 프레임에 제출한다. 마지막 제출 항목의 ID와 bounds를 읽고 제출한 라벨·버전을 기록한다. |
| RmlUi | RCSS flex-wrap으로 배치한 DOM에서 실제 element box·문구·버전을 읽는다. 제거 후에는 남은 context에서 폭을 읽는다. |

Slint의 초기 중첩 레이아웃은 좌표 원점이 어긋났고, 원점을 고정한 뒤 10,000개 실행이 제한 시간에
걸렸다. 단일 Repeater로 전환해 상태 변경과 제거까지 검증했다. 첫 검증의 Slint 좌표 실패와 RmlUi 폭
조회 실패는 별도 자료로 보존했다.
[초기 실패 기록](../../benchmarks/results/runtime-components/2026-11-10/native-dev-01/summary.json)

Windows Release에서 **12/12 프로세스와 144개 관찰**이 통과했다. 대상별 100/1,000/10,000개를
각각 한 프로세스에서 세 cycle 실행했다. cycle마다 생성, 폭 변경, 상태 갱신, 제거를 검사했다.
살아 있는 항목의 ID 중복과 개수를 검사하고 지정된 3~4개 항목의 실제 좌표와 라벨을 대조했다.
전체 창 없는 CTest 11개도 통과했다.
[최종 실행 자료](../../benchmarks/results/runtime-components/2026-11-10/native-headless-01/summary.json) ·
[CTest 기록](../../benchmarks/results/runtime-components/2026-11-10/contracts-02.json)

수집기는 네 실행 파일을 각각 별도 프로세스로 시작하고 실제 명령, 종료 상태, 소스·실행 파일·과제 해시를
기록한다. trace에는 기존 pilot과 같은 cycle 수를 사용하며 `execution_mode=headless-correctness`로 구분한다.
이 결과의 범위는 창 없는 정확성 검증이다. Slint와 ImGui는 수동 배치 변형으로 분류한다.
표시 환경에서의 정확성과 본 성능 비교는 후속 단계다.

## 2026-11-10 화면 밖 렌더링

소스 `b7c9aca`에서 같은 R4 장면을 실제 렌더러로 그렸다. 프레임워크마다 구성 요소 100개의
첫 cycle에서 생성, 폭 변경, 문구 갱신, 제거 직후를 저장했다. 생성은 1440×900, 나머지는
800×900이다. 각 캡처는 관찰과 시간 기록이 끝난 뒤 수행한다.

| 프레임워크 | 렌더링 경로 | 문구 갱신 캡처 |
|---|---|---|
| Qt Quick | Windows 글꼴을 사용하는 Qt Quick 소프트웨어 장면을 QImage로 출력 | [Qt](../../benchmarks/results/runtime-components/2026-11-10/native-frames-01/qt/100/frames/state_update.png) |
| Slint | 메모리 플랫폼의 소프트웨어 렌더러를 RGB8 버퍼로 출력 | [Slint](../../benchmarks/results/runtime-components/2026-11-10/native-frames-01/slint/100/frames/state_update.png) |
| Dear ImGui | OpenGL2 제출 결과를 숨겨진 컨텍스트의 텍스처 프레임버퍼로 출력 | [ImGui](../../benchmarks/results/runtime-components/2026-11-10/native-frames-01/imgui/100/frames/state_update.png) |
| RmlUi | OpenGL2 렌더러가 그린 DOM을 같은 방식의 프레임버퍼에서 읽음 | [RmlUi](../../benchmarks/results/runtime-components/2026-11-10/native-frames-01/rmlui/100/frames/state_update.png) |

소프트웨어 장면과 메모리 버퍼 연결은 각 프레임워크의 렌더링 경로를 사용한다.
[Qt RenderControl](https://doc.qt.io/qt-6/qquickrendercontrol.html) · [Slint 렌더러](https://docs.slint.dev/latest/docs/slint/guide/backends-and-renderers/backends_and_renderers/)

검사는 카드 경계와 간격의 픽셀, 화면에 완전히 들어오는 카드의 글자 픽셀, 제거 후 배경을 확인한다.
갱신 전후를 비교해 첫 카드의 문구 영역에만 픽셀 변화가 있는지 검사한다. 네 갱신 캡처에서
`Updated Item 0 #1` 문구를 눈으로도 확인했다. 네 출력의 글꼴 모양은 서로 다르다.

개발 중 RmlUi의 글꼴 이름이 로드된 파일과 달라 카드에 글자가 나타나지 않았다. Qt의 offscreen
플랫폼에서는 글자가 대체 사각형으로 렌더링됐다. RmlUi는 `LatoLatin`을 지정했고, Qt는 캡처 모드에서
Windows 플랫폼의 글꼴을 사용하되 장면을 계속 이미지에 출력하도록 수정했다.
[RmlUi 글꼴 실패](../../benchmarks/results/runtime-components/2026-11-10/frame-dev-01/summary.json) ·
[Qt 대체 글자 실패](../../benchmarks/results/runtime-components/2026-11-10/frame-dev-02/summary.json)

최종 결과는 **4개 프로세스, 48개 관찰, 16개 캡처 통과**다. 기존 12개 프로세스의 144개 구조
관찰을 포함해 창 없는 CTest 12개가 통과했다. 프로세스 기록과 PNG 해시를 보존했다.
[캡처 결과](../../benchmarks/results/runtime-components/2026-11-10/native-frames-01/summary.json) ·
[CTest 기록](../../benchmarks/results/runtime-components/2026-11-10/frame-contracts-01.json)

이 검증의 범위는 화면 밖 렌더링이다. 실제 창 표시와 공통 성능 pilot은 후속 단계로 남는다.

## 2026-11-10 Windows 단계별 미리보기

소스 `4814506`에서 네 R4 실행 파일에 선택 실행 방식인 `--preview`를 연결했다. 생성, 폭 변경,
문구 갱신, 제거를 한 cycle 동안 차례로 실행한다. 각 단계에서 네이티브 관찰을 검증한 뒤 그
프레임워크의 렌더러가 그린 현재 화면을 공통 Windows 창에 표시한다. 사용자가 창을 선택하고 Space를
누르면 다음 단계로 진행한다. Esc나 창 닫기로 종료할 수 있다.

공통 창은 RGB 프레임을 Windows 비트맵 형식으로 바꿔 `StretchDIBits`로 출력한다. 창 크기가 바뀌면
종횡비를 유지한다. 이 경로에는 CPU 픽셀 복사와 공통 창의 그리기 비용이 들어가므로, 프레임워크별
표시 성능을 비교하는 pilot과 구분한다.
[Windows 비트맵 출력 API](https://learn.microsoft.com/en-us/windows/win32/api/wingdi/nf-wingdi-stretchdibits)

자동 검증은 동일한 Win32 창 클래스로 숨긴 창을 생성하고 `WM_PRINTCLIENT`에서 같은 그리기 함수를
호출한다. 실제 클라이언트 영역을 1440×900 또는 800×900으로 맞춘 뒤 메모리 비트맵에서 픽셀을 읽어
렌더러의 원본과 정확히 일치하는지 검사한다.
[Windows 메모리 비트맵 API](https://learn.microsoft.com/en-us/windows/win32/api/wingdi/nf-wingdi-createdibsection)

Windows Release에서 네 프레임워크의 **16개 메모리 출력과 48개 구조 관찰**이 통과했다. 전경 없이
실행한 CTest **13개**가 통과했다. 실제로 보이는 창에서의 키 입력과 표시 확인은 수동 검증 단계로 남았다.
[숨긴 창 검증](../../benchmarks/results/runtime-components/2026-11-10/native-preview-01/summary.json) ·
[CTest 기록](../../benchmarks/results/runtime-components/2026-11-10/preview-contracts-01.json)

빌드 후 원하는 프레임워크와 카드 수를 지정해 미리보기를 연다. 아래의 `qt-quick` 대신
`slint`, `dear-imgui`, `rmlui`를 사용할 수 있다.

```powershell
python tools/verify_runtime_components.py --build out/settings-contract --qt-prefix .deps/Qt/6.8.3/msvc2022_64 --preview qt-quick --count 100
```

## 재현과 다음 단계

```powershell
cmake -S . -B out/r4-headless -G "Visual Studio 17 2022" -A x64 -DGUI_BUILD_QT=OFF -DGUI_BUILD_SLINT=OFF -DGUI_BUILD_IMGUI=OFF -DGUI_BUILD_RMLUI=OFF -DGUI_BUILD_SDK_PROBE=OFF
cmake --build out/r4-headless --config Release --parallel 2
ctest --test-dir out/r4-headless -C Release --output-on-failure
python tools/runtime_components.py --plan --output out/my-new-r4-plan.json
python tools/runtime_components.py --plan --pilot --output out/my-new-r4-pilot-plan.json
```

계획/검사 결과는 새 output만 허용한다. generated C++ header만 build 입력으로 재생성한다.
네 competitor를 활성화한 빌드에서는 `gui_components_qt`, `gui_components_slint`,
`gui_components_imgui`, `gui_components_rmlui`를 빌드하고 아래 검사로 재현한다.
Slint 패키지의 소프트웨어 렌더러와 접근성 기능이 창 없는 대상의 등록 조건이다.

```powershell
ctest --test-dir out/settings-contract -C Release -R '^runtime_components_native_contracts$' --output-on-failure
ctest --test-dir out/settings-contract -C Release -R '^runtime_components_frame_contracts$' --output-on-failure
ctest --test-dir out/settings-contract -C Release -R '^runtime_components_preview_contracts$' --output-on-failure
```

화면 밖 렌더링 검사에서 Dear ImGui와 RmlUi는 OpenGL 프레임버퍼를 지원하는 Windows 드라이버가 필요하다.
표시 환경의 pilot은 실제 창에서 단계 전환을 확인하고 프레임워크별 표시 경계를 고정한 뒤 진행한다.
R3의 긴 전경 재측정은 사용자가 PC를 비울 수 있는 구간에 별도로 재개한다.
P1-11/13/14 및 G1, 제품 Core/최종 아키텍처는 계속 미완료다.

## 2026-11-10 화면 밖 RGB 성능 예비 측정

네 프레임워크에서 100, 1,000, 10,000개 구성 요소를 조합별 새 프로세스로 실행했다.
각 프로세스는 준비 1 cycle과 측정 2 cycle을 사용했다. 생성, 폭 변경, 상태 갱신, 제거의
각 요청에서 UI 상태 관찰까지와 RGB 버퍼 반환까지의 시간을 별도로 기록했다. 측정 중 모든
요청의 RGB 출력을 검사하고, 준비 cycle의 캡처는 측정 후에 저장했다.
[예비 측정 규약](RUNTIME_COMPONENTS_PROTOCOL.md#화면-밖-rgb-성능-예비-측정)

첫 실행(`e95e120`)과 시간 초과 진단을 추가한 재실행(`05c4ae6`)에서 각각 12개 중 11개
조합이 통과했다. 실행당 측정 88개, 준비 44개, 캡처 44개를 보존했다. Slint 10,000개는
두 번 모두 준비 cycle의 `create`에서 중단됐다. 두 번째 실행에서 UI 상태 관찰은 73.088 ms,
렌더러 호출부터 RGB 반환까지는 15,562.921 ms였다. 후자가 5,000 ms 구간 한도를 넘었으며,
이 조합의 측정 cycle은 시작되지 않았다.
[첫 실행](../../benchmarks/results/runtime-components/2026-11-10/offscreen-pilot-01/summary.json) ·
[재실행](../../benchmarks/results/runtime-components/2026-11-10/offscreen-pilot-02/summary.json) ·
[원시 CSV](../../benchmarks/results/runtime-components/2026-11-10/offscreen-pilot-02/requests.csv) ·
[Slint 시간 초과 로그](../../benchmarks/results/runtime-components/2026-11-10/offscreen-pilot-02/slint/10000/process.json)

아래는 재실행에서 구성 요소 10,000개의 요청부터 RGB 반환까지 걸린 시간의 중앙값이다.

| 프레임워크 | 생성 (ms) | 폭 변경 (ms) | 상태 갱신 (ms) | 제거 (ms) |
|---|---:|---:|---:|---:|
| Qt Quick | 913.06 | 314.72 | 23.03 | 938.91 |
| Slint | 준비 단계 시간 초과 | — | — | — |
| Dear ImGui | 3.98 | 2.13 | 1.92 | 1.79 |
| RmlUi | 78.70 | 61.17 | 57.13 | 10.89 |

두 소스에서 전경이 필요 없는 CTest 13개가 모두 통과했다.
[첫 CTest](../../benchmarks/results/runtime-components/2026-11-10/rgb-pilot-contracts-01.json) ·
[재실행 CTest](../../benchmarks/results/runtime-components/2026-11-10/rgb-pilot-contracts-02.json)

Qt Quick과 Slint는 소프트웨어 RGB 출력을 사용했다. Dear ImGui와 RmlUi는 숨긴 OpenGL2
프레임버퍼에서 RGB를 읽었다. 표시·입력 경로와 GPU 시간은 별도 측정 범위다. 각 조합과
요청당 표본 두 개의 중앙값은 이 머신의 진단에만 사용한다. 본 R4 실행과 순위 산정은 보류 상태다.

네 Release 대상과 소스가 일치하는 빌드에서 다음 명령으로 새 예비 실행을 만들 수 있다.

```powershell
cmake --build out/settings-contract --config Release --target gui_components_qt gui_components_slint gui_components_imgui gui_components_rmlui --parallel 2
python tools/verify_runtime_components.py --build out/settings-contract --qt-prefix .deps/Qt/6.8.3/msvc2022_64 --offscreen-pilot --output out/my-new-r4-rgb-pilot
```

시간 한도를 넘긴 요청은 프로세스별 `process.json`에 보존한다. `requests.csv`에는 완료 및 검증된
프로세스의 측정과 준비 표본을 각각 표시한다. 집계는 준비 표본을 제외한다.

## 2026-11-10 Slint 화면 밖 캡션 최적화

Slint 10,000개 생성의 지연을 크기 변경, 버퍼 할당, `SoftwareRenderer::render`, RGB 복사로
나눠 확인했다. 지연은 렌더러 호출에 집중됐다. Slint 1.13.1은 변경 영역을 계산하면서 화면
교차 검사 전에 텍스트의 경계를 측정한다. [변경 영역 계산](https://github.com/slint-ui/slint/blob/v1.13.1/internal/core/item_rendering.rs#L782-L931) · [텍스트 경계 계산](https://github.com/slint-ui/slint/blob/v1.13.1/internal/core/item_rendering.rs#L326-L349)

첫 시도 `4029e09`에서는 모든 `Text` 항목을 생성하고 뷰포트 아래의 캡션을 숨긴 뒤 표시 문자열을
비웠다. 10,000개 준비 cycle의 첫 생성에서 렌더러 호출부터 RGB 반환까지 15.563초에서 3.546초로
줄었지만, 1,000개 상태 갱신의 중앙값은 42.2 ms에서 396.3 ms로 늘었다. 첫 시도의 12개 조합은
기존 시간 한도에서 통과했고 Slint 캡처 12개도 기준과 일치했다.
[첫 시도](../../benchmarks/results/runtime-components/2026-11-10/offscreen-pilot-slint-visibility-01/summary.json) ·
[픽셀 대조](../../benchmarks/results/runtime-components/2026-11-10/slint-visibility-pixel-parity-01.json)

채택한 `28a60af`에서는 뷰포트에 걸친 카드의 `Text`만 생성한다. 세 크기에서 전체 네이티브 카드
개수와 표본 카드의 배치·라벨·버전을 검증한다. 캡션 인스턴스의 수명은 달라지므로
`manual-grid-slint-live-repeaters-viewport-captions` 변형으로 기록했다. RGB 구간 한도는 5초다.

| 구현 | 10,000개 준비 단계 첫 생성 RGB 구간 (ms) | 1,000개 상태 갱신 RGB 구간 중앙값 (ms) |
|---|---:|---:|
| 변경 전 `05c4ae6` | 15,562.9 | 42.2 |
| 화면 밖 캡션 숨김 및 문자열 생략 `4029e09` | 3,545.9 | 396.3 |
| 뷰포트에 걸친 캡션 생성 `28a60af` | 433.5 | 52.1 |

채택한 구현에서 네 프레임워크의 **12개 조합이 모두 통과**했다. 측정 96개, 준비 48개,
캡처 48장을 보존했다. Slint의 세 크기에서 변경 전후 12개 캡처가 일치했다. 10,000개 기준
프레임은 이전 시간 초과 실행과 SHA-256이 같은 실행 파일에서 별도로 캡처했고, RGB 바이트와
네이티브 상태 관찰 12개를 변경 후 결과와 대조했다. 전경이 필요 없는 CTest 13개도 통과했다.
[예비 실행](../../benchmarks/results/runtime-components/2026-11-10/offscreen-pilot-slint-viewport-captions-01/summary.json) ·
[원시 CSV](../../benchmarks/results/runtime-components/2026-11-10/offscreen-pilot-slint-viewport-captions-01/requests.csv) ·
[픽셀 대조](../../benchmarks/results/runtime-components/2026-11-10/slint-viewport-captions-pixel-parity-01.json) ·
[10,000개 기준 캡처 실행](../../benchmarks/results/runtime-components/2026-11-10/slint-visibility-baseline-10k.json) ·
[CTest 기록](../../benchmarks/results/runtime-components/2026-11-10/slint-viewport-captions-contracts-01.json)

수치는 이 머신에서 화면 밖 RGB 버퍼까지 측정한 예비 결과다. 실제 창의 입력과 표시 경로는
별도 pilot에서 확인한다.

## 2026-11-11 미리보기 입력 검증과 실행 기록

`c86cfd4`에서 숨긴 Windows 창의 메시지 큐에 입력을 보내 Space·Enter·오른쪽 화살표로
진행하는지, 자동 반복과 무관한 키를 무시하는지, Esc와 창 닫기로 종료되는지 검사했다.
네 프레임워크에서 **입력 검사 36개, 네이티브 관찰 48개, 픽셀 검증 16개**가 통과했다.
16개 캡처의 SHA-256이 이전 화면 밖 예비 측정에서 카드 100개를 그린 캡처와 일치했다.
[Windows 메시지 큐 API](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-postmessagew) ·
[숨긴 창 검증](../../benchmarks/results/runtime-components/2026-11-11/native-preview-input-01/summary.json)

별도로 만든 Windows 데스크톱에서도 네 실행 파일에 진행 키를 보냈다. 생성부터 제거까지
**16개 단계**에서 `WM_PAINT`, `GdiFlush`와 단계 전환을 확인했다. 전경이 필요 없는 CTest
**13개**가 통과했다. 실제 사용자 키 입력과 모니터 출력은 후속 검증 범위다.
[Windows 데스크톱 연결](https://learn.microsoft.com/en-us/windows/win32/winstation/thread-connection-to-a-desktop) ·
[별도 데스크톱 실행 기록](../../benchmarks/results/runtime-components/2026-11-11/isolated-preview-input-01.json) ·
[CTest 기록](../../benchmarks/results/runtime-components/2026-11-11/preview-input-contracts-01.json)

실제 창에서 확인할 때 `--output`을 주면 단계별 그리기 완료와 종료 입력을 새 JSON 파일에
저장한다. 창을 선택하고 Space·Enter·오른쪽 화살표로 진행한다. 마지막 제거 단계에서 진행 키,
Esc 또는 창 닫기로 완료할 수 있다. 중간에 닫으면 실패 기록을 남긴다. 기록 실행의 제한은 300초이며,
단계별 증거는 기록의 `stdout`에 포함된 `preview_stages`에서 확인할 수 있다.

```powershell
python tools/verify_runtime_components.py --build out/settings-contract --qt-prefix .deps/Qt/6.8.3/msvc2022_64 --preview qt-quick --count 100 --output out/my-r4-preview.json
```

## 2026-11-11 Windows 프로세스 CPU·메모리 계측

`e3e5997`에서 화면 밖 예비 측정의 각 요청 전후에 `GetProcessTimes`와
`K32GetProcessMemoryInfo`를 호출했다. kernel/user 누적 CPU 카운터와 private memory,
working set의 원시 값을 보존하고 CSV에 CPU 차이와 메모리 두 시점을 추가했다.
[계측 규약](RUNTIME_COMPONENTS_PROTOCOL.md#windows-프로세스-cpu와-메모리)

네 프레임워크와 세 크기의 **12개 프로세스가 모두 통과**했다. 준비 요청 48개와 측정 요청
96개의 CPU·메모리 기록을 남겼다. 원시 카운터 차이, CSV 144행, 준비를 제외한 최소·중앙값·최대를
대조했다. 캡처 48장은 이전 예비 측정과 픽셀이 일치했고, 전경이 필요 없는 CTest 13개가 통과했다.
[실행 결과](../../benchmarks/results/runtime-components/2026-11-11/offscreen-process-resources-01/summary.json) ·
[원시 CSV](../../benchmarks/results/runtime-components/2026-11-11/offscreen-process-resources-01/requests.csv) ·
[CTest 기록](../../benchmarks/results/runtime-components/2026-11-11/process-resources-contracts-01.json)

아래 값은 구성 요소 10,000개 생성의 측정 cycle 두 개에 대한 중앙값이다. 메모리는 RGB 반환
직후 프로세스 전체를 조회한 값으로, 공통 host·RGB 버퍼·보관한 준비 프레임·프레임워크 캐시를 포함한다.

| 프레임워크 | 프로세스 CPU (ms) | Private memory (MiB) | Working set (MiB) |
|---|---:|---:|---:|
| Qt Quick | 937.500 | 186.65 | 192.42 |
| Slint | 148.438 | 52.52 | 60.14 |
| Dear ImGui | 7.813 | 86.88 | 70.73 |
| RmlUi | 85.938 | 138.50 | 119.68 |

이번 실행에서 CPU 카운터 차이는 15.625 ms의 배수였으며, 측정 요청 96개 중 42개가 0으로
기록됐다. 작은 요청은 API의 실제 관측 분해능을 고려해야 한다. CPU 값에는 해당 프로세스의
모든 스레드와 두 카운터 조회 사이의 계측 비용이 포함된다.
[Windows CPU 시간 API](https://learn.microsoft.com/en-us/windows/win32/api/processthreadsapi/nf-processthreadsapi-getprocesstimes)

Qt Quick·Slint는 소프트웨어 렌더링, Dear ImGui·RmlUi는 OpenGL2 프레임버퍼를 사용했다.
이 예비 실행은 조합별 요청당 두 표본이며 실제 화면의 표시·입력 계측은 후속이다.

## 2026-11-11 OpenGL GPU 타이머 계측

`1c0ce35`에서 Dear ImGui와 RmlUi의 렌더러 제출 구간에 `GL_TIME_ELAPSED` 쿼리를 추가했다.
프레임버퍼 준비·지우기 뒤에 시작하고 렌더러 제출 뒤에 종료한다. RGB readback 뒤 원시 나노초
결과를 읽고 밀리초로 변환한다. 장치 정보와 카운터 비트 수를 각 요청에 보존했다.
[계측 규약](RUNTIME_COMPONENTS_PROTOCOL.md#opengl-렌더링-구간의-gpu-시간)

GTX 1660 SUPER, NVIDIA 621.01, OpenGL 4.6에서 64비트 타이머를 확인했다. 네 프레임워크와 세
크기의 **12개 조합이 모두 통과**했다. GPU 쿼리 72개 중 준비 구간은 24개, 측정 표본은 48개다.
Qt Quick·Slint의 소프트웨어 경로 72개 요청은 지원 상태와 null 시간을 보존했다.
원시 나노초와 CSV·통계를 대조했고, 캡처 48장은 이전 CPU·메모리 계측 결과와 픽셀이 일치했다.
전경이 필요 없는 CTest 13개도 통과했다.
[실행 결과](../../benchmarks/results/runtime-components/2026-11-11/offscreen-gpu-query-01/summary.json) ·
[원시 CSV](../../benchmarks/results/runtime-components/2026-11-11/offscreen-gpu-query-01/requests.csv) ·
[CTest 기록](../../benchmarks/results/runtime-components/2026-11-11/gpu-query-contracts-01.json)

아래 값은 구성 요소 10,000개의 측정 cycle 두 개에 대한 GPU 쿼리 중앙값이다.

| 렌더러 | 생성 (ms) | 폭 변경 (ms) | 상태 갱신 (ms) | 제거 (ms) |
|---|---:|---:|---:|---:|
| Dear ImGui OpenGL2 | 0.039152 | 0.021664 | 0.023952 | 0.014608 |
| RmlUi OpenGL2 | 22.727024 | 16.582752 | 14.183504 | 0.000832 |

이 쿼리는 지정한 OpenGL 구간의 명령 완료까지 경과한 시간을 기록한다. 명령 제출 사이에
CPU가 지연되면 쿼리에도 대기가 포함될 수 있다. 프레임워크별 제출 방식과 명령 수가 다르고,
각 조합의 요청당 표본은 두 개다. 실제 창의 표시·입력 지연은 후속 계측 범위다.
[Khronos 타이머 쿼리 규격](https://registry.khronos.org/OpenGL/extensions/ARB/ARB_timer_query.txt)

## 2026-11-11 OpenGL 백엔드 draw·texture upload 계측

`d03b703`에서 고정된 Dear ImGui·RmlUi OpenGL2 백엔드의 draw·텍스처 API를 감싸 호출 수를
기록했다. 요청 직전 카운터를 초기화하고 관찰부터 RGB 반환까지 합산한다. 원본 백엔드를 R4용
translation unit에서 컴파일하며, 기존 UI 실행 파일은 일반 백엔드와 함께 빌드했다.
[계측 규약](RUNTIME_COMPONENTS_PROTOCOL.md#opengl-백엔드-drawtexture-upload)

**12개 조합과 전경이 필요 없는 CTest 13개가 모두 통과**했다. OpenGL 백엔드의 기록 72개 중
준비 요청은 24개, 측정 요청은 48개다. Qt Quick·Slint의 소프트웨어 경로 72개는 지원 상태와
null 값을 보존했다. CSV 144행과 모든 통계를 원시 결과에 대조했고, 캡처 48장은 이전 GPU 계측
결과와 픽셀이 일치했다. 기존 ImGui·RmlUi UI 실행 파일의 Release 빌드도 통과했다.
[실행 결과](../../benchmarks/results/runtime-components/2026-11-11/offscreen-renderer-work-01/summary.json) ·
[원시 CSV](../../benchmarks/results/runtime-components/2026-11-11/offscreen-renderer-work-01/requests.csv) ·
[CTest 기록](../../benchmarks/results/runtime-components/2026-11-11/renderer-work-contracts-01.json) ·
[빌드 기록](../../benchmarks/results/runtime-components/2026-11-11/renderer-work-build-01.json)

아래 값은 구성 요소 10,000개 생성의 측정 cycle 두 개에 대한 중앙값이다.

| OpenGL2 백엔드 | Draw 호출 | 제출 인덱스 | 텍스처 업로드 호출 | 텍스처 payload (bytes) |
|---|---:|---:|---:|---:|
| Dear ImGui | 1 | 1,794 | 0 | 0 |
| RmlUi | 10,044 | 61,788 | 0 | 0 |

텍스처 업로드는 준비 cycle에서 관측됐다. 세 크기를 합쳐 Dear ImGui는 791,160 bytes,
RmlUi는 196,608 bytes를 요청했다. 측정 cycle의 텍스처 업로드는 0으로 기록됐다.
각 업로드량은 데이터가 있는 RGBA8 API 호출의 `width × height × 4`를 합산한 값이다.
드라이버 내부 전송량과 버퍼 업로드를 평가하려면 추가 관찰이 필요하다. 같은 정점의 여러 참조도
제출 인덱스에 포함된다. 호출 계측의 CPU 비용은 이 실행의 GPU·CPU·경과 시간에 영향을 준다.

## 2026-11-11 새 프로세스 세 회차 반복

`aa23b23`에서 같은 화면 밖 예비 측정을 세 회차의 새 프로세스로 반복하는
`--offscreen-replicates`를 추가했다. 각 프로세스는 준비 1 cycle과 측정 2 cycle을 실행한다.
기존 계획 생성기를 사용해 프레임워크 순서를 회차마다 좌회전하고 카드 수 순서를 뒤집었다.
[반복 규약](RUNTIME_COMPONENTS_PROTOCOL.md#화면-밖-예비-측정의-프로세스-반복)

**36개 프로세스가 모두 통과**해 준비 요청 144개와 측정 요청 288개를 수집했다. 같은 조합의
실행 파일·변형·GPU 장치와 지원 상태를 대조했다. CSV 432행, 프로세스별 통계와 실행 간 중앙값
집계 552개를 원시 요청에서 다시 계산해 확인했다. 캡처 144장은 이전 draw·upload 계측과 픽셀이
일치했고, 전경이 필요 없는 CTest 13개도 통과했다.
[실행 결과](../../benchmarks/results/runtime-components/2026-11-11/offscreen-replicates-01/summary.json) ·
[회차를 포함한 원시 CSV](../../benchmarks/results/runtime-components/2026-11-11/offscreen-replicates-01/requests.csv) ·
[CTest 기록](../../benchmarks/results/runtime-components/2026-11-11/replicates-contracts-01.json)

아래 값은 구성 요소 10,000개 생성의 `request_to_rgb_ms`에 대한 세 프로세스 중앙값의 범위다.
프로세스 하나의 중앙값은 준비를 제외한 두 요청에서 계산했다.

| 프레임워크 | 최소 (ms) | 중앙값 (ms) | 최대 (ms) |
|---|---:|---:|---:|
| Qt Quick | 894.013 | 913.001 | 926.066 |
| Slint | 173.361 | 179.853 | 183.673 |
| Dear ImGui | 3.506 | 3.797 | 4.593 |
| RmlUi | 79.635 | 81.840 | 98.377 |

집계의 `n=3`은 새 프로세스 수이며 `process_medians`에 회차 순서의 세 값을 보존했다.
GPU·OpenGL 카운터의 지원 상태는 각 프로세스 기록에서 확인할 수 있다. Qt Quick·Slint의
소프트웨어 경로와 Dear ImGui·RmlUi의 OpenGL2 경로를 사용했다. 실제 창의 표시·입력 계측은 후속이다.

```powershell
python tools/verify_runtime_components.py --build out/settings-contract --qt-prefix .deps/Qt/6.8.3/msvc2022_64 --offscreen-replicates --output out/my-new-r4-replicates
```

## 2026-11-11 RmlUi 뷰포트 geometry 검사

`be28f56`에서 RmlUi의 GL2 렌더러 앞에 compiled geometry 경계 검사를 추가했다. 모든 정점의
경계를 geometry와 함께 보관하고, translation을 적용한 경계가 뷰포트 바깥에 완전히 놓이면
draw 제출을 생략한다. 부분 노출과 경계 접촉은 기존 렌더러로 보내며, transform이 지정된 경우도
기존 렌더러로 보낸다. DOM 개수, flex 배치, 라벨과 상태를 관찰하는 과제는 계속 검증했다.
[렌더러 구현](../../benchmarks/competitors/rmlui/components_viewport_renderer.hpp) ·
[계측 규약](RUNTIME_COMPONENTS_PROTOCOL.md#rmlui-뷰포트-geometry-검사-변형)

새 렌더러를 `rcss-flex-wrap-viewport-culling` 변형으로 기록했다. 세 회차의 **36개 프로세스가
모두 통과**해 측정 요청 288개와 준비 요청 144개를 보존했다. 기존 실행과 네이티브 관찰 432개 및
캡처 144개가 일치했다. 부분 노출, 뷰포트 크기 변경, transform과 해제 동작을 원본 렌더러에 대조하는
새 회귀 검사를 포함해 전경이 필요 없는 **CTest 14개가 통과**했다.
[반복 실행](../../benchmarks/results/runtime-components/2026-11-11/offscreen-rml-viewport-01/summary.json) ·
[원시 CSV](../../benchmarks/results/runtime-components/2026-11-11/offscreen-rml-viewport-01/requests.csv) ·
[변경 전후 대조](../../benchmarks/results/runtime-components/2026-11-11/rml-viewport-comparison-01.json) ·
[CTest 기록](../../benchmarks/results/runtime-components/2026-11-11/rml-viewport-contracts-01.json)

아래는 RmlUi 10,000개 생성에서 세 프로세스의 중앙값을 다시 중앙값으로 집계한 결과다.

| 지표 | 기존 렌더러 | 뷰포트 geometry 검사 |
|---|---:|---:|
| Draw 호출 | 10,044 | 88 |
| GPU 쿼리 구간 (ms) | 21.458752 | 0.041488 |
| 요청부터 RGB 반환 (ms) | 81.840 | 66.524 |

경계 계산과 보관 비용은 새 실행의 시간·메모리 지표에 포함된다. 프로세스 하나의 중앙값은
두 측정 요청에서 계산했다. 기준선과 후속 실행은 서로 다른 시간에 수집했고, 다른 프레임워크의
경과 시간에도 변동이 있었다. 실제 창의 표시·입력 계측은 후속이다.

## 2026-11-11 보관 반복 실행 오프라인 대조

소스 `b676fd3`에 [오프라인 비교 도구](../../tools/compare_runtime_components.py)를 추가했다.
이전의 일회성 정리 스크립트 없이 저장소에 보관한 두 반복 실행의 검증과 지표 차이를 재생성할 수 있다.
[사용 명령과 검증 범위](RUNTIME_COMPONENTS_PROTOCOL.md#보관-반복-실행의-오프라인-대조)

기준선 `offscreen-replicates-01`과 후속 `offscreen-rml-viewport-01`을 각각 다시 읽어, 실행별로
36개 프로세스 기록·원시 요청 432개·PNG 144개를 검증했다. 프로세스별 통계는 준비 요청을
제외하고 다시 계산했으며, 세 프로세스의 중앙값 집계 552개도 원시 표본과 일치했다.
두 실행 사이의 네이티브 관찰 432개와 PNG 파일 144개가 일치해 지원 지표 **552개의 전후 차이**를 저장했다.
[비교 결과](../../benchmarks/results/runtime-components/2026-11-11/archive-comparison-01.json) ·
[실행 기록](../../benchmarks/results/runtime-components/2026-11-11/archive-comparison-controller-01.json)

출력에는 두 실행의 summary 해시·소스 commit·기록된 의존성/환경·GPU 지원 정보,
변형과 실행 파일의 변경 내역, 원래 세 중앙값과 min/median/max, 중앙값 차이와 비율이 들어 있다.
RmlUi 10,000개 생성의 draw 호출 중앙값 10,044회→88회도 기존 결과와 일치했다.
소프트웨어 렌더러의 미지원 지표는 그대로 두고, 기준 중앙값이 0인 지표의 비율은 `null`로 기록했다.

해시 변조, 프로세스 누락·중복·순서 변경, 잘못된 집계/CSV, 미지원 값의 0 치환,
자료 밖 경로, 관찰/이미지/환경 불일치와 기존 결과 보호 검사를 추가했다.
직접 실행한 **Python 검사 39개가 통과**했고, 같은 검사를 등록한 **CTest 1개도 통과**했다.
[CTest 실행 기록](../../benchmarks/results/runtime-components/2026-11-11/archive-comparison-contracts-01.json)

이번 작업은 보관 자료의 내부 일관성을 재검증했다. 네이티브 벤치마크를 새로 실행하거나
과거 바이너리의 현재 해시를 확인하지 않았다. PNG는 해시와 크기를 검사했으며 기존 수집 단계의
픽셀 내용 검사는 다시 실행하지 않았다. 두 실행은 수집 시점이 달라 코드 변경만의 효과를
분리하지 못한다. 실제 창 표시·입력 측정과 프레임워크 최종 순위는 계속 미완료다.

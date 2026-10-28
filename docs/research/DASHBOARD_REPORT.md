# Phase 1 Dashboard 검증 보고서

검증일: **2026-10-28 · Asia/Seoul**. 대상 작업: **P1-03 공통 실험 variant의 기능 검증 완료**,
P1-05 Dashboard 시각 검토. Editor(P1-04), 생산성·성능 비교와 G1 전체는 미완료다.

후속 [Editor 보고서](EDITOR_REPORT.md)에서 P1-04의 공통 고정 pane와 세 화면 회귀를 검증했다.
아래의 남은 범위는 Dashboard 검증 당시의 기록이다.

## 구현한 범위

Qt Quick, Slint, Dear ImGui, RmlUi의 Dashboard를 공통 JSON에 맞춰 구현·보완했다.
RmlUi에는 이전에 없던 Dashboard를 추가했다. 공통 C++ helper는 실험 domain 데이터와
acceptance 순서만 공유한다. 각 framework의 작성 방식·상태 전달·layout·renderer는 각 host에 남아 있다.
GraphicsUI 제품용 API나 최종 아키텍처 선택을 뜻하지 않는다.

- Projects 12 / Active jobs 3 / Completed 48 카드, JSON의 8개 값으로 그리는 막대 chart.
- 10만 행, 행 높이 40px, viewport 400px. Top/End와 선택 행 갱신 버튼, 안정된 행 ID.
- 마지막 행 99999 선택·갱신, 맨 위로 이동 후 되돌아와도 선택과 갱신한 문자열 유지.
- 1440×900에서 sidebar와 카드 3열, 800×900에서 sidebar 숨김과 카드 1열, 원래 크기로 복구.
- loading→ready→error, `Connection lost`, 실제 Retry 버튼으로 ready 복구와 선택 유지.
- dark/light, 공통 배경·surface·accent, 시스템 Malgun Gothic. font 파일은 재배포하지 않는다.

`tools/dashboard_assets.py`는 검증된 `dashboard.json`에서 card/chart/list 기준을 C++로 생성한다.
Qt는 QAbstractListModel과 QML, Slint는 bounded model/Flickable, ImGui는 직접 작성/clipper,
RmlUi는 C++ 상태와 DOM window를 사용한다. 서로 다른 가상화 방식은 아래 variant로 분리한다.

## 실제 결과와 증거

| 대상 | Dashboard 검사 | 관찰한 4개 구간의 행 수 | 관찰량과 가상화 variant |
|---|---|---|---|
| Qt Quick | 19/19 통과 | 13 / 10 / 11 / 10 | native ListView의 실제 delegate 객체; cache 포함 |
| Slint | 19/19 통과 | 12 / 12 / 12 / 12 | custom bounded model이 repeater에 공급한 행; native Flickable scrolling |
| Dear ImGui | 19/19 통과 | 10 / 10 / 10 / 10 | native ImGuiListClipper가 제출한 Selectable 호출 |
| RmlUi | 19/19 통과 | 12 / 12 / 12 / 12 | custom bounded DOM window의 실제 행 element |

네 구간은 처음, 목록 끝, 맨 위로 복귀, 좁은 창이다. 모델 크기는 모두 100,000이다.
각 스냅샷에서 최대 20행이라는 acceptance bound를 통과했다. 관찰된 최대는 13행이다.
공통 상한 20은 native cache·재배치 여유를 포함한다. custom window는 fixture의 overscan 2를 적용한다.
서로 다른 종류의 행 수이며 렌더링 객체 전체 수·최대 메모리·GPU 비용을 같은 척도로 측정한 것은 아니다.
Slint의 native ListView 자체를 검증했다고 해석하지 않는다. 두 custom variant는 보이는 구간과
overscan만 공급하며, 100,000개의 문자열/DOM/위젯을 먼저 만들고 숨기는 구현을 사용하지 않는다.

총 **Dashboard 검사 76개**, 각 대상 6장씩 **캡처 24장**, **색상 probe 64개**를 통과했다.
캡처는 wide dark, 끝 행 갱신, narrow dark/light, error light, 복구 후 wide light다.
같은 최종 소스로 기존 **Settings 76개 검사와 캡처 8장**도 통과했다.

최종 CTest **5/5 통과**:

1. domain fixture 계약.
2. Settings/Dashboard의 잘못된 host·capture 거부 및 stable ID 갱신 검사.
3. Python 도구 **34개** 회귀 검사.
4. 네 Settings의 통합 검사.
5. 네 Dashboard의 통합 검사.

근거:

- [최종 CTest receipt](../../benchmarks/results/dashboard/2026-10-28/contracts-02.json), [전체 로그](../../benchmarks/results/dashboard/2026-10-28/contracts-02.log).
- [Dashboard 종합 결과](../../benchmarks/results/dashboard/2026-10-28/matrix-02/summary.json).
- 상세 검사: [Qt](../../benchmarks/results/dashboard/2026-10-28/matrix-02/qt-checks.json), [Slint](../../benchmarks/results/dashboard/2026-10-28/matrix-02/slint-checks.json), [ImGui](../../benchmarks/results/dashboard/2026-10-28/matrix-02/imgui-checks.json), [RmlUi](../../benchmarks/results/dashboard/2026-10-28/matrix-02/rmlui-checks.json).
- [Settings 회귀 결과](../../benchmarks/results/dashboard/2026-10-28/settings-regression-02/summary.json).

원시 `*-run.json`은 실행 당시 source/fixture/binary 해시와 변경 여부, 기준 commit와 dirty 상태,
실제 command와 종료 결과를 보존한다. 최종 실행 중 source/binary 변경은 없다.
기준 commit은 직전 `0e3def4`이며 이번 소스는 당시 미커밋 상태였으므로 source manifest를 함께 본다.
CTest 고유 디렉터리의 JSON/PNG를 보관 디렉터리로 그대로 복사했다. receipt의 command는 원래 실행 경로다.
PPM 원본은 로컬에 남기고 Git에는 lossless PNG를 보관한다. 원시 결과의 줄바꿈과 byte hash도 보존한다.
장비 metadata는 2026-10-27 inventory를 참조하며, 이번 결과는 Release/MSVC 19.44 Windows 실행이다.

## D1~D4와 입력 판정

| 항목 | 검사 내용 | 결과 |
|---|---|---|
| D1 cards/chart | 실제 UI에 전달된 card 값 3개와 chart 값 8개, 캡처와 공통 색상 | 통과 |
| D2 가상 목록 | 100k 모델의 bounded 공급/생성/제출 행, End→마지막 행 실제 pointer 선택→갱신→Top→End | 통과; variant별 관찰량 구분 |
| D3 반응형 | 자기 창을 실제 800×900으로 줄여 sidebar/카드 열 전환, 1440으로 복구 | 통과 |
| D4 state | loading/ready/error의 배타적 표시, 실제 Retry 입력, 선택 유지, theme | 통과 |

자동 입력은 Qt QTest, Slint Window dispatch, ImGui IO queue, RmlUi Context를 통한다.
초기화와 window resize 외에 검사를 통과시키기 위해 control callback을 직접 호출하지 않는다.
Top/End 버튼은 각 host의 실제 scroll API를 호출한다. 이 결과로 OS wheel·touch·fling·스크롤 지연을 주장하지 않는다.
헤더/목록/카드 좌표와 두 크기의 캡처를 검토했고, native skin·glyph metric·scrollbar의 차이는 남겨 뒀다.
색상 probe는 배경/카드/chart 일부 지점이며 전체 화면의 pixel equality나 접근성 대비 합격을 뜻하지 않는다.

| 대상 | wide light | narrow light | 오류 복구 이전 상태 |
|---|---|---|---|
| Qt | [wide](../../benchmarks/results/dashboard/2026-10-28/matrix-02/qt-wide-light.png) | [narrow](../../benchmarks/results/dashboard/2026-10-28/matrix-02/qt-narrow-light.png) | [error](../../benchmarks/results/dashboard/2026-10-28/matrix-02/qt-error-light.png) |
| Slint | [wide](../../benchmarks/results/dashboard/2026-10-28/matrix-02/slint-wide-light.png) | [narrow](../../benchmarks/results/dashboard/2026-10-28/matrix-02/slint-narrow-light.png) | [error](../../benchmarks/results/dashboard/2026-10-28/matrix-02/slint-error-light.png) |
| ImGui | [wide](../../benchmarks/results/dashboard/2026-10-28/matrix-02/imgui-wide-light.png) | [narrow](../../benchmarks/results/dashboard/2026-10-28/matrix-02/imgui-narrow-light.png) | [error](../../benchmarks/results/dashboard/2026-10-28/matrix-02/imgui-error-light.png) |
| RmlUi | [wide](../../benchmarks/results/dashboard/2026-10-28/matrix-02/rmlui-wide-light.png) | [narrow](../../benchmarks/results/dashboard/2026-10-28/matrix-02/rmlui-narrow-light.png) | [error](../../benchmarks/results/dashboard/2026-10-28/matrix-02/rmlui-error-light.png) |

## 발견한 문제와 수정

- Qt delegate는 QObject 부모 탐색만으로 찾을 수 없어 실제 visual child tree를 순회해 센다.
  currentIndex=-1로 설정해 미선택 선두 행이 current item으로 유지되는 영향도 피했다.
- Slint의 명시적 width/height가 이 host의 크기를 고정했다. preferred size와 최소 크기로 바꿨다.
  초기 light 캡처가 native 전환 중이었으므로, 테마 변경 후 모든 대상에서 최소 250ms 기다린다.
- RmlUi virtual canvas의 block/폭/높이를 명시해 글자 줄바꿈과 scrollbar로 잘못 전달되는 클릭을 수정했다.
  고정 버전의 sample backend는 ProcessEvents 밖의 동기 WM_SIZE를 context에 전달하지 않으므로,
  자기 창의 실제 client size를 UI context와 동기화한다.

초기 전체 실행은 [contracts-01](../../benchmarks/results/dashboard/2026-10-28/contracts-01.json)에 실패로 보존했다.
Dashboard/Settings는 통과했지만 기존 SDK export 회귀 검사 두 개에서 Windows WinError 5가 발생했다.
원인을 특정한 것은 아니며 GraphicsUI의 export 도구에서 Windows 오류 5/32/33에 한해
50/100/200/400ms, 최대 4회 재시도하도록 보완했다. 기존 destination이 생기면 중단하며 덮어쓰지 않는다.
회복·지속 실패·새 destination 등장·다른 권한 오류의 네 회귀 검사를 추가했다.
최종 `contracts-02`에서는 전체가 통과했다. GraphicsSDK 원본/lock/dependency는 변경하지 않았다.

## 재현과 남은 범위

README의 고정 dependency와 네 competitor build를 준비하고 interactive Windows desktop에서 실행한다.

```powershell
cmake --build out/competitors --config Release --parallel 2
ctest --test-dir out/competitors -C Release --output-on-failure
python tools/verify_dashboard.py --build out/competitors --configuration Release --compiler MSVC-19.44 --qt-prefix .deps/Qt/6.8.3/msvc2022_64 --environment benchmarks/results/environments/windows-2026-10-27-hardware.json --output benchmarks/results/dashboard/my-new-run
```

기존 output 디렉터리를 덮어쓰지 않는다. CTest는 매번 고유 하위 디렉터리를 만든다.
각 실행 파일의 `--dashboard`는 수동 조작 창을 열고, `--verify-dashboard <prefix>`는 검증과 캡처를 실행한다.
Qt runtime 경로와 output의 부모 디렉터리를 준비해야 한다. Python wrapper는 둘을 설정한다.

다음 작업은 **P1-04 Editor**다. RmlUi의 Editor를 구현하고 네 대상의 tree→inspector,
Ctrl+S, 실제 drag/drop 결과를 검증한다. P1-05의 Editor 검토도 남아 있다.
동적 삽입/삭제·reorder·가변 행 높이·비동기 데이터, OS 입력/IME/접근성, DPI·다중 모니터,
Linux/macOS, startup/CPU/GPU/메모리/지연·생산성은 별도다. 현재 host의 숨겨진 화면 초기화 비용과
native/custom 차이를 분리하기 전에는 runtime 순위를 제시하지 않는다. 최종 아키텍처도 계속 보류한다.

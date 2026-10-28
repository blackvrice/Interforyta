# Phase 1 구현 기록 — Settings 입력·포커스·공통 표현

검증일: **2026-10-27, Asia/Seoul**. 작업: **P1-02 완료(프레임워크 입력 계층), P1-05 Settings 범위 완료**.
Dashboard/Editor와 Phase 1 전체는 진행 중이다. OS 입력/IME/접근성 완료를 뜻하지 않는다.

후속 2026-10-28 [Dashboard 보고서](DASHBOARD_REPORT.md)에서 P1-03 공통 variant와 Settings 회귀를 검증했다.
아래의 다음 작업 설명은 이 Settings 검증 당시의 기록이다.
이후 [Editor 공통 기준선과 전체 회귀](EDITOR_REPORT.md)도 검증했다.

## 구현과 실제 결과

Qt Quick 6.8.3, Slint C++ 1.13.1, Dear ImGui 1.92.1, RmlUi 6.1의 독립 host에
공통 acceptance driver를 연결했다. 저장소의 고정 dependency와 Release/MSVC 19.44를 사용했다.
Qt는 QObject 속성과 QML control, Slint는 생성된 C++ API와 양방향 속성,
ImGui는 C++ state와 IO event queue, RmlUi는 data model/DirtyVariable과 Context 입력을 사용한다.
공통 helper는 기대 결과와 검사 순서를 공유하며 각 framework의 state/layout/rendering을 대체하지 않는다.

| 대상 | 기능 검사 | dark/light | 공통 배경·패널 색상 | 입력 경로 |
|---|---|---|---|---|
| Qt Quick | 19/19 통과 | 1000×700 각 1장 | 4/4 지점 일치 | QTest mouse/key, QKeyEvent 확정 문자열 |
| Slint | 19/19 통과 | 1000×700 각 1장 | 4/4 지점 일치 | Window pointer/key dispatch |
| Dear ImGui | 19/19 통과 | 1000×700 각 1장 | 4/4 지점 일치 | IO mouse/key/UTF-8 event queue |
| RmlUi | 19/19 통과 | 1000×700 각 1장 | 4/4 지점 일치 | Context mouse/key/text processing |

총 **76개 기능 검사, 캡처 8장, 색상 16개 지점**이다.
별도 CTest 4개는 fixture domain, 잘못된 host 거부, Python 도구 26개 회귀 검사,
네 UI의 통합 입력 검사이며 모두 통과했다. SDK GPU 검사를 이번 run에 포함했다고 주장하지 않는다.

실행 증거:

- [CTest 실행 receipt](../../benchmarks/results/settings/2026-10-27/contracts-01.json), [전체 로그](../../benchmarks/results/settings/2026-10-27/contracts-01.log)
- [네 대상 종합 결과](../../benchmarks/results/settings/2026-10-27/matrix-01/summary.json)
- 상세 검사: [Qt](../../benchmarks/results/settings/2026-10-27/matrix-01/qt-checks.json), [Slint](../../benchmarks/results/settings/2026-10-27/matrix-01/slint-checks.json), [ImGui](../../benchmarks/results/settings/2026-10-27/matrix-01/imgui-checks.json), [RmlUi](../../benchmarks/results/settings/2026-10-27/matrix-01/rmlui-checks.json)

각 `*-run.json`은 실행 전/후 source·fixture·실행 파일 해시, 당시 기준 commit와 dirty 상태,
실제 command, 장비 receipt, 종료 결과를 보존한다. source 변경과 실행 파일 변경은 모두 false다.
기준 commit은 직전 commit이며 이 변경은 당시 미커밋 상태였으므로 source hash와 함께 해석한다.
CTest의 고유 output 디렉터리에서 JSON/PNG를 `matrix-01`로 그대로 복사했다.
receipt의 command 경로는 원래 실행 위치이며, PNG/검사 JSON의 SHA-256은 복사 후에도 같다.
PPM 원본은 로컬에 보존하고 Git에는 손실 없는 PNG를 보관한다.
Settings 결과 파일은 Git 줄바꿈 변환을 끄고 원래 바이트를 보존한다.

## S1~S7 판정 범위

| 요구 | 확인한 동작 | 판정 |
|---|---|---|
| S1 controls | slider, notification, combo, username, theme, Save의 실제 logical bounds | 통과 |
| S2 event→model | pointer로 volume=75와 notification=false, Down/Enter로 한국어 선택 | 통과 |
| S3 model→view | C++에서 33/false/日本語/From C++ 설정 후 실제 control 값 확인 | 통과 |
| S4 validation | Ctrl+A/Backspace로 비우기, 33 codepoints 입력 후 Save 거부·오류 표시·저장 수 0 | 통과 |
| S5 UTF-8 | 확정 문자열 홍길동을 입력 API로 전달하고 C++ 값·화면 확인 | 통과; IME composition 별도 |
| S6 theme | 초기 dark와 Space 후 light, 화면 크기·배경·패널 probe와 캡처 | 통과; native skin 차이 있음 |
| S7 focus | username의 focus, Tab→theme, Space, Tab→Save, Space 저장 | 통과; 전체 OS 탐색·접근성 별도 |

마지막 저장은 `settings.json`이 생성한 expected의 **모든 필드**와 비교한다.
빈 값/길이 초과 시 저장 수가 증가하지 않아야 하며, 유효 저장 후 오류가 사라져야 한다.
keyboard 입력 전에 각 control callback을 직접 호출해 성공 결과를 만드는 방식은 사용하지 않는다.
model→view 검사와 초기화에서는 의도적으로 C++ state setter를 사용한다.
잘못된 geometry/binding/input/validation/focus와 capture 실패가 완료 결과를 만들지 못하는
12개 단계의 negative host 검사를 추가했다. 누락·중복·실패·미완료 JSON과 잘못된 테마/크기의 캡처도 거부한다.

## 공통 표현과 별도 variant

`settings-presentation.json` revision 1과 `tokens.json`에서 공통 C++ style과 RmlUi CSS를 생성한다.
창 1000×700, 패널 (16,16,532,568), control 행 위치·폭·높이, 제목/label 위치,
Malgun Gothic, 본문 16px/제목 28px 선언을 맞췄다. toggle은 native label 폭이 달라
x와 수직 중심을 비교하고 허용 폭·최소 높이를 기록한다. 실제 bounds는 각 검사 JSON에 있다.
공통 배경 (900,650)과 패널 (536,200)의 두 theme RGB는 정확히 일치해야 한다.
두 점의 일치는 화면 전체가 같은 픽셀이라는 증거가 아니다.

아래 차이는 **서로 다른 native control variant**로 보존한다. 같은 skin이라는 전제로 timing을 합치지 않는다.

- Qt Basic: slider 손잡이·combo indicator·checkbox 크기·focus border가 다른 대상과 다르다.
  dark combo indicator의 대비와 전체 사용자 경험 평가는 후속 UX 시험에 남긴다.
- Slint Fluent: native widget의 font weight/내부 글자 크기·여백·accent가 framework palette를 따른다.
  공통 panel/label 색상과 widget 내부 theme를 구분한다.
- ImGui: 같은 font 파일/명목상 px에도 rasterizer의 glyph metric 때문에 글자가 상대적으로 작아 보인다.
  slider 숫자, checkbox 크기, native navigation highlight도 다르다. 밝은 테마의 control 경계를 보이도록 border를 추가했다.
- RmlUi: 단순 CSS control skin이며 checkbox는 채움으로 상태를 표현한다. combo popup은 dark CSS variant다.
  값 속성만으로 글자가 표시되지 않던 Save를 실제 child text로 수정했다.

모든 화면에서 label과 한국어 문자열, Save, 저장 수를 시각 확인했다.
font 파일은 시스템 설치물이며 재배포하지 않는다. OS DPI별 물리 크기·다중 모니터·고대비 모드·다른 font 환경은 미검증이다.

| 대상 | dark 캡처 | light 캡처 |
|---|---|---|
| Qt | [dark](../../benchmarks/results/settings/2026-10-27/matrix-01/qt-dark.png) | [light](../../benchmarks/results/settings/2026-10-27/matrix-01/qt-light.png) |
| Slint | [dark](../../benchmarks/results/settings/2026-10-27/matrix-01/slint-dark.png) | [light](../../benchmarks/results/settings/2026-10-27/matrix-01/slint-light.png) |
| ImGui | [dark](../../benchmarks/results/settings/2026-10-27/matrix-01/imgui-dark.png) | [light](../../benchmarks/results/settings/2026-10-27/matrix-01/imgui-light.png) |
| RmlUi | [dark](../../benchmarks/results/settings/2026-10-27/matrix-01/rmlui-dark.png) | [light](../../benchmarks/results/settings/2026-10-27/matrix-01/rmlui-light.png) |

## 재현

README의 pinned dependency 준비/네 competitor 빌드 후 interactive Windows desktop에서 실행한다.
CTest는 네 competitor가 모두 활성화되면 통합 검사를 등록하고 Qt prefix를 자동 전달한다.
반복 CTest 실행은 고유 하위 디렉터리를 만들어 기존 증거를 보존한다.

```powershell
cmake --build out/competitors --config Release --parallel 2
ctest --test-dir out/competitors -C Release --output-on-failure

# 별도의 보관할 결과 디렉터리로 실행; output은 아직 존재하지 않아야 한다.
python tools/verify_settings.py --build out/competitors --configuration Release --compiler MSVC-19.44 --qt-prefix .deps/Qt/6.8.3/msvc2022_64 --environment benchmarks/results/environments/windows-2026-10-27-hardware.json --output benchmarks/results/settings/my-new-run
```

각 host의 `--verify-settings <prefix>`도 사용할 수 있다. 부모 디렉터리를 미리 준비해야 한다.
Qt runtime 경로는 README 설정을 따른다. host가 성공해도 JSON이나 image probe가 실패하면 matrix는 실패한다.
UI가 닫히거나 중간 단계가 실패하면 완료로 처리하지 않으며 runner가 timeout도 기록한다.
개발 중 Slint는 track 클릭이 손잡이 이동 범위와 다른 full-width mapping임을 확인해 입력 좌표를 수정했다.
관련 debug 결과는 `out/settings-debug`에 있으며 통제된 생산성 시간으로 환산하지 않았다.

## 해석과 다음 작업

이번 결과는 프레임워크 입력 계층의 Settings acceptance다. OS 입력 전달·한글 조합/caret,
스크린 리더·접근성 tree, UI 지연·GPU time·메모리·생산성 milestone은 미측정이다.
process wall time은 고정 test interval과 시작/종료를 포함하므로 순위나 TTFI로 사용하지 않는다.
actual runtime backend는 receipt에서 null이며 backend 동등성을 주장하지 않는다.

다음은 **P1-03/P1-04**: RmlUi Dashboard/Editor를 보완하고 네 대상의 100k list bounded rows,
반응형 배치·loading/error/Retry, tree→inspector·Ctrl+S·drag/drop 결과를 같은 방식으로 검사한다.
Settings의 입력 검증 통과로 G1 전체나 최종 아키텍처를 승인하지 않는다.

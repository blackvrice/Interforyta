# Phase 1 M1 Dashboard 변경 실험

실행일: **2026-10-28 · Asia/Seoul**. **P1-06의 등록된 변경 범위 검증 완료**.
P1-08/09/10에는 탐색 근거를 추가했으며, 사람군·반복 실험이나 G1 전체를 완료한 것은 아니다.
최종 작성 문법과 제품용 아키텍처는 계속 보류한다.

## 변경과 기능 검증

원래 Settings/Dashboard/Editor fixture를 보존하고 `--m1-dashboard` 모드를 추가했다.
각 프레임워크의 기본 작성 방식으로 MetricCard를 추출했다. Qt QML component, Slint component,
ImGui draw component, RmlUi element component다. 공통 UI 엔진으로 대체하지 않았다.

| 요구 | 확인한 결과 |
|---|---|
| accent | dark/light 모두 #a778ed, 실제 chart 픽셀 확인 |
| medium spacing | card 하단에서 chart 영역 상단까지 16→20px; wide main x=268 |
| 본문 | 16→18px; glyph metric/native skin 차이는 별도 |
| component 재사용 | 같은 MetricCard를 네 카드에 사용; 기본 Dashboard도 이 component를 사용 |
| Latency | 초기 24ms → 실제 Update latency 버튼 → C++ 상태 42ms → 카드 표시 갱신 |
| 반응형 | 1440×900에서 4열, 800×900에서 2열×2행; 400px list viewport 유지 |
| 기존 기능 | 100k bounded list의 마지막 행 선택, theme, Connection lost/Retry, wide 복귀 |

800px 반응형과 Connection lost/Retry는 기존 구현의 회귀 검증이다. 신규 기능으로 집계하지 않는다.
Slint/RmlUi의 목록은 custom bounded window, Qt/ImGui는 기존 native 가상화 variant다.
기본 위젯의 선택/hover/focus 색상은 native skin이며 chart/token 일치와 구분한다.

네 대상 각각 **19/19**, 합계 **M1 검사 76개**를 통과했다. 각 대상의 wide dark, 값 갱신 dark,
narrow dark, narrow light, error light, wide light **캡처 6장씩 총 24장**, 색상 probe **64개**를 통과했다.
probe는 공통 배경·surface·chart 일부이며 전체 pixel equality 검사가 아니다.

최종 통합 소스로 기존 Settings 76개, Dashboard 76개, Editor 76개도 통과했다.
합계 **UI 검사 304개**, **CTest 8/8**, **Python 도구 검사 46개**다.
최종 회귀의 PNG는 기존 48장과 M1 24장을 합해 **72장**이며, trial 자체 캡처는 별도로 보존했다.

## 사전 등록과 경과 기록

기능 기준선은 `1ba02ee`, 공통 프로토콜/도구 등록 commit은 `ccc71e4`다.
[등록 문서](M1_PROTOCOL.md)와 [fixture](../../fixtures/m1-dashboard.json)를 먼저 고정했다.
각 대상은 source가 commit된 상태에서 begin을 기록하고 해당 프레임워크 폴더만 변경했다.
build → UI acceptance → 캡처 시각 검토 → finish를 수행한 뒤 commit하고 다음 대상으로 이동했다.
active trial 동안 공통 oracle을 수정하지 않았다. 최종 통합 wrapper는 모든 trial을 끝낸 후 추가했다.

아래 값은 **begin→finish의 monotonic 경과 시간**이다. 구현·추론·도구·대기·실패·빌드·검사·검토가 포함된다.
공통 준비/설치/이전 학습과 active edit time은 미측정이다. 한 AI 에이전트의 고정 순서, 각 n=1이다.
**생산성 순위나 사람의 작업 시간으로 사용하지 않는다.** Slint에는 문맥 복구와 실행 재개 대기가 포함된다.

| 순서/대상 | 경과 초 | build process 초 | acceptance process 초 | 변경 파일 / 추가·삭제 행 | 구현 commit |
|---|---:|---|---:|---|---|
| 1 Qt Quick | 112.929 | 성공 19.838 | 24.405 | 4 / +54 −15 | `8cfe926` |
| 2 Slint | 547.289 | 실패 2.419 → 성공 20.324 | 3.366 | 3 / +56 −17 | `aab566c` |
| 3 Dear ImGui | 67.273 | 성공 7.705 | 3.215 | 3 / +46 −10 | `8c15509` |
| 4 RmlUi | 77.891 | 성공 10.515 | 2.488 | 3 / +49 −10 | `51f9cac` |

시간은 반올림 표시이며 event JSON에 원래 값이 있다. process 시간은 Python 검증/이미지 처리와 종료도
포함하므로 preview latency, TTFI, UI frame time 또는 GPU time이 아니다. 특히 Qt acceptance 시간의
차이는 이 단일 실행으로 원인을 분리하지 않았고 성능 비교에 쓰지 않는다.
LOC는 해당 trial의 framework source diff이며 generated/vendor/공통 준비/테스트 코드는 제외했다.
짧게 압축된 코드 행 수나 파일 수를 복잡도 점수로 바꾸지 않는다.

Slint 첫 build는 binding에서 호출하는 layout 함수를 impure로 선언하여 실패했다.
compiler는 app.slint의 호출 위치와 `Call of impure function 'dashboard-card-rect'`를 보고했다.
`public pure function`으로 수정한 뒤 build와 acceptance가 통과했다. 이는 개발 중 발생한 진단 사례이며,
동일하게 주입한 오류를 각 대상에서 고치는 통제된 디버깅 과제/TTD 실험은 아니다.

| 대상 | 시작/실패/완료 journal | 검증된 원본 evidence | narrow light |
|---|---|---|---|
| Qt | [qt-01](../../benchmarks/results/m1/2026-10-28/qt-01) | [evidence](../../benchmarks/results/m1/2026-10-28/qt-01/acceptance-01/evidence.json) | [캡처](../../benchmarks/results/m1/2026-10-28/qt-01/acceptance-01/qt-narrow-light.png) |
| Slint | [slint-01](../../benchmarks/results/m1/2026-10-28/slint-01) | [evidence](../../benchmarks/results/m1/2026-10-28/slint-01/acceptance-01/evidence.json) | [캡처](../../benchmarks/results/m1/2026-10-28/slint-01/acceptance-01/slint-narrow-light.png) |
| ImGui | [imgui-01](../../benchmarks/results/m1/2026-10-28/imgui-01) | [evidence](../../benchmarks/results/m1/2026-10-28/imgui-01/acceptance-01/evidence.json) | [캡처](../../benchmarks/results/m1/2026-10-28/imgui-01/acceptance-01/imgui-narrow-light.png) |
| RmlUi | [rmlui-01](../../benchmarks/results/m1/2026-10-28/rmlui-01) | [evidence](../../benchmarks/results/m1/2026-10-28/rmlui-01/acceptance-01/evidence.json) | [캡처](../../benchmarks/results/m1/2026-10-28/rmlui-01/acceptance-01/rmlui-narrow-light.png) |

## 관찰 범위와 provenance

Qt는 실제 QML component root와 scene bounds/font를 읽는다. ImGui는 MetricCard draw 호출 수와
제출한 item bounds/font를, RmlUi는 element metadata와 실제 box/computed font를 읽는다.
Slint는 generated public API의 font/layout 함수와 repeater model 입력 개수를 사용한다.
Slint의 private realized 객체 수/내부 Text 값을 직접 계수한 것은 아니며 source binding과 캡처 검토를
함께 사용한다. 네 component 관찰 방식이 같은 내부 비용/할당 계측이라는 뜻은 아니다.

각 journal은 이전 event SHA-256으로 연결한다. begin은 protocol/source/baseline binary와 clock/host,
attempt는 실제 command·출력·종료·source/binary hash, finish는 최종 evidence/hash/diff를 저장한다.
완료 시 source 범위, 최신 acceptance, binary 동일성, clock/host 연속성을 다시 검사했다.
파일 덮어쓰기, 중간 event 변조, 미완료/실패 acceptance, 범위 밖 source 변경, clock 단절 등을 거부하는
Python 검사 8개와 잘못된 M1 상태를 거부하는 C++ 부정 검사를 추가했다.
이 hash chain은 로컬 기록의 일관성 검사이며 외부 timestamp 서명이나 독립 평가자의 관찰은 아니다.

순차 실행이므로 이전 trial의 전체 source manifest는 이후 대상 구현이 추가된 최종 tree와 다르다.
각 trial은 해당 시점의 commit+manifest로 재현하고, 최종 tree의 검증은 아래 별도 회귀 기록을 사용한다.
후속 공통 wrapper/configuration 옵션 추가는 trial 시간을 다시 계산하거나 옛 evidence를 변경하지 않았다.
원시 JSON/PNG는 바이트를 보존한다. receipt의 절대 경로는 실행 당시 경로이며 clone에서는 새 결과 경로로
실행한다. PPM과 외부 설치물/시스템 font는 Git에 포함하지 않는다.

- [최종 build receipt](../../benchmarks/results/m1/2026-10-28/final-build-01.json)
- [최종 CTest receipt](../../benchmarks/results/m1/2026-10-28/final-contracts-01.json)
- [최종 M1 matrix](../../benchmarks/results/m1/2026-10-28/final-m1-01/summary.json)
- [Settings 회귀](../../benchmarks/results/m1/2026-10-28/final-settings-01/summary.json), [Dashboard 회귀](../../benchmarks/results/m1/2026-10-28/final-dashboard-01/summary.json), [Editor 회귀](../../benchmarks/results/m1/2026-10-28/final-editor-01/summary.json)

## 재현과 다음 단계

고정 dependency를 준비한 interactive Windows desktop에서 실행한다. Qt runtime과 시스템 Malgun Gothic이
필요하며 버전/설치 절차는 README를 따른다. 현재 실행 환경은 Windows Release/MSVC 19.44와
[장비 inventory](../../benchmarks/results/environments/windows-2026-10-27-hardware.json)다.

```powershell
cmake --build out/competitors --config Release --parallel 2
ctest --test-dir out/competitors -C Release --output-on-failure
python tools/verify_m1_matrix.py --build out/competitors --configuration Release --qt-prefix .deps/Qt/6.8.3/msvc2022_64 --output benchmarks/results/m1/my-new-run
```

각 host의 `--verify-m1 <새 prefix>`로 단독 검증할 수도 있다. wrapper와 CTest는 고유 결과를 보존한다.
새 생산성 실험은 새로운 변경 요구/기준선/순서/cohort를 먼저 등록해야 한다.
이미 구현된 M1을 다시 실행하는 것은 회귀 검사이며 최초 변경의 prospective TTM을 대신하지 않는다.

다음은 **P1-08~10의 동일 주입 오류 디버깅 trial과 진단 비교**를 사전 등록하는 일이다.
사람군·반복/순서 교차·설치/최초 구현 milestone은 미실행으로 유지한다. 이어서 P1-11~15의
측정 구간을 통일한 startup/list/idle 반복 실험을 준비한다. OS IME/접근성/DPI, Linux/macOS,
제품용 GPU renderer와 최종 아키텍처는 이번 결과로 검증하지 않았다. GraphicsSDK 원본은 수정하지 않았다.

후속 P1-09에서 당시 파일별 diff를 구현 커밋과 대조하고 MetricCard·Latency 전달의 수동 작성 범위를 비교했다. [P1-09 코드와 진단 비교](COMPLEXITY_DIAGNOSTICS_REPORT.md)

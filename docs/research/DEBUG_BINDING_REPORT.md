# D1 Latency binding 오류 검출·복구 결과

검증일: **2026-10-28 · Asia/Seoul**. 네 프레임워크에서 알려진 stale binding 결함의 검출과
원본 복구를 확인했다. P1-08~10에 제한된 근거를 추가했으며 blind 디버깅/생산성 비교 전체와 G1은 미완료다.

## 실제 수행 결과

기능 기준선은 M1 완료 `4b59475`, [사전 등록](DEBUG_BINDING_PROTOCOL.md)과 도구 commit은 `12202be`다.
[기계 판독 과제](../../fixtures/debug-binding.json)에 위치·정상/오류 문자열·검사 기준·순서를 먼저 고정했다.
Qt Quick → Slint → Dear ImGui → RmlUi의 고정 순서로 각 n=1 실행했다.

대상별 정상 build/M1 acceptance → 한 source site 주입 → 정상 build → 실제 pointer 입력으로 오류 검출 →
원래 source 바이트 복구 → 정상 build/M1 acceptance를 수행했다. 주입한 오류를 기본 소스에 남기지 않았다.
네 대상 모두 다음을 확인했다.

- 초기 카드 24ms, 실제 Update latency 버튼 후 **C++ 상태 42ms / 관찰 카드 24ms**.
- 기존 M1 검사에서 `M.model-update`까지 통과하고 **`M.render-update`만 실패**. exit code는 1이다.
- timeout, crash, 다른 assertion 실패, 미완료 process를 검출 성공으로 인정하지 않았다.
- 정상 코드를 바이트 단위로 복구한 뒤 **M1 19/19와 캡처 6장** 재통과.
- 전체 source manifest가 각 cycle 시작 시점과 동일하고 journal/receipt/patch/capture hash가 일치했다.

| 대상 | 주입한 내부 원인 | 오류 시 관찰 | 복구 후 |
|---|---|---|---|
| Qt Quick | latency setter의 QObject notification 생략 | C++ 42, QML card 24 | notify 복원, card 42 |
| Slint | latency 변수는 갱신하되 VectorModel row 갱신 생략 | C++ 42, repeater model/card 24 | row 갱신 복원, card 42 |
| Dear ImGui | draw label이 현재 latency 대신 초기 상수 24를 읽음 | C++ 42, 제출 label 24 | 현재 상태 참조 복원, card 42 |
| RmlUi | element binding에 현재 latency 대신 초기 상수 24를 전달 | C++ 42, element/card 24 | 현재 상태 전달 복원, card 42 |

**같은 관찰 현상이며 같은 내부 결함은 아니다.** retained notification 누락과 immediate draw의 잘못된
상태 참조를 같은 구현 메커니즘으로 분류하지 않는다. native/custom 목록 variant도 기존 M1과 같다.
Slint의 card 관찰은 public repeater model 입력과 캡처이며 private Text 객체 직접 조회가 아니다.

## 진단 근거와 개선

기존 M1 assertion은 표시 갱신 실패를 감지했지만 실패 JSON에 실제 카드 문자열은 없었다.
이번에 **관찰 카드 배열과 실패 캡처 성공 여부**를 추가하고 실패 시 화면을 보존하도록 했다.
모델이 바뀌지 않은 오류와 모델은 바뀌었으나 카드가 남은 오류를 분리할 수 있다.
원래 M1 합격 기준과 성공 경로는 유지했다.

등록한 네 결함은 모두 컴파일 가능한 동작 오류다. 실제 build가 성공했고 UI 검사 stderr는
`M.render-update: Updated C++ value reaches card text`를 보고했다. 별도 JSON의 model 42/card 24와
화면을 함께 읽어 원인을 좁힌다. 이 진단은 프레임워크 자체의 오류 설명이 아니라 공통 검사 도구의 진단이다.
이 사례로 native debugger, IDE 또는 framework 진단 품질의 우열을 평가하지 않는다.

source injection은 등록 문자열이 정확히 한 곳에 일치할 때만 허용했다. 복구는 현재 파일이 주입한
바이트와 일치할 때만 수행하며 다른 사람이 수정한 파일은 덮어쓰지 않는다. Python 방어 검사 **8개**는
다른 종료 원인/복수 실패/잘못된 관찰값/누락된 캡처 flag/중복 검사/모호한 주입/경로 이탈/동시 수정을 거부한다.
복구 도구의 오류 처리는 일반 process/검증 실패에 대한 것이며 강제 process 종료에 대한 복구 보장은 아니다.

| 대상 | 실패 캡처 | 복구 후 42ms | 원시 cycle |
|---|---|---|---|
| Qt | [24ms](../../benchmarks/results/debug-binding/2026-10-28/qt-01/broken-ui/qt-failure.png) | [42ms](../../benchmarks/results/debug-binding/2026-10-28/qt-01/repaired-ui/qt-bound-dark.png) | [summary](../../benchmarks/results/debug-binding/2026-10-28/qt-01/summary.json) |
| Slint | [24ms](../../benchmarks/results/debug-binding/2026-10-28/slint-01/broken-ui/slint-failure.png) | [42ms](../../benchmarks/results/debug-binding/2026-10-28/slint-01/repaired-ui/slint-bound-dark.png) | [summary](../../benchmarks/results/debug-binding/2026-10-28/slint-01/summary.json) |
| ImGui | [24ms](../../benchmarks/results/debug-binding/2026-10-28/imgui-01/broken-ui/imgui-failure.png) | [42ms](../../benchmarks/results/debug-binding/2026-10-28/imgui-01/repaired-ui/imgui-bound-dark.png) | [summary](../../benchmarks/results/debug-binding/2026-10-28/imgui-01/summary.json) |
| RmlUi | [24ms](../../benchmarks/results/debug-binding/2026-10-28/rmlui-01/broken-ui/rmlui-failure.png) | [42ms](../../benchmarks/results/debug-binding/2026-10-28/rmlui-01/repaired-ui/rmlui-bound-dark.png) | [summary](../../benchmarks/results/debug-binding/2026-10-28/rmlui-01/summary.json) |

실패/복구 캡처 쌍 8장을 시각 검토했다. 자동 cycle의 baseline 24장, 실패 경로 8장, 복구 24장으로
총 **56장**을 보존했다. 실패 캡처의 크기/배경/surface/accent도 확인했다. 문자열 검사는 각 adapter의
관찰값과 source binding에 의존하며 screenshot의 OCR이나 전체 pixel equality 검사는 아니다.

## 시간의 의미

주입 위치와 정답을 알고 자동으로 원래 바이트를 복원한 실험이다.
**TTD, 사람의 디버깅 시간, active edit time은 null**이며 생산성 순위가 없다.
아래 시간은 정상 확인부터 주입·검출·복구·재검증까지의 자동 cycle 경과다.
시각 검토는 자동 cycle 후 별도로 수행했다. 공통 준비/학습은 미측정·제외했다.

| 대상 | cycle 경과 초 | 주입 후 build 초 | 오류 UI process 초 | 복구 build 초 | 복구 acceptance process 초 |
|---|---:|---:|---:|---:|---:|
| Qt | 97.537 | 15.247 | 1.623 | 13.098 | 16.800 |
| Slint | 49.265 | 11.585 | 1.188 | 11.283 | 4.422 |
| ImGui | 42.757 | 10.435 | 1.067 | 9.577 | 3.462 |
| RmlUi | 42.271 | 9.671 | 0.747 | 10.089 | 3.665 |

표는 반올림 값이다. cycle에는 표에서 생략한 baseline build/UI와 hash/도구 작업도 포함된다.
process 시간은 startup·스크립트·캡처 처리·종료까지 포함하므로 UI latency/TTFI/GPU time이나
framework 수정 능력의 지표가 아니다. 고정 순서 n=1과 서로 다른 내부 결함은 순위 해석을 제한한다.

## 최종 회귀와 재현

전체 build 성공 후 **CTest 9/9**, Python 도구 검사 **54개**, Settings/Dashboard/Editor/M1의
**UI 검사 304개**를 통과했다. D1의 예상된 UI 거부 4건은 이 정상 회귀 수치와 별개다.
최종 통합 회귀 PNG 72장도 별도 보존했다.

- [D1 종합 결과](../../benchmarks/results/debug-binding/2026-10-28/summary.json)
- [전체 build](../../benchmarks/results/debug-binding/2026-10-28/final-build-01.json), [CTest receipt](../../benchmarks/results/debug-binding/2026-10-28/final-contracts-01.json), [로그](../../benchmarks/results/debug-binding/2026-10-28/final-contracts-01.log)
- [Settings](../../benchmarks/results/debug-binding/2026-10-28/final-settings-01/summary.json), [Dashboard](../../benchmarks/results/debug-binding/2026-10-28/final-dashboard-01/summary.json), [Editor](../../benchmarks/results/debug-binding/2026-10-28/final-editor-01/summary.json), [M1](../../benchmarks/results/debug-binding/2026-10-28/final-m1-01/summary.json)

Windows Release/MSVC 19.44와 README의 고정 dependencies/system font를 사용했다.
환경은 [기존 장비 inventory](../../benchmarks/results/environments/windows-2026-10-27-hardware.json)를 참조한다.
receipt는 실행 당시 절대 경로, source/binary/fixture hash와 commit/dirty 상태를 담는다.
source는 `12202be`이며 문서의 기존 사용자 수정과 추가 결과는 dirty 상태로 기록된다.
raw JSON/PNG/patch는 바이트를 보존하며 PPM/외부 설치물/font는 Git에서 제외한다.
hash chain은 로컬 일관성 검사이며 외부 서명/독립 평가자의 관찰이 아니다.

interactive Windows desktop에서 source를 commit하고 새 output 경로를 사용한다.
등록한 source 문자열이 바뀐 이후 버전에서는 당시 commit을 사용하거나 별도 새 과제를 등록한다.
소스를 일시 변경하는 실험이므로 일반 CTest는 이 cycle을 자동 실행하지 않는다.

```powershell
python tools/debug_binding_trial.py --framework qt-quick --build out/competitors --qt-prefix .deps/Qt/6.8.3/msvc2022_64 --output benchmarks/results/debug-binding/my-new-qt-run
cmake --build out/competitors --config Release --parallel 2
ctest --test-dir out/competitors -C Release --output-on-failure
```

같은 CLI의 framework를 slint/dear-imgui/rmlui로 바꾸어 등록 순서대로 실행한다.
성공 판정은 의도한 단 하나의 실패와 정확한 source 복구 및 최종 acceptance를 모두 요구한다.
강제 중단 후에는 실제 source/실행 파일 상태를 확인하고 복구·재빌드한 뒤 새 경로로 실행한다.

다음은 **P1-11~15 runtime 실험 준비**다. startup/생성/list/idle workload, 공통 계측 경계,
warmup·반복·통계·결측 정책을 먼저 고정한다. native/custom 차이와 backend 구간이 다른 CPU samples를
같은 성능 순위로 합치지 않는다. 제품용 Core/GPU renderer, OS IME/접근성, 최종 작성 방식과 G1은 계속 보류한다.
GraphicsSDK 원본과 기존 사용자 수정은 보존했다.

후속 P1-09에서 이 D1 기록을 다시 대조하고, 같은 MetricCard의 미정의 입력과 타입 오류를 네 도구에서 검증했다. [P1-09 코드와 진단 비교](COMPLEXITY_DIAGNOSTICS_REPORT.md)

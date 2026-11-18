# GraphicsUI 작업별 상세 현황

기준일: **2026-11-18 · Asia/Seoul**. [전체 로드맵](ROADMAP.md)과 함께 갱신한다.

현재 90개 작업은 **완료26 · 진행중9 · 미진행55**다. 완료는 각 행에 명시한 실험 범위의 완료다.
제품용 GraphicsUI Core·GPU UI·IME·접근성이 완성됐다는 뜻이 아니다.
진행중은 실제 구현 부족, 검증 부족, 비교 조건 부족, 사용자 환경 대기를 아래에서 구분한다.

<a id="current"></a>
## 현재 작업과 다음 작업

| 구분 | 작업 | 실제 상태 |
|---|---|---|
| ▶ 다음 개발 포커스 | [P2-06 컴포넌트 상태·수명](#p2-06) | **진행중**. 중첩 6경로는 검증했다. 일반 mount·구독·비동기 효과와 retained/immediate 구조 변경 비용을 검증해야 한다. |
| 이번 요청에서 수행한 작업 | [P2-07 상태 모델 비교](#p2-07) | **완료**. 4개 모델의 상태·파생값·알림 순서와 구독 수명 검증, 비계측 표본 2,700개. |
| 현재 실행 / 다음 구현 | P2-07 검증 완료 / P2-06 일반 수명 실험 대기 | CTest 132개·Python 430개 통과. P2-06 일반 수명·구조 변경 비교의 사전 등록이 대기 중이다. |
| 별도 환경 대기 | P1-12의 R3 idle 본 재측정 | PC 사용을 계속한다는 사용자 선택을 유지. 전경 유지 가능한 구간을 확보한 뒤 재개 |

`▶`는 다음 우선 관리 과제1개다. 실제 실행과 후속 구현의 착수 여부는 반드시 별도로 적는다.
작업을 시작·전환·완료할 때 이 표와 로드맵의 포커스 행을 함께 갱신한다.

## 진행중9개 — 끝난 부분과 미완료 이유

<a id="p1-08"></a>
### P1-08 변경·버그 수정·재사용 계측

- **끝난 부분:** 네 경쟁 대상의 M1 변경과 D1 주입 오류 검출/복구를 실행했다. M1의 사전 시작/종료·실패 시도와 D1 build/검사 기록이 있다.
- **완료하지 못한 이유:** D1은 오류 위치와 답을 알고 진행했다. 기록한 자동 cycle 경과는 사람이 원인을 찾는 TTD가 아니다. 동일 조건의 blind 진단·반복 변경 trial이 없다.
- **남은 작업:** 새 변경/오류 과제를 먼저 등록하고, 원인을 알려주지 않는 진단 절차·시작/종료 기준·실패 판정을 정한다. 순서 교차·반복 실행과 수정 파일 수/build/preview 지표를 모은다.
- **완료 판정:** 사전 등록 과제의 원시 시간·시도·diff·완료 검사와 반복 결과가 연결되고, TTM/TTD/자동 실행 시간을 구분한 비교 보고서가 있어야 한다.
- **지금 가능한 일:** 새 과제와 계측 도구 설계. 사람의 실제 진단·참여가 필요한 부분은 별도로 모집/실행해야 한다.
- **근거:** [M1](research/M1_REPORT.md), [D1](research/DEBUG_BINDING_REPORT.md), [G1 결측](research/PHASE1_REPORT.md).

<a id="p1-09"></a>
### P1-09 코드 복잡도·진단 품질 비교

- **끝난 부분:** 실제 후보/경쟁 구현과 M1 diff, Slint compiler 오류 사례, D1 검출/복구 자료를 확보했다.
- **완료하지 못한 이유:** 실제 코드가 있다는 것만으로 복잡도 비교가 끝나지는 않는다. generated/vendor 제외 범위, 같은 기능의 수동 작성량·개념 수·진단 품질을 통일한 최종 비교가 없다.
- **남은 작업:** 동일 기준선에서 수동/생성/외부 코드를 분리해 통계와 재사용 경계를 정리한다. 오류 메시지가 가리키는 위치·수정 가능성·추가 학습 부담을 같은 과제로 기록한다.
- **완료 판정:** source 범위와 재현 명령이 있는 비교표, 진단 원문/수정 근거, 한계 보고서가 있어야 한다. LOC 하나만으로 우열을 내리지 않는다.
- **지금 가능한 일:** 소스 범위 분류·정적 통계·진단 자료 정리. 전경 유지가 필요 없다.
- **근거:** [M1의 diff·진단 한계](research/M1_REPORT.md), [D1 진단 범위](research/DEBUG_BINDING_REPORT.md), [공정성 규약](research/07-FAIRNESS-AND-MEASUREMENT.md).

<a id="p1-10"></a>
### P1-10 AI·사람군과 순서 편향 통제

- **끝난 부분:** 단일 AI 실행의 과제/시도/순서·실패 기록과 해석 한계를 남겼다. 반복·warmup·공정성 규약도 있다.
- **완료하지 못한 이유:** 실제 사람군과 독립된 여러 실행자가 없다. 고정 순서 n=1 자료로 학습 효과·순서 효과·실행자 차이를 분리할 수 없다.
- **남은 작업:** 참여군·경험 수준·도구/모델/프롬프트 조건과 과제 배정/순서를 등록하고 교차·반복 trial을 수행한다. 사람군 미실행을 AI 결과로 대체하지 않는다.
- **완료 판정:** 등록한 군/순서/반복의 실제 기록이 있고, 누락·실패·경험 차이를 포함한 분석이 있어야 한다.
- **지금 가능한 일:** 실험 설계와 기록 도구. 실제 사람군 결과는 참여자가 있어야 확보할 수 있다.
- **근거:** [공정성 규약](research/07-FAIRNESS-AND-MEASUREMENT.md), [M1](research/M1_REPORT.md), [G1](research/PHASE1_REPORT.md).

<a id="p1-11"></a>
### P1-11 시작·생성·배치·상태 구간 계측

- **끝난 부분:** R1 새 process40개의 시작→상태 관찰 자료와 R4의 100/1k/10k 생성·배치·갱신·제거 관찰을 확보했다.
- **완료하지 못한 이유:** 시작 marker나 request→RGB 시간에는 host·adapter·관찰·렌더 준비 비용이 섞인다. 이를 순수 생성/layout/state 비용이나 실제 첫 표시/상호작용 시간으로 쓸 수 없다. 표시 경로의 구간 확정도 남았다.
- **남은 작업:** 각 구간의 시작/종료 지점을 명시하고 대상별 지원/미지원 관찰을 대응시킨다. 실제 표시 경로와 화면 밖 경로를 나누어 pilot·반복 검증한다.
- **완료 판정:** 등록된 구간별 raw sample·warmup·정확성·경로/환경 정보와 재계산 가능한 통계가 있어야 한다. 다른 범위의 시간을 같은 지표로 합치지 않는다.
- **지금 가능한 일:** 계측 경계/도구 보강과 화면 밖 검증. 실제 창 표시 검증은 별도 desktop 구간이 필요하다.
- **근거:** [R1](research/RUNTIME_STARTUP_REPORT.md), [R4](research/RUNTIME_COMPONENTS_REPORT.md), [R4 규약](research/RUNTIME_COMPONENTS_PROTOCOL.md).

<a id="p1-12"></a>
### P1-12 목록·animation·idle 측정

- **끝난 부분:** R2의 10k/100k 목록 요청36,000개와 native/custom bounded row 구분을 검증했다. R3 idle 계측 구현과 pilot-06의12개 window 검증도 끝났다.
- **완료하지 못한 이유:** R3 본 실행은 전경 이탈·중간 종료·gate timeout으로 실패해 세 회차를 갖춘 조합이0개다. 사용자가 PC 사용을 계속하기로 하여 재측정을 보류했다. 연속 animation/스크롤 ANIM 과제도 남았다.
- **남은 작업:** 전경 유지 가능한 구간에서 새 pilot을 통과하고 새 ID로12-process/36-window 본 실행을 한다. 이후 별도 ANIM 과제의 경로·pacing·검사/통계 기준을 고정하고 실행한다.
- **완료 판정:** 전체 상태·관찰 시간·정상 종료가 검증된 본 자료와 목록/ANIM/idle 각각의 통계·지원 차이·결측 사유가 있어야 한다. 과거 부분 성공을 모아 본 실행 완료로 만들지 않는다.
- **환경 대기:** R3에는 약20분의 전경 유지 구간이 필요하다. 현재 그 구간을 자동 확보하거나 다른 앱을 제어하지 않는다. ANIM 설계·코드는 별도로 진행 가능하다.
- **근거:** [R2](research/RUNTIME_LIST_REPORT.md), [R3 실패·재개 조건](research/RUNTIME_IDLE_REPORT.md).

<a id="p1-13"></a>
### P1-13 CPU·GPU·메모리·draw/upload·표시 지연

- **끝난 부분:** R3 CPU/메모리 계측과 R4 process CPU/private memory/working set 기록이 있다. ImGui/RmlUi OpenGL 경로의 GPU query·draw/texture upload와 지원 상태를 연결했다.
- **완료하지 못한 이유:** 네 대상 모두 같은 GPU/표시 경로를 쓰지 않는다. 소프트웨어 경로의 미지원 GPU 값, 실제 input-to-display·driver 내부 전송량 등은 확보하지 못했다. 기존 값을 실제 표시 지연으로 해석할 수 없다.
- **남은 작업:** 대상·backend·구간별 지표 지원표를 확정하고 실제 표시 경로의 계측/외부 관찰 방법을 준비한다. GPU query 범위와 observer 비용을 확인하고 필수 결측을 해결한다.
- **완료 판정:** 같은 의미의 지표만 비교하며 raw query/지원 상태/환경과 결과가 연결돼야 한다. 미지원은 null과 이유로 유지하고, 필수 결측은 해결되기 전 완료로 바꾸지 않는다.
- **지금 가능한 일:** 지원표·계측 경계·화면 밖 회귀. 실제 표시/입력 지연은 해당 장비·desktop 관찰이 필요하다.
- **근거:** [R3 지표 한계](research/RUNTIME_IDLE_REPORT.md), [R4 GPU·upload·반복 결과](research/RUNTIME_COMPONENTS_REPORT.md).

<a id="p1-14"></a>
### P1-14 반복 실행·통계 자동 집계

- **끝난 부분:** R1/R2 반복과 warmup 제외·분위수·분산 집계가 있다. R4 새 process36개와552개 집계의 오프라인 재계산·해시 대조도 검증했다.
- **완료하지 못한 이유:** 통계 도구가 완성된 구간과 전체 실험 완료는 다르다. R3 본 실행, ANIM, 표시/입력 등 남은 과제는 유효 반복 자료가 부족하다. 경로·부하가 다른 자료를 하나의 순위로 합칠 수 없다.
- **남은 작업:** 미완료 workload별 반복 계획·환경/VSYNC/cap 기록을 고정하고 유효 표본을 수집한다. 실패·제외 근거를 보존하고 process별/전체 통계를 다시 대조한다.
- **완료 판정:** 대상 workload의 계획된 반복 coverage와 검증된 통계·원시 자료가 일치해야 한다. 실패/결측을 숨기거나 n=3을 요청 표본 수와 혼동하지 않는다.
- **지금 가능한 일:** 집계·coverage 도구와 보관 자료 검증. 새 자료 수집은 각 workload의 환경 조건에 따른다.
- **근거:** [R2 통계](research/RUNTIME_LIST_REPORT.md), [R4 반복·오프라인 대조](research/RUNTIME_COMPONENTS_REPORT.md), [R3](research/RUNTIME_IDLE_REPORT.md).

<a id="p1-15"></a>
### P1-15 비교 결과·설계 가설 종합

- **끝난 부분:** Phase1 종합 보고서로 G1 내부 검토를 통과했다. 기능·변경·runtime 자료와 제한을 연결하고 Phase2에서 검증할 가설을 적었다.
- **완료하지 못한 이유:** G1은 미측정의 구체적인 사유가 있어도 독립 후보 실험을 시작할 수 있다는 판정이다. 생산성·표시 성능의 결측까지 해결한 최종 비교 보고서나 순위가 아니다.
- **남은 작업:** P1-08~14의 남은 실험/결측 결과를 종합표에 반영하고 비교 가능한 구간과 제외 범위를 확정한다. 가설별 지지/반례와 다음 설계 결정을 연결한다.
- **완료 판정:** 최신 근거·기능/경로 차이·결측·불확실성을 연결한 비교 결론이 있어야 한다. G1 통과를 개별 미완료 과제나 최종 아키텍처 선정으로 확대하지 않는다.
- **지금 가능한 일:** 현 근거/결측 표 정리와 가설 갱신. 최종 종합은 남은 측정 자료에 의존한다.
- **근거:** [Phase1 검토·G1 범위](research/PHASE1_REPORT.md).

<a id="p2-06"></a>
### ▶ P2-06 retained/immediate와 component 상태·수명

- **끝난 부분:** 세 후보 동적14·local21단계와 중첩6경로/456Frame의 typed path/key·hide/presence·reset/remount·reparent/retype·owner 이동/종료·rollback을 검증했다. 실제 raw handle 정책을 유지한 연구 lease와 약한 owner/과거 Frame 수명 근거가 있다.
- **완료하지 못한 이유:** 등록된 explicit host 실험을 일반 component 자동 상태/동시성/async 수명 계약 전체로 확장하지 않았다. 중첩 구조 event별 공통 retained/immediate 순수 비용과 일반 반복 mount/구독/효과 경계는 별도로 남는다.
- **남은 작업:** 범용 owner/구독·비동기 dispatch/effect·무효화 경계를 등록하고, 일반 수명 및 중첩 구조 event의 비용을 engine별 같은 조건에서 분리 검증한다.
- **완료 판정:** 일반 계약·부정 검사·실제 반복 수명/구독·비동기 및 등록 비용 근거를 확보해야 한다. P2-12의 bounded 비교 완료로 전체 일반 계약을 대신하지 않는다.
- **지금 가능한 일:** 전경 없이 일반 계약과 headless native 검증 가능. 후속 구현은 아직 시작하지 않았다.
- **근거:** [중첩6경로](research/NESTED_STATE_COMPARISON_REPORT.md), [P2-12 종합](research/P2_12_COMPARISON_REPORT.md), [local state](research/AUTHORING_LOCAL_STATE_REPORT.md).

<a id="not-started"></a>
## 미진행55개 — 착수하지 않은 이유

각 작업의 고유한 구현 부족·다음 행동은 [로드맵의 사유 컬럼](ROADMAP.md)에 적었다. 공통 선행 조건은 다음과 같다.

| 작업 | 선행 조건과 현재 이유 |
|---|---|
| P1-07 | 최초 설치/학습/첫 구현의 사전 시간 기록이 없어 과거 TTFA/TTFI/TFC는 null. 새 초기 과제와 시작 기록으로 측정해야 함 |
| P3-01~08 | G2 미판정. 같은 변경 과제·비용·플랫폼 지원 자료를 보강하기 전 최종 점수/민감도/gate/ADR/API 선택을 시작하지 않음 |
| P4-01~07 | G3의 제품 Core 설계 미확정. Research helper와 후보 엔진을 제품 Core로 간주하지 않음 |
| P5-01~07 | P2-11 D3D12 offscreen 연결 근거가 있다. 제품 Core 계약·캐시·swapchain·표시 및 복구 정책을 적용하고 검증해야 함 |
| P6-01~07 | 제품 Core와 선택된 layout/style/state 계약이 없음. 후보/경쟁 화면을 제품 컴포넌트 구현으로 계산하지 않음 |
| P7-01~06 | P2-10 Windows 입력·접근성 연구와 UTF-8 기준이 있다. 제품 text editing/shaping·실사용 IME·접근성 bridge 통합과 보조기기 검증이 남았다. |
| P8-01~06 | 제품 tree/binding/layout/render 계약과 이를 관찰하는 devtools가 없음. CLI 검사 도구를 제품 Inspector/Profiler로 세지 않음 |
| P9-01~06 | 제품 API·컴포넌트·플랫폼 품질 선행. 경쟁 Editor의 고정3-pane는 제품 docking/media/game 통합 데모가 아님 |
| P10-01~07 | 제품 baseline·안정 API·출시 범위가 없음. Research install/helper·SDK pin 정책은 제품 배포/성능/장시간 gate 완료를 뜻하지 않음 |

선행 gate 대기는 환경 오류나 사용자 승인 대기와 다르다. 독립 위험 실험은 진행할 수 있지만,
그것으로 아직 선택되지 않은 제품 설계의 전체 구현 상태를 바꾸지 않는다.

<a id="completed"></a>
## 완료26개 — 어디까지 완료인가

| 작업 | 완료 근거 | 포함하지 않는 범위 |
|---|---|---|
| P0-01~09 | 조사·보호 경계·fixture·계측 규약·SDK 제한 probe와 [G0 검토](research/PHASE0_REPORT.md) | 제품 UI/GPU·플랫폼 기능·최종 설계 승인 |
| P1-01~06 | 네 경쟁 대상 설치/공통 Settings·Dashboard·고정 Editor·시각 기준·M1 과제의 제한 범위 검증 | 전체 native 기능·OS IME/a11y·docking·생산성 순위·모든 runtime 측정 |
| P2-01~05 | 공통 headless 계약과 Builder/DSL/Hybrid 기준 과제, DSL AOT 제한 검증·진단·증분 계약 | 제품 Core·일반 local state·전체 State/Layout/Rendering 비교 |
| P2-07 | [4개 상태 모델의 의존성·알림·구독·작업자 FIFO·비용](research/STATE_MODEL_REPORT.md) | 최종 상태 API 선택, 실제 UI·사용자 지연, 일반 컴포넌트 효과 |
| P2-08 | [Flex·양축 제약·실제 글꼴·증분 캐시](research/FLEX_LAYOUT_REPORT.md) | 플랫폼 공통 글꼴·제품 레이아웃 API |
| P2-09 | [네 렌더링 구조·정렬 배치·dirty replay·복구](research/RENDERING_STRUCTURE_REPORT.md) | GPU 제출·제품 렌더러 통합 |
| P2-10 | [공통 입력·IME 수명·Windows User32 및 UI Automation](research/PLATFORM_INPUT_REPORT.md) | 실제 사용자 IME 세션·후보창·TSF·스크린 리더·다른 OS 및 제품 통합 |
| P2-11 | [GraphicsSDK D3D12 geometry·텍스트·이미지, 펜스와 WARP 복구](research/SDK_RENDERER_REPORT.md) | 제품 renderer·swapchain·외부 viewport·다른 backend |
| P2-12 | [후보 정확성·비용·같은 변경 연구 비교](research/P2_12_COMPARISON_REPORT.md), 중첩6경로/순수 layout/C2와 source별 최종 감사 | G2/제품 Core·일반 State/Layout/Rendering/Platform 전체, GPU·독립 사람군/blind TTD |

완료한 작은 과제가 많아져도 상위 비교·제품 gate의 필수 근거가 부족하면 그 상위 작업은 계속 진행중이다.
한편 완료 범위 밖의 후속 기능 때문에 이미 통과한 고정 과제를 다시 미완료로 바꾸지는 않는다.

<a id="p2-07"></a>
### P2-07 상태 모델 비교 완료

- **완료 범위.** explicit update, observable, computed, signal/slot을 같은 모델·15개 이벤트·32/256/1,024행에서 비교했다. 상태와 파생값, 실제 알림 순서, 중복 제거, 재마운트와 구독 해제를 독립 Python 기준과 대조했다.
- **완료 근거.** 12개 계수 실행과 36개 비계측 실행, 표본 2,700개를 검증했다. 작업자 FIFO, 이전 세대와 다른 소유자 작업 거부, drain 중 게시, 큐 포화·종료 후 구독 해제를 재현했다. CTest 132개와 Python 430개를 통과했다.
- **적용 범위.** 등록된 모델의 변경부터 바인딩 전달까지의 단일 장비 CPU 비용이다. 제품 상태 API·일반 컴포넌트의 비동기 효과·실제 화면 지연은 후속에서 검증한다.
- [규약](research/STATE_MODEL_PROTOCOL.md) · [보고서와 원시 기록](research/STATE_MODEL_REPORT.md).

<a id="p2-08"></a>
### P2-08 Flex·크기 제약·캐시 무효화 — 완료

- **완료 범위:** 가로·세로 Flex, 균등 열 Grid, 양축 크기 제약, 실제 글꼴과 폭에 따른 텍스트 높이, 전체 재계산과 증분 캐시.
- **완료 근거:** Flex·양축 제약·DirectWrite·캐시 무효화 검증. 유리수 기준 516건과 전체 배치 204개 일치. 18개 비계측 process의 1,836개 event와 전체 CTest 125개·Python 430개가 통과했다.
- **적용 범위:** Windows DirectWrite와 독립 연구 레이아웃에서 검증했다. 플랫폼 공통 글꼴 어댑터와 제품 통합은 후속 제품 단계에 있다.
- **근거:** [규약](research/FLEX_LAYOUT_PROTOCOL.md) · [Flex 결과](research/FLEX_LAYOUT_REPORT.md).

<a id="p2-09"></a>
### P2-09 렌더링 구조 대안 — 완료

- **완료 범위:** 즉시 명령, display list, 유지형 장면 그래프, dirty tile 재생. painter order·중첩 clip·배치 분할·부분 갱신의 정확성과 CPU 비용을 비교했다.
- **완료 근거:** 독립 전체 픽셀 128 frame, 32개 정확성 process, 비계측 36개 process의 3,024개 event, CTest 126개·Python 430개 통과.
- **실패 복구:** 잘못된 입력을 게시 전에 거부하고 픽셀 처리 중 실패 후 이전 framebuffer를 복원했다. 같은 편집을 재시도해 기준 출력에 도달했다.
- **적용 범위:** CPU headless 픽셀 합성과 순서를 보존하는 배치 준비. GPU 제출과 제품 렌더러 통합은 후속 단계에 있다.
- **근거:** [규약](research/RENDERING_STRUCTURE_PROTOCOL.md) · [보고서와 원시 기록](research/RENDERING_STRUCTURE_REPORT.md).

<a id="p2-10"></a>
### P2-10 플랫폼 입력·접근성 의미 구조 완료

- **완료 범위.** 공통 포인터·키 라우팅, 포커스·캡처, IME 조합의 시작·갱신·확정·종료·취소, role/name/value·계층·안정 식별자·bounds를 구현했다.
- **완료 근거.** 실제 Windows HWND의 포커스·캡처 전환과 `WM_GETOBJECT`를 통한 UI Automation 클라이언트 조회를 확인했다. 독립 실행 3회에서 공통 6개·Windows 7개 항목이 매번 통과했다. CTest 127개와 Python 430개를 통과했다.
- **적용 범위.** IME는 주입한 Unicode 데이터와 실제 Win32 메시지 경로, 유휴 IMM32 조회를 검증했다. 사용자 IME 세션·후보창·TSF·스크린 리더·다른 OS는 Phase 7 및 제품 검증에서 추적한다.
- [규약](research/PLATFORM_INPUT_PROTOCOL.md) · [보고서와 원시 기록](research/PLATFORM_INPUT_REPORT.md).

<a id="p2-11"></a>
### P2-11 GraphicsSDK 렌더러 어댑터 완료

- **완료 범위.** 실제 Builder Settings와 중첩 UI 프레임을 안정 SDK 공개 API의 인덱스 geometry·텍스처·D3D12 배치로 변환했다. DirectWrite 영어·한글 glyph run을 atlas에 올렸다.
- **완료 근거.** D3D12 하드웨어·WARP·하드웨어 validation·WARP 복구 실행을 통해 25프레임의 2,962,721 RGBA 픽셀 전체가 CPU 기준과 일치했다. 크기가 다른 두 프레임을 대기 전에 제출했고 장치 복구 후에도 같은 화면을 재현했다. validation 오류 및 종료 자원·pending 제출 수가 0이었다. CTest 131개와 Python 430개를 통과했다.
- **적용 범위.** Windows D3D12 offscreen과 지정된 WARP 장치 제거에 대한 결과다. 제품 통합·swapchain·실제 표시·다른 GPU backend는 Phase 5에서 추적한다.
- [규약](research/SDK_RENDERER_PROTOCOL.md) · [보고서와 원시 기록](research/SDK_RENDERER_REPORT.md).

<a id="p2-12"></a>
### P2-12 후보 정확성·비용·변경 비교 — 완료(등록 연구 비교)

- **완료 범위:** 세 독립 작성 후보의 기준/C1/동적/local·중첩6경로 정확성/수명, 구간 비용·복사/모델/보존/메모리 대안, 별도 순수 layout·C2 같은 변경/진단의 등록 연구 비교를 완료했다. 최신 CTest124개/Python430개가 통과했다.
- **완료 근거:** 중첩6process/456Frame·각 logical47/47/live0/owner3 해제, layout12process gate·비계측18process/2,520 sample event, C2 새12snapshot/60build/48recording/864Frame·예상 compile9/startup3거부/복구·원본 복귀를 확인했다. 독립 검증으로 source별 감사10개의2,418파일 hash 항목·최신 관련 source bytes·통계/CSV/진단을 대조했다.
- **해석 경계:** 한 AI의 알려진 patch replay는 새 작성 TTM/blind TTD나 실제 사람군이 아니다. 해당 지표는 null이다. 이전 source의 모델/비용 자료는 재사용했고 새 표본과 합치지 않았다. G2/제품 Core/GPU·일반 state/lifecycle/layout/render/platform 전체 완료나 문법 채택은 선언하지 않았다.

| 하위 작업 | 상태 | 완료/미완료 이유 |
|---|---|---|
| 세 후보 기준17단계 | 완료 | 전체 node/paint·값·순서 대조 |
| 세 후보 C1 18단계 | 완료 | callback·반응형·오류 복구·수명과 Settings9 frame 불변 |
| 세 후보 동적 목록14단계 | 완료 | 삽입/삭제/같은 ID 재삽입·clear·과거 event 거부 |
| 세 후보 host local state21단계 | 완료 | 두 scope/key별 count/generation·props·논리 통계·전체 화면6경로 대조 |
| 규모별 비용 비교에 Hybrid 추가 | 완료 | 네 경로8/32/128·36 process/1,404 frame·구간 통계/CSV 검증 |
| 모델 transaction 복사 계수 | 완료 | 네 경로counts/control24 process·168 frame·copy39·부분 변경 rollback·빌드 분리 검증 |
| Hybrid 입력 사전 검사 대안 | 완료 | 전후12 process/84 frame·typed copy1→0·정상/거부·수명·기본 target 분리 검증 |
| 정상 모델 복사 축소 대안 | 완료 | whole/shared12 process/96 frame·행N→1/포인터 목록N·불변 root/rollback·수명 |
| 공유 행 모델 구조 변경 | 완료 | 전후12 process/252 trace frame·fresh/참조 계수·history/identity·해제·rollback·수명 |
| 전체/공유 모델 비용 비교 | 완료 | counter-free36 process/2,340 frame·sample360 cycle·생성/갱신/frame/해제 구간·통계/CSV 보존 |
| 공유 모델 보존 root 비용 | 완료 | 한도0/1/4·108 process/7,020 current frame·check replay540 frame·FIFO/capture/제거/해제·과거 화면/실제 수명 |
| 초기/보존 모델 메모리 계측 규약 | 완료 | requested-byte 범위·72조건/216process 계획·독립 데이터/수지14검사의 규약/합성 검증 단계 |
| native 할당 관측자·수지 검증 probe | 완료(저수준) | 3process/66canary·양성27/기대fault39·실제 이벤트/수지·링크 분리. 모델 연결은 아래 gate로 분리 |
| 모델 메모리 probe 연결·정확성 검증 | 완료 | 72조건144process·현재360/과거540 Frame·reference360·실제 요청/최종0 수지·관측/control 링크 분리 |
| 초기/보존 모델 메모리 pilot | 완료 | 72조건×3회216process·수치/event/profile72조건 일치·최종0 수지·원시/집계 CSV 보존 |
| 일반 중첩 state/lifecycle 공통 규약 | 완료(규약/oracle) | 40checkpoint/76action·reference Frame76·도메인 C++ 입력/14검사. 이후 native 증거는 아래 분리 |
| Builder 중첩 state/lifecycle 구현·검증 | 완료 | 독립 State/path·commit reconcile·실제 callback·40checkpoint/76Frame·logical47/47/live0·owner3 해제·과거 Frame 불변 |
| DSL AST 중첩 state/lifecycle(copy/shared) | 완료 | 두 경로의 독립 Environment/schema·AST98평가/Frame76·rollback·빈 rows/수명과 전체 회귀 검증 |
| DSL AOT 중첩 state/lifecycle(copy/shared) | 완료 | 생성 renderer/action/schema·frontend0/compiled98·같은 상태/Frame·copy/shared·수명 검증 |
| Hybrid 중첩 state/lifecycle | 완료 | 재귀 typed local cell·외부 style3회·snapshot98평가/Frame76·원본 Frame/Owner/Styles 해제 검증 |
| 일반 중첩 state/lifecycle | 완료(등록 과제) | native6경로/456Frame·각 logical47/47/live0·실제 owner3 해제. 범용 자동 state/effect/async는 제품 후속 |
| 순수 layout·전체/증분 대안 | 완료(등록 과제) | 독립 tree/box·12process gate/168witness·비계측18process/2,520 sample event·계수/구간/수명/CSV |
| 통제된 작성/진단/비용 비교 | 완료(등록 C2) | 같은 label/button·missing field·12snapshot/60build/864Frame·예상 거부9+3/복구·20통계 group/CSV. TTM/blind TTD null |

- **본 요청의 현재 상태 — 완료:** 등록 계획7단계를 모두 마쳤으며 남은 P2-12 등록 작업은 없다. 후속 과제를 이 완료 범위와 구분해 관리한다.
- **후속 과제.** P2-07 상태 모델, P2-08 Flex·제약·증분, P2-09 렌더링 구조, P2-10 플랫폼 입력·접근성, P2-11 GraphicsSDK 어댑터의 연구를 완료했다. 다음 개발 포커스는 P2-06 컴포넌트 상태·수명이다.
- **근거:** [P2-12 종합 완료](research/P2_12_COMPARISON_REPORT.md), [C2 통제 결과](research/CONTROLLED_CHANGE_REPORT.md), [순수 layout 결과](research/PURE_LAYOUT_REPORT.md), [중첩6경로](research/NESTED_STATE_COMPARISON_REPORT.md), [완료 계획](research/P2_12_COMPLETION_PLAN.md), [메모리3회 pilot](research/MODEL_MEMORY_PILOT_REPORT.md).

## 상태 갱신 규칙

1. 진행중 작업은 **끝난 부분 → 미완료 이유 → 다음 작업 → 완료 판정 → 환경/참여 조건 → 근거**를 함께 갱신한다.
2. `▶`는 다음 우선 관리 포커스1개에만 붙이고, 실제 실행/착수대기/검증/완료 상태를 별도로 기록한다.
3. 새 보고서가 생기면 옛 보고서의 당시 상태를 덮어쓰지 않고 현재 현황에서 최신 근거로 연결한다.
4. 새 구현/실험 없이 상태 설명만 보완한 경우 검증 수나 완료 작업 수를 늘리지 않는다.
5. PC 전경이나 실제 참여/장비가 필요한 작업은 조건을 적고, 조건 충족 전 자동 실행하거나 완료 처리하지 않는다.

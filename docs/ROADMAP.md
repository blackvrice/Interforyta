# GraphicsUI 개발 로드맵

기준일: **2026-11-27 · Asia/Seoul**

작업 저장소: `D:\source\GraphicsUI` · GitHub: `blackvrice/GraphicsUI`

원본 요구사항: [PROJECT_BRIEF.ko.md](PROJECT_BRIEF.ko.md)

**P11~P19 확장:** [신규 상세 로드맵](EXTENSION_ROADMAP.md) · [현재 진행률 및 포커스](DEVELOPMENT_STATUS.md) · [상태 정본](DEVELOPMENT_TASKS.json) · [소스/요구 감사](FRAMEWORK_EXPANSION_AUDIT.md) · [Native IDE/Designer 설계](IDE_DESIGNER_ARCHITECTURE.md).
아래 P0~P10 이력과 기존 수용 기준은 보존한다. P9-06/07, P10 미완료는 신규 연결 ID에서 실행하고 증거 충족 시 기존 상태도 갱신한다. P10-03~08 최종 안정화/검증은 P19와 연결하며 P10-02 완료 범위는 변경하지 않는다.

## 기존 단계 전환 시점 기록

| 구분 | 현재 내용 | 세부 상태 |
|---|---|---|
| 확장 개발 포커스 | [정본 대시보드](DEVELOPMENT_STATUS.md#현재-작업) | P11~P19 확장으로 전환. 실제 진행 상태와 다음 우선 ID를 정본에서 생성한다. |
| 직전 작업 | [P10-02 최적화 완료 판정](P10_02_COMPLETION.md) | **완료(Windows 범위)**. 후보별 채택·미채택·Media 보류 증거 보존. |
| 기준선 확보 | [P10-01 Windows 제품 기준선](PRODUCT_BASELINE.md) | **진행중**. Windows 18라운드 완료; 전체 플랫폼·선행 gate 별도. |
| 물리 GPU 환경 대기 | [P9-06 실제 surface-churn](EDITOR_VIEWPORT_REUSE.md) | **진행중**. GTX와 Intel UHD 770에서 독립 native resize 메모리 증가를 재현했다. 이전 고정 표면·WARP 통과와 구분한다. |
| 플랫폼 실기 대기 | [P7-06 플랫폼 품질](ROADMAP_STATUS.md#p7-06) | Win32 자동 검증을 마쳤고 실제 모니터 이동·외부 드래그·시스템 클립보드와 다른 OS 확인이 남았다. |
| 보조기기 환경 대기 | [P7-05 접근성](ROADMAP_STATUS.md#p7-05) | Windows UI Automation 자동 검증을 마쳤고 실제 스크린 리더와 Linux·macOS 접근성 어댑터 작업이 남았다. |
| Linux·macOS 실제 입력 대기 | [P7-04 Linux·macOS 텍스트 입력](ROADMAP_STATUS.md#p7-04) | GTK4·AppKit 자동 검증을 마쳤고 실제 데스크톱 입력기 확인이 남았다. |
| Windows 실제 입력 대기 | [P7-03 Windows IME 조합](ROADMAP_STATUS.md#p7-03) | 자동 검증을 마쳤고 실제 세 언어 입력과 후보창 표시 확인이 남았다. |
| 사용자 확인 완료 | [P5-07 실제 표시·Viewport·계측](ROADMAP_STATUS.md#p5-07) | **완료**. 사용자가 Win32 표시를 직접 확인했다. 자동 표시 지연은 미측정이다. |
| Phase 4 착수 승인 | [P3-08 설계 기준선](ROADMAP_STATUS.md#phase4-entry) | **사용자 승인 완료**. G3 기술 판정은 **BLOCKED**이며 게이트별 제품 검증을 계속 추적한다. |
| 참여자 대기 | [P1-10 AI·사람군과 순서 편향 통제](ROADMAP_STATUS.md#p1-10) | 운영 파일럿 8슬롯 통과. 본 실험 0/96슬롯. |
| 환경 대기 | [P1-11 실제 창 표시](ROADMAP_STATUS.md#p1-11) · [P1-12 R3 idle 본 재측정](ROADMAP_STATUS.md#p1-12) | 각 화면 표시·전경 유지 조건을 충족하면 재개한다. |

[기존 작업 상세 — 끝난 부분/미완료 이유/남은 작업/완료 판정](ROADMAP_STATUS.md)에서 근거를 확인할 수 있다.
신규 `▶`는 [정본 대시보드/로드맵](DEVELOPMENT_STATUS.md)의 실제 진행중 작업에만 표시한다. 이전 표의 세부 검증 이력은 유지한다.

## 1. 목표와 완료의 정의

GraphicsUI의 목표는 GraphicsSDK 위에서 동작하는 독립 C++23 범용 UI 프레임워크다.
일반 데스크톱 앱, 개발 도구, 미디어 편집기, 게임 편집기가 같은 기반을 사용할 수 있어야 한다.
현대적인 UI 표현력, 빠른 개발, 안전한 수명 관리, 측정 가능한 CPU/GPU 비용을 함께 검증한다.

**작성 문법과 내부 아키텍처는 연구 결과로 결정한다.** Builder, DSL, Hybrid의 선택과
Retained/Immediate, State, Layout, Rendering의 선택은 서로 다른 결정이다.
공통 렌더러를 쓴다는 이유로 같은 엔진에 문법만 바꾼 실험을 독립 후보 비교로 인정하지 않는다.

작업의 완료 조건은 `구현 → 빌드 → 자동 검사 → 필요한 실제 환경 검증 → 증거 저장 → 문서 갱신`이다.
설계 가능, API 존재, 컴파일 성공, 실제 제품 동작을 별도 상태로 기록한다.
Phase의 산출물 일부가 존재하는 것만으로 전체 Phase를 완료 처리하지 않는다.

### 상태 용어

- **완료**: 해당 작업의 제한된 범위와 증거가 모두 있다.
- **진행 중**: 구현 또는 검증 일부가 남아 있다.
- **미착수**: 아직 구현/실험을 시작하지 않았다.
- **차단**: 구체적인 외부 선행 조건 때문에 진행할 수 없다. 원인과 해제 조건을 남긴다.
- **보류**: 근거가 부족해 의도적으로 선택하지 않았다. 대안과 재검토 조건을 남긴다.

## 2. 현재 기준선

| 영역 | 현재 상태 | 확보한 근거 | 남은 범위 |
|---|---|---|---|
| 독립 작업 공간 | 확보 | GraphicsUI 별도 CMake 프로젝트 | 최종 UI 라이브러리 구현은 이후 |
| Phase 0 조사 | G0 내부 준비 gate 통과 | 연구 문서, 기능별 근거·선정 이슈, JSON 기반 acceptance, SDK 내용 검증·회귀 검사 | Unknown 항목의 추가 조사와 Phase 1 제품 동작 검증 |
| 공통 domain fixture | 제한 범위 검증 완료 | Settings validation, UTF-8, virtual-list 범위·stable ID C++ test | 실제 플랫폼 입력, 동적 목록 삽입/삭제·가변 행 높이 |
| 경쟁 Settings | 프레임워크 입력 계층 검증 완료 | 네 대상 76개 검사, dark/light 8장, 공통 색상 16개 지점 | OS 입력·IME·접근성·DPI; native skin 차이는 별도 variant |
| 경쟁 Dashboard | 공통 실험 variant 기능 검증 완료 | 네 대상 76개 검사, bounded 행 관찰, 두 크기·테마·오류 캡처 24장 | native/custom 분리, wheel/fling·동적 목록·성능 측정 |
| 경쟁 Editor | 고정 3-pane 실험 범위 검증 완료 | 네 대상 76개 검사, Inspector 편집·Ctrl+S·취소/거부/반복 drop, 캡처 16장 | 가변 splitter/docking·구조 변경·파일 저장·실제 GPU viewport |
| 생산성 비교 | M1 탐색 변경 1회씩 기록 | 사전 시작/종료·실패·diff·경과 시간, 네 대상 76개 검사 | 사람군·반복/순서 교차·blind 오류 진단·최초 구현은 미측정 |
| 오류 검출/복구 | 알려진 binding 결함 탐색 검증 | 네 대상에서 C++ 42/card 24 검출·원본 복구·M1 재통과 | blind 진단/TTD·동일 내부 결함·반복군은 미실행 |
| 런타임 비교 | R1/R2 측정, R3 계측, R4 화면 밖 RGB 예비 측정 | R1 40개, R2 36,000개, R3 pilot과 본 실패 기록, R4 새 프로세스 36개·측정 288개·중앙값 집계 552개, 숨긴 창 입력 검사 36개 | ANIM 화면 밖 24개 프로세스·17,280프레임 검증. R3 본 재측정, R4 표시·입력과 GPU·display 경로 검증 대기 |
| SDK 선행 기술실험 | 제한 범위 검증 완료 | D3D12 hardware/WARP/validation quad + scissor + 4,096 pixels readback | UI renderer, text, texture atlas, presentation, recovery |
| 후보 A/B/C | Builder/DSL/Hybrid headless 기준 과제 완료 | 기준/C1/동적 목록·host 상태·규모/계수·값/구조 모델 대안·비보존/보존 비용 pilot·메모리 규약/합성 수지·저수준 native 관측자·모델 메모리 연결·3회 pilot·중첩6경로/456Frame·순수 layout/전체·캐시·C2 12snapshot/60build·종합 비교 완료 | 일반 state/lifecycle/layout/render/platform·G2/제품 설계 |
| 아키텍처 기준선 | 문서 및 Phase 4 착수 승인 완료 | ADR 0001~0009, 선택 API·원자료 및 구현 순서를 연결했다. [기준선](PHASE3_DESIGN_BASELINE_DRAFT.md) | 네 제품 품질 게이트와 G3 최종 수용 |
| 제품용 Core / GPU UI | P4-01~07 완료 · G4 통과 | SDK 없는 Core로 Hello World·Settings, 스냅샷과 컴포넌트 수명을 검증했다. [Core 예제](CORE_API.md#headless-examples) | GPU UI와 실제 플랫폼 입력 연결 |
| 한글 IME / 접근성 | 미검증 | UTF-8 문자열 처리와 화면 표시 일부 | OS composition·caret·접근성 bridge 실제 시험 |
| Linux / macOS | 런타임 미검증 | 플랫폼 목표 및 독립 headless 경계 | 플랫폼별 CI와 실제 장비 검증 |

현재 `GraphicsUI::Research`는 실험 fixture target이다. 이를 완성된 UI Core나 안정된 공개 UI API로
취급하지 않는다. SDK probe는 선행 위험 확인용으로, Phase 5의 GPU UI renderer 완료를 뜻하지 않는다.
숫자 기반 전체 진행률과 완료 예정일은 아직 산정하지 않는다. 비교 실험과 SDK 지원 범위에 따라 공수가 달라진다.

근거: [Phase 0 완료 보고서](research/PHASE0_REPORT.md), [연구 계획](research/00-RESEARCH-PLAN.md), [의존성 lock](../dependencies.lock.json),
[초기 실행 결과](../benchmarks/results/runtime/2026-10-27), [장비 정보](../benchmarks/results/environments).

## 3. 공통 운영 원칙

1. **원본 보호**: Sandbox와 `D:\source\GraphicsSDK`를 수정하지 않는다. SDK의 별도 개발과 기존 변경을 보존한다.
2. **의존성 고정**: 안정 SDK는 `9ae01bb7cd7d5dae23f1064b20ee6641e0117848`을 기준으로 함께 빌드한다.
   최신 개발 커밋은 별도 호환성 검사에만 사용한다. 일반 빌드에서 최신 main을 자동 추적하지 않는다.
3. **실험 분리**: 경쟁 프레임워크 소스와 바이너리는 `.deps/`에 둔다. GraphicsUI Core에 편입하지 않는다.
4. **근거 보존**: 실패·제외·결측까지 JSON/CSV에 남긴다. 실행 시간, UI frame time, GPU time, 생산성 시간을 구분한다.
5. **제품 경계**: OS 입력/IME/접근성, UI Core, Layout, RenderCommand, SDK Adapter의 책임을 구분한다.
6. **선행 조건**: 기본 착수 조건은 앞 단계의 필수 gate다. 사용자가 단계 착수를 승인하면 승인 범위에서 구현을 시작하고 남은 기술 수용 기준을 추적한다.
   독립 위험 검증과 각 작업의 완료는 확인한 실행 범위까지 기록한다.
7. **라이선스**: 자체 코드는 MIT를 기준으로 관리하고 외부 코드·폰트·아이콘·셰이더는 원본 조건을 별도 확인한다.
8. **보안과 공개 범위**: GitHub 저장소는 현재 비공개다. 비밀정보·개인 인증·빌드 캐시·외부 설치물은 업로드하지 않는다.

## 4. 전체 의존 순서

```text
Phase 0: 조사·요구·실험 규약
    ↓ G0: 재현 가능한 비교 기준
Phase 1: 경쟁 구현·기능 검증·생산성/성능 실험
    ↓ G1: 측정된 결과와 명시된 결측/한계
Phase 2: 독립 후보 A/B/C + State/Layout/Rendering 실험
    ↓ G2: 최소 두 실행 후보, 기능 정확성·비용 근거
Phase 3: 재측정·품질 gate·ADR·API 검증
    ↓ G3 기술 수용 또는 별도 사용자 착수 승인
Phase 4: Core / lifecycle / state / event / basic layout
    ↓ G4: headless Hello World·Settings와 수명 검증
Phase 5: GraphicsSDK GPU renderer
    ↓ G5: 실제 UI geometry·text·clip·resource lifetime
Phase 6: Layout / Theme / Components
    ↓ G6: Settings·Dashboard·Editor 구성 가능한 API
Phase 7: Text / IME / Accessibility
    ↓ G7: 플랫폼별 입력·접근성 제품 검증
Phase 8: Developer Tools
    ↓ G8: inspection·profiling·preview의 실사용 검증
Phase 9: Media / Game Editor 독립 데모
    ↓ G9: 실제 앱 workload와 통합 검증
Phase 10: 최적화·패키징·호환성·배포
    ↓ G10: 재현 가능한 release 후보
```

Phase 7의 경계 설계는 Phase 0~3부터, 패키징 smoke와 CI는 초기부터 준비한다.
Phase 5와 6은 Core 계약 확정 후 독립 작업을 병행할 수 있다.
Phase 8은 기능별로 앞당길 수 있지만 조사에서 확인한 개발 병목을 우선한다.
일정 병행이 선행 gate 면제를 의미하지 않는다.

## 5. Phase 0 — 경쟁 조사와 비교 기준 확정

작업 표의 **현재 상태**는 `미진행`(해당 구현/실험 미착수), `진행중`(일부 근거 확보·필수 범위 잔여), `완료`(해당 행에 명시한 범위 검증 완료)로 표시한다. 제한 범위 완료는 제품 전체 완료가 아니며, G0/G1 통과도 미완료 개별 작업을 완료로 바꾸지 않는다. 세부 보류 사유와 남은 범위는 각 행·Phase 본문에 유지한다.

**목표**: 무엇을 어떤 조건에서 비교할지 먼저 고정한다. **현재**: G0 내부 준비 gate 통과.
[완료 범위·실행 근거·미검증 사항](research/PHASE0_REPORT.md)을 함께 확인한다.

| 작업 ID | 현재 상태 | 완료/미완료 사유·다음 행동 | 순서·작업 | 산출물 | 검증·완료 조건 |
|---|---|---|---|---|---|
| P0-01 | 완료 | 작업 공간·원본 보호 경계를 확인했다. 제품 Core 구현은 별도 단계다. [상세](ROADMAP_STATUS.md#completed) | 작업 공간·SDK·Sandbox 보호 경계 확인 | 의존 경로, 소스 수정 금지 정책 | SDK 원본에 쓰지 않고 별도 snapshot으로 빌드 |
| P0-02 | 완료 | 네 대상의 고정 버전·commit·license/lock 조사를 끝냈다. 새 버전 호환성은 후속이다. [상세](ROADMAP_STATUS.md#completed) | Qt/Slint/ImGui/RmlUi 버전·commit·license 조사 | inventory와 lock | annotated tag와 실제 commit 구분, 원본 license 링크 |
| P0-03 | 완료 | 작성/state/lifecycle/render/tooling의 근거 조사와 비교표를 보강했다. 실행 성능 우열은 미판정이다. [상세](ROADMAP_STATUS.md#completed) | Authoring/State/Lifecycle/Rendering/Tooling 비교 | architecture 조사표 | 공식 자료·고정 소스·예제·이슈·변경 이력 근거 연결 |
| P0-04 | 완료 | 기능별 등급과 근거를 정리했다. Unknown의 실제 동작 검증은 해당 후속 실험에서 한다. [상세](ROADMAP_STATUS.md#completed) | 기능을 6개 등급으로 분류 | feature matrix | Native/Optional/Third-party/Custom/Unsupported/Unknown 명시 |
| P0-05 | 완료 | desktop/media/game/tools 요구와 필수·선택/합격 기준을 정리했다. 해당 제품 기능 구현은 아직이다. [상세](ROADMAP_STATUS.md#completed) | desktop/media/game/tools 요구 수집 | P0~P3 요구표 | 필수/선택 기능, 실제 합격 기준, 작성 방식 중립성 |
| P0-06 | 완료 | 세 화면·변경 과제의 데이터/tokens/events/기대 결과를 고정했다. 제품 UI 구현 완료는 아니다. [상세](ROADMAP_STATUS.md#completed) | Settings/Dashboard/Editor 및 변경 과제 고정 | fixtures·tokens·events | 데이터·크기·event 순서·기대 결과·snapshot 조건 동일 |
| P0-07 | 완료 | 시간 구간·warmup·반복·결측·공정성 규약을 고정했다. 실제 사람군/모든 지표 측정은 남았다. [상세](ROADMAP_STATUS.md#completed) | 장비·compiler·계측·AI/사람군 규약 고정 | measurement/fairness 문서 | 각 시간 지표와 warmup/반복/결측 정책 정의 |
| P0-08 | 완료 | SDK public API·stable snapshot/ABI·제한 backend 범위를 확인했다. 전체 UI renderer는 아니다. [상세](ROADMAP_STATUS.md#completed) | SDK 공개 API와 미지원 범위 조사 | SDK 계약·호환성·추가 요구 목록 | mock/headless 경계, ABI rebuild 정책, 현재 backend 상태 명시 |
| P0-09 | 완료 | fixture/UTF-8/list 경계와 도구 negative control을 검증하고 G0 내부 준비 gate를 통과했다. [상세](ROADMAP_STATUS.md#completed) | 공통 fixture 자동 검사와 G0 검토 | fixture tests, Phase report | validation/UTF-8/list 경계 테스트, 누락/위험 검토 기록 |

**G0 통과 기준**

- 핵심 네 대상의 작성·상태·렌더링 구조를 비교하고 기능별 출처를 확인했다.
- 모든 과제가 같은 데이터·이벤트·완료 조건을 사용한다.
- 실제 측정과 문서 평가, 사람군과 AI군, startup/build/frame/GPU 시간을 구분한다.
- 다음 개발자가 고정 버전과 실행 절차로 비교를 재현할 수 있다.
- UI 작성 방식과 최종 내부 구조를 아직 확정하지 않았다.

예정 산출물은 `docs/research/00-*`~`08-*`, fixtures, `GRAPHICSSDK_*.md`다.
기능 등급 중 Unknown은 추가 확인 대상으로 남기며 임의 점수를 부여하지 않는다.

## 6. Phase 1 — 경쟁 프레임워크 실제 구현과 실험

**선행**: G0. **목표**: 실제 작성·수정·실행 증거를 얻는다. **현재**: P1-02~04의 공통 실험 variant 검증과 P1-05 시각 검토 완료. P1-06 M1 변경 과제도 제한 범위 검증을 완료했다. G1 내부 검토를 통과해 독립 후보 실험에 착수한다. 생산성 통제·런타임 계측은 남아 있다.

### 1-A. 실행 환경과 기능 동등성

| 작업 ID | 현재 상태 | 완료/미완료 사유·다음 행동 | 작업 순서 | 산출물 | 검증·완료 조건 |
|---|---|---|---|---|---|
| P1-01 | 완료 | 네 경쟁 대상의 고정 의존성·독립 실행 프로젝트를 준비했다. 제품 UI Core에 편입하지 않는다. [상세](ROADMAP_STATUS.md#completed) | 네 프레임워크의 독립 실행 프로젝트 준비 | competitor 프로젝트·설치/실행 문서 | 고정 버전 빌드, 설치물/외부 소스 core와 격리 |
| P1-02 | 완료 | Settings control/binding/validation/focus의 공통76개 검사를 통과했다. OS IME/a11y는 별도다. [상세](ROADMAP_STATUS.md#completed) | Settings의 모든 control과 C++ 연결 완성 | S1~S7 체크리스트, dark/light capture | volume/toggle/combo/input/save/validation/binding/focus 실제 확인 |
| P1-03 | 완료 | Dashboard 공통 variant의 bounded list·반응형·오류 복구76개 검사를 통과했다. native/custom 차이는 유지한다. [상세](ROADMAP_STATUS.md#completed) | Dashboard의 cards/chart/반응형/list/state 구현 | D1~D4 체크리스트 | 100k 모델에서 bounded realized rows, 마지막 항목 선택/갱신 |
| P1-04 | 완료 | 고정3-pane Editor에서 편집·Ctrl+S·내부 drag/drop76개 검사를 통과했다. docking/실제 GPU viewport는 후속이다. [상세](ROADMAP_STATUS.md#completed) | Editor Shell 공통 최소 Split 구현 | E1~E3 체크리스트 | tree→inspector, toolbar/console, Ctrl+S, drag/drop 결과 확인 |
| P1-05 | 완료 | 공통 tokens·화면 크기·캡처/색상을 검토했다. native skin 차이와 전체 pixel equality는 별도다. [상세](ROADMAP_STATUS.md#completed) | 동일 tokens·폰트·크기와 시각 결과 검토 | screenshot·차이 보고서 | 불일치는 timing 비교 전 해소하거나 별도 variant 분리 |
| P1-06 | 완료 | M1 기능 변경과 검사76개·캡처24장·시도 기록을 확보했다. 반복 생산성 순위는 아직 없다. [상세](ROADMAP_STATUS.md#completed) | 동일 M1 변경 과제 수행 | 변경 전/후 commit·diff·검사 결과 | 색/spacing/font/card/binding/배치/error/component 추출 검증 |

Settings는 실제 framework pointer/key/text API, 양방향 binding, validation, Tab/Space focus를 검증했다.
[P1-02/P1-05 결과](research/09-COMPETITOR-IMPLEMENTATIONS.md)에 S1~S7 판정과 native skin 차이를 기록했다.
OS IME/접근성/전체 keyboard 사용성은 별도다. 공통 외관과 native skin의 차이를 구분한다.
Slint의 C++ generated API 실행과 별도 Viewer 실행도 같은 trial로 합치지 않는다.

후속 [Dashboard 보고서](research/DASHBOARD_REPORT.md)에서 D1~D4와 76개 검사, 캡처 24장을 확인했다.
Qt/ImGui native와 Slint/RmlUi custom bounded window는 별도 variant다.
기존 Settings 76개와 도구 회귀 검사 34개를 포함한 CTest 5개도 통과했다.

후속 [Editor 보고서](research/EDITOR_REPORT.md)에서 고정 3-pane E1~E3, 76개 검사와 16장 캡처를 확인했다.
같은 최종 소스로 UI 검사 총 228개, Python 38개, CTest 6개가 통과했다. Slint custom 내부 gesture와
세 대상의 native 내부 drag/drop을 분리하며, OS drag/drop·다른 부모로의 구조 변경·docking을 완료로 보지 않는다.

후속 [M1 보고서](research/M1_REPORT.md)에서 accent/spacing/font, MetricCard 추출, Latency 24→42ms binding,
1440px 4열/800px 2열을 검증했다. 네 대상 76개 검사와 캡처 24장, 기존 UI 회귀 228개를 함께 통과했다.
사전 등록 후 framework별 begin→finish 경과 시간과 실패 시도를 보존했으나 공통 준비·학습은 미계측이며
단일 AI 에이전트의 고정 순서 실행이다. P1-07~10 전체 완료나 생산성 순위로 해석하지 않는다.

### 1-B. 생산성·개발 경험 측정

| 작업 ID | 현재 상태 | 완료/미완료 사유·다음 행동 | 작업 | 산출물 | 검증·완료 조건 |
|---|---|---|---|---|---|
| P1-07 | 진행중 | 기록 도구와 네 대상의 캐시 기반 `install-ready`를 검증했다. 실제 설치·학습·구현과 창 관찰이 남았다. [상세](ROADMAP_STATUS.md#p1-07) | 환경 설치·학습·첫 구현 milestone 계측 | [등록 과제와 준비 검증](research/FIRST_IMPLEMENTATION_PROTOCOL.md) | 시작·완료 관찰, 설치/학습 시간 분리; 과거 시간을 추정하지 않음 |
| P1-08 | 완료 | 네 대상 × 네 라운드의 공통 변경 및 원인을 가린 자동 진단을 완료했다. 사람군 계측은 P1-10에서 관리한다. [상세](ROADMAP_STATUS.md#p1-08) | 변경/버그 수정/재사용 과제 계측 | [diff·증분 빌드·미리보기·자동 변경과 진단 경과](research/REPEATED_CHANGE_REPORT.md) | 16회 오류 검출·수정·원본 복귀, 실패 후보 및 원자료 보존 |
| P1-09 | 완료 | 네 대상에서 공통 MetricCard·Latency 경로의 수동 소스·기술·M1 diff와 실제 오류 진단을 대조했다. 원인을 가린 자동 진단은 P1-08에서 별도로 수행했다. [상세](ROADMAP_STATUS.md#p1-09) | 코드 복잡도와 진단 품질 비교 | [수동 코드·개념·오류 비교 보고서](research/COMPLEXITY_DIAGNOSTICS_REPORT.md) | 네 도구의 두 오류·복구와 기존 D1 기록 4건 재검증, CTest 134개·Python 439개 통과 |
| P1-10 | 진행중 | AI 4세션·사람 8명의 96슬롯 배정을 등록했고 운영 파일럿 8슬롯을 검증했다. 실제 참여자 등록·교차 반복·분석이 남았다. [상세](ROADMAP_STATUS.md#p1-10) | AI군과 사람군·순서 편향 통제 | [참여군 규약과 운영 절차](research/COHORT_TRIAL_PROTOCOL.md) | 실제 과제별 검증, 실패·중단·경험 차이 기록 |

후속 [D1 binding 오류 보고서](research/DEBUG_BINDING_REPORT.md)에서 네 대상에 같은 관찰 실패를 주입하고,
정상 build 후 M.render-update만 실패하는지 확인했다. 원본 source 바이트를 복구한 뒤 M1 19개씩을
재통과했다. 주입 위치와 답을 알고 수행한 자동 검출/복구이며 TTD/사람의 진단 시간은 null이다.
P1-09에서 수동 작성 범위와 도구 진단을 비교했고 P1-08에서 반복 변경과 원인을 가린 자동 진단을 검증했다. 독립 AI·사람군의 작성·진단 시간은 P1-10에서 추적한다. [P1-09 결과](research/COMPLEXITY_DIAGNOSTICS_REPORT.md) · [P1-08 결과](research/REPEATED_CHANGE_REPORT.md)

### 1-C. 런타임 측정과 해석

| 작업 ID | 현재 상태 | 완료/미완료 사유·다음 행동 | 작업 | 산출물 | 검증·완료 조건 |
|---|---|---|---|---|---|
| P1-11 | 진행중 | 화면 밖 단계 계측과 격리 데스크톱의 GDI 완료 48개를 검증했다. 실제 표시 경로의 관찰과 반복 실행이 남았다. [상세](ROADMAP_STATUS.md#p1-11) | startup·100/1k/10k 생성·layout/state 계측 | [화면 밖 단계](research/RUNTIME_COMPONENT_PHASES_REPORT.md) · [격리 GDI](research/RUNTIME_PREVIEW_GDI_REPORT.md) | 단계별 원자료·정확성·반복 통계와 표시 경계 검증 |
| P1-12 | 진행중 | R2 목록과 ANIM 화면 밖 24개 프로세스·17,280프레임을 검증했다. R3 유휴 본 실행은 전경 환경을 기다린다. [상세](ROADMAP_STATUS.md#p1-12) | 10k/100k list·animation·idle 계측 | [애니메이션 반복 결과와 원자료](research/RUNTIME_ANIMATION_REPORT.md) | 논리 행과 렌더 단위·기한 초과·유휴 상태 구분 |
| P1-13 | 진행중 | 화면 밖 계측, 격리 입력→GDI 전환 36개, D3D12 메모리 조회 60개를 검증했다. 실제 표시·물리 입력, 경쟁 OpenGL 메모리, 드라이버 내부 전송량이 남았다. [상세](ROADMAP_STATUS.md#p1-13) | CPU/GPU/메모리/draw/upload/latency 측정 | [경로별 계측 비용](research/RUNTIME_OBSERVER_REPORT.md) · [격리 입력→GDI](research/RUNTIME_PREVIEW_INPUT_REPORT.md) · [D3D12 메모리](research/D3D12_MEMORY_BUDGET_REPORT.md) | 같은 픽셀·지원 상태·원시 구간·실제 표시의 별도 관찰 |
| P1-14 | 진행중 | 격리 데스크톱 파일럿 2개를 포함해 10개 보관본을 집계했다. R3 검증 창은 5/36이며 세 회차 조건은 0개다. 실제 표시·입력 관찰이 남았다. [상세](ROADMAP_STATUS.md#p1-14) | 반복 실행과 통계 자동 집계 | [프로세스·반복 통계와 실행 범위](research/RUNTIME_COVERAGE_REPORT.md) | 준비 제외, 기록된 환경·VSYNC·cap·실패/결측 근거 |
| P1-15 | 진행중 | 비교 범위·결측과 네 가설의 중간 종합을 마쳤다. 최종 종합은 독립 참여군·R3 본 반복·실제 표시 자료를 기다린다. [상세](ROADMAP_STATUS.md#p1-15) | 비교 결과와 설계 가설 정리 | [중간 종합과 재개 조건](research/PHASE1_SYNTHESIS_REPORT.md) | 생산성과 성능 분리, backend/기능 차이에 의한 혼란 요인 설명 |

후속 [R1 시작 관찰 결과](research/RUNTIME_STARTUP_REPORT.md)에서 네 대상의 새 process 10회씩을
측정했다. launch→관찰 marker와 main entry→관찰 완료를 분리하며 source/binary/capture가 검증된
표본만 집계한다. process 종료 시간을 ready로 대체하지 않는다. 표시/TTFI/GPU/CPU frame cost는
미측정이며 P1-11의 제한된 시작 구간과 P1-14 통계 기반만 확보했다.

후속 [R2 목록 결과](research/RUNTIME_LIST_REPORT.md)에서 10k/100k와 다섯 요청을 24개 process로
측정했다. 준비 30회/측정 300회, version 330과 실제 scroll offset/row bounds를 확인했다.
측정 36,000개와 warmup 3,600개는 분리하며 per-run/pooled 통계를 구분한다. 최초 pilot 실패와
준비 절차 보강도 보존했다. observed 시간은 queue/timer/frame/adapter 오버헤드를 포함하며 순위가 아니다.

후속 [R3 기록](research/RUNTIME_IDLE_REPORT.md)은 idle CPU/메모리/GUI counter와 실제 창 상태를 계측한다.
pilot-06 12개 window는 통과했으나 본 실행은 상태 이탈/중간 종료/gate timeout으로 실패했다.
사용자가 PC 사용을 계속하도록 선택해 긴 전경 재측정은 보류했다. OS thread wakeups/GPU는 null이다.
[R4 창 없는 검증](research/RUNTIME_COMPONENTS_REPORT.md)은 100/1k/10k 생성·배치·갱신·제거를
네 프레임워크에서 실행해 12개 프로세스와 144개 관찰을 통과했다. Slint·ImGui는 수동 배치
변형이다. 화면 밖 캡처 16개를 보존했고, 공통 Windows 미리보기의 숨긴 창 출력도 원본과
일치했다. Slint의 화면 밖 텍스트 처리를 줄인 뒤 같은 시간 제한에서 화면 밖 RGB 예비 측정의
12개 조합이 모두 통과했다. 공통 미리보기에서 숨긴 창 입력 검사 36개와 별도 Windows
데스크톱의 그리기·단계 전환 16개가 통과했다. 요청 전후 프로세스 CPU·private memory·working set을
추가로 기록했다. Dear ImGui·RmlUi에는 GPU 타이머와 백엔드 draw·texture upload 계측을 연결했다.
추가로 세 회차의 새 프로세스 36개에서 측정 요청 288개를 수집하고 프로세스 중앙값을 집계했다.
RmlUi 뷰포트 geometry 검사 변형은 기존 관찰·픽셀을 유지하며 10,000개 생성의 draw를 10,044회에서 88회로 줄였다.
실제 화면 확인과 표시 성능 pilot은 후속이다.

**G1 통과 기준**: 핵심 네 대상 Settings 검증, 가능한 Dashboard/Editor 및 변경 과제 실행,
생산성·runtime의 실제 값 또는 구체적 미실행 사유, 코드/화면/실패 기록을 확보한다.
시각·기능 동등성이 없는 항목은 최종 순위에서 제외한다.
현재 ImGui의 `NewFrame+author+Render`와 RmlUi의 `Context::Update` samples는 구간이 달라 직접 순위를 낼 수 없다.
이 gate에서 아직 최종 아키텍처를 선택하지 않는다.

2026-11-11 [Phase 1 종합 검토](research/PHASE1_REPORT.md)에서 실제 값과 구체적 결측·실패 사유를 대조해
**G1 내부 검토를 통과**했다. 독립 후보 실험 착수에 대한 판정이며 개별 미완료 실험은 유지한다.

## 7. Phase 2 — 독립 작성 방식 후보와 엔진 대안

**선행**: G1 결과와 설계 가설. **현재**: P2-01 공통 계약과 P2-02/03 Builder·DSL의 headless 부분 과제 구현·검증 완료. AOT 대안·비용 pilot도 제한 범위 검증했다. 증분 3회차·MSVC 진단 연결, named component·동일 변경 C1·동적 목록14단계·scope 비용/복구 경계를 검증하고 CMake DSL 기본을 shared로 승격했다. 명시 schema로 초기 빈 목록·정확한 shape/rollback도 검증했다. AOT 생성 schema/action 계약을 일반 실행에 연결하고 renderer 선행 거부를 검증했다. 생성 계약의 변경/실패/복구도 격리 빌드14회로 확인했다. 명시 native host local state를 다섯 경로105 frame으로 검증했다. Hybrid도 독립 C++/외부 style로 기준17단계와 reload17 frame을 검증했다. Hybrid C1도 세 후보18단계 대조를 통과했다. 동적 목록14단계도 세 후보에서 일치했다. Hybrid host local state21단계도6경로126 frame으로 검증했다. Hybrid를 포함한 네 경로8/32/128 규모 pilot도36 process/1,404 frame으로 검증했다. 별도staging 복사 계수도24 process/168 frame으로 검증했다. Hybrid 입력 사전 검사 대안도12 process/84 frame으로 검증했다. 정상 값 변경의 행 복사 축소도12 process/96 frame으로 검증했다. 공유 모델의 구조 변경도12 process/252 trace frame으로 검증했다. counter-free 모델 비용도36 process/2,340 frame으로 보존했다. 보존 root 비용도108 process/7,020 current frame·check replay540 frame으로 검증했다. 초기/보존 모델 메모리 규약도72조건/216process 계획·합성 수지 검증14개로 고정했다. 저수준 할당 관측자도3process/66canary·event 수지/링크 분리로 검증했다. 모델 연결도72조건144process·Frame witness900·실제 요청/최종0 수지로 검증했다. 메모리 반복도72조건216process·수치/event/profile의72조건3회 일치·최종0 수지로 검증했다. 중첩 state/lifecycle 규약도40checkpoint/76action·reference Frame76·도메인 입력/14검사로 고정했다. Builder native도40checkpoint/76action·76Frame·logical47/47/live0·실제 owner 해제로 검증했다. 이후 DSL AST/AOT copy/shared·Hybrid도6경로456Frame으로 검증했다. 순수 layout도12process gate·비계측18process/2,520 sample event로 비교했다. C2도12snapshot/60build·864Frame·9compile/3startup 거부/복구로 검증하고 종합 감사10개의2,418hash 항목을 대조해 P2-12 등록 연구 비교를 완료했다. 이후 P2-06~11의 수명·상태·레이아웃·렌더링·플랫폼 입력·SDK 어댑터 연구를 완료했다. P2 연구의 G2 판정은 아래에 기록했다.
[17단계 공통 계약](research/AUTHORING_PROTOTYPES_REPORT.md), [Builder](research/CPP_BUILDER_REPORT.md), [독립 DSL과 두 후보 대조](research/DECLARATIVE_DSL_REPORT.md), [AOT·비용 pilot](research/DSL_AOT_REPORT.md), [증분·진단 연결](research/DSL_INCREMENTAL_REPORT.md), [컴포넌트·동일 변경 C1](research/AUTHORING_COMPONENT_REPORT.md), [동적 목록·ID·수명](research/AUTHORING_DYNAMIC_LIST_REPORT.md), [규모별 구간 계측](research/AUTHORING_SCALE_REPORT.md), [scope 계수·공유 대안](research/DSL_SCOPE_REPORT.md), [공유 경계·기본 승격](research/DSL_SCOPE_BOUNDARY_REPORT.md), [명시 schema·초기 빈 목록](research/DSL_EXPLICIT_SCHEMA_REPORT.md), [AOT 생성 계약](research/DSL_AOT_BINDING_REPORT.md), [계약 변경·증분 재생성](research/DSL_AOT_REGENERATION_REPORT.md), [component local state pilot](research/AUTHORING_LOCAL_STATE_REPORT.md), [Hybrid 독립 후보](research/HYBRID_CPP_STYLE_REPORT.md), [Hybrid C1](research/HYBRID_COMPONENT_CHANGE_REPORT.md), [Hybrid 동적 목록](research/HYBRID_DYNAMIC_LIST_REPORT.md), [네 경로 규모 pilot](research/HYBRID_SCALE_REPORT.md), [모델 staging 복사 계수](research/MODEL_TRANSACTION_COPY_REPORT.md), [Hybrid 입력 사전 검사](research/HYBRID_INPUT_PREFLIGHT_REPORT.md), [정상 값 변경 복사 축소](research/HYBRID_ROW_STAGING_REPORT.md), [공유 모델 구조 변경](research/HYBRID_ROW_STRUCTURE_REPORT.md), [counter-free 모델 비용](research/HYBRID_ROW_COST_REPORT.md), [과거 모델 보존 비용](research/HYBRID_ROW_HISTORY_REPORT.md), [모델 메모리 규약/합성 검증](research/HYBRID_ROW_MEMORY_REPORT.md), [native 관측자](research/ALLOCATION_OBSERVER_REPORT.md), [모델 메모리 연결 gate](research/MODEL_MEMORY_GATE_REPORT.md), [메모리3회 pilot](research/MODEL_MEMORY_PILOT_REPORT.md), [중첩 규약/oracle](research/AUTHORING_NESTED_STATE_REPORT.md), [Builder 중첩 구현](research/BUILDER_NESTED_STATE_REPORT.md), [중첩6경로 비교](research/NESTED_STATE_COMPARISON_REPORT.md), [순수 layout 대안](research/PURE_LAYOUT_REPORT.md), [C2 통제 비교](research/CONTROLLED_CHANGE_REPORT.md), [P2-12 종합 완료](research/P2_12_COMPARISON_REPORT.md), [Hybrid local state](research/HYBRID_LOCAL_STATE_REPORT.md).

### 2-A. 공통 실험 경계

| 작업 ID | 현재 상태 | 완료/미완료 사유·다음 행동 | 작업 | 산출물 | 검증·완료 조건 |
|---|---|---|---|---|---|
| P2-01 | 완료 | Settings9/Dashboard8의 공통 domain·recording 계약을 검증했다. GPU/OS UI 계약 전체가 아니다. [상세](ROADMAP_STATUS.md#completed) | 공통 domain/events/layout 요구·recording 계약 **완료(부분 과제)** | JSON oracle, C++ DTO/writer, test harness | Settings 9단계·Dashboard 부분 8단계, headless CTest 12개/Python 141개 통과 |
| P2-02 | 완료 | 독립 Builder의 기준17단계·state/layout/수명 부분 과제를 검증했다. 제품용 범용 Core는 후속이다. [상세](ROADMAP_STATUS.md#completed) | 후보 A: C++ Builder **완료(headless 부분 과제)** | `prototypes/cpp-builder/` | 자체 state/layout/조건/반복/component/theme, 실제 17단계·수명 검사 9개 시나리오 통과; 일반 UI/GPU 후속 |
| P2-03 | 완료 | 독립 DSL parser/checker/AST와 기준17단계·schema/rollback을 검증했다. 최종 문법은 미선정이다. [상세](ROADMAP_STATUS.md#completed) | 후보 B: 독립 DSL **완료(headless 부분 과제)** | `prototypes/declarative-dsl/` | parser/type checker/AST interpreter·위치 진단·C++ action·명시 Schema 초기 빈 목록, 실제 17단계·선언/rollback 검증 |
| P2-04 | 완료 | AOT·진단·증분14회·실패 보존/복구 등 제한 과제를 검증했다. 일반 IDE/clean 반복·cross compile은 후속이다. [상세](ROADMAP_STATUS.md#completed) | 후보 B의 AOT/runtime **pilot·증분·진단·생성 계약 변경 검증 완료(제한 범위)** | native C++/CompiledView, 기존 증분38회+계약 변경14회 | renderer 선행 거부·실패 생성물 보존/복구·무변경4회 검증; 일반 IDE·clean 반복 비교 후속 |
| P2-05 | 완료 | 독립 Hybrid 기준17/C1 18/동적14/host local state21단계·외부 style 검증을 완료했다. 일반 수명·통제 비용 비교는 남았다. [상세](ROADMAP_STATUS.md#completed) | 후보 C: C++ + 외부 Style/Theme 독립 구현 **완료(headless 기준·reload 부분 과제)** | `prototypes/hybrid-cpp-style/` | 기준17단계·외부 style reload17 frame·오류10종 보존, 독립 state/layout·C1 18/동적14/local state21단계 검증; 일반 수명·비용 비교 후속 |

최소 두 후보가 같은 과제를 완료해야 한다. 가능하면 A/B/C 세 후보를 비교한다.
공통으로 재사용할 수 있는 것은 domain fixture와 RenderCommand recording/test 도구다.
각 후보의 component/lifecycle/state/layout 구현 비용은 가리지 않고 기록한다.

### 2-B. 내부 구조를 작성 문법과 별도로 시험

| 작업 ID | 현재 상태 | 완료/미완료 사유·다음 행동 | 독립 실험 | 산출물 | 완료 조건 |
|---|---|---|---|---|---|
| P2-06 | 완료 | 중첩6경로 456Frame에 이어 공통 소유자·마운트·구독·비동기 효과와 17개 구조 이벤트를 검증했다. 제품 Core 통합은 Phase 4 후속이다. [상세](ROADMAP_STATUS.md#p2-06) | retained tree vs immediate generation | [수명 비교 보고서와 증거](research/LIFECYCLE_STUDY_REPORT.md) | 계수 6개·비계측 18개 프로세스, CPU 구간 표본 4,500개, CTest 133개·Python 430개 통과 |
| P2-07 | 완료 | 4개 모델·3개 규모의 변경·파생값·알림 순서·구독 수명과 작업자 FIFO를 검증했다. 제품 상태 API 선택은 Phase 3 후속이다. [상세](ROADMAP_STATUS.md#p2-07) | observable/computed/signal/explicit update | [상태 모델 결과와 증거](research/STATE_MODEL_REPORT.md) | 계수 12개·비계측 36개 독립 실행, 2,700개 비용 표본, CTest 132개·Python 430개 통과 |
| P2-08 | 완료 | Flex·양축 제약·DirectWrite·캐시 무효화 검증. 유리수 기준 516건과 전체 배치 204개 일치. [상세](ROADMAP_STATUS.md#p2-08) | Flex/Grid·양축 제약·intrinsic·증분 캐시 | [Flex 결과](research/FLEX_LAYOUT_REPORT.md) · 18개 비계측 process | 편집·resize·글꼴 갱신·거부와 복구 및 1,836개 측정 event 검증 |
| P2-09 | 완료 | 네 렌더링 경로의 픽셀·순서·clip·배치·부분 갱신·복구 검증. 독립 픽셀 대조 128개 frame 및 비용 표본 3,024건. [상세](ROADMAP_STATUS.md#p2-09) | scene graph/display list/즉시 실행/dirty tile | [결과 및 실행 증거](research/RENDERING_STRUCTURE_REPORT.md) | 동일 픽셀·실패 복구·CPU 비용 비교 완료 |
| P2-10 | 완료 | 입력 라우팅·포커스·캡처·IME 수명·의미 구조를 검증했다. 실제 사용자 IME 세션·후보창·스크린 리더와 제품 통합은 Phase 7 후속이다. [상세](ROADMAP_STATUS.md#p2-10) | Windows용 공통 입력 모델과 UI Automation 경계 실험 | 독립 실행 3회·공통 6개·Windows 7개 항목 | 실제 User32 포커스·캡처·UIA 조회, 재현 가능한 IME 조합·취소·중복 방지. CTest 127개·Python 430개 통과 |
| P2-11 | 완료 | 안정 SDK 공개 API로 UI geometry·한글·텍스처·클립·합성, 펜스·실제 WARP 장치 제거 및 복구를 검증했다. swapchain과 제품 통합은 Phase 5 후속이다. [상세](ROADMAP_STATUS.md#p2-11) | CPU mock → GraphicsSDK D3D12 → 전체 RGBA readback | [보고서와 실행 증거](research/SDK_RENDERER_REPORT.md) | 독립 실행 4회·25프레임·2,962,721 픽셀 일치. validation 오류와 종료 자원 수 0 |
| P2-12 | 완료 | 세 후보의 등록 정확성·비용/메모리·중첩6경로·순수 layout·C2 변경/진단·종합 감사를 마쳤다. G2/제품·사람군 판단은 별도다. [상세](ROADMAP_STATUS.md#p2-12) | 후보 정확성·비용·같은 변경 **완료(등록 headless 연구 비교)** | 중첩456Frame·layout18process/2,520 sample event·C2 12snapshot/60build/864Frame·10감사 | CTest124개/Python430개·2,418hash 항목·source/CSV/거부/복구/수명 감사 통과; 최종 문법/Core 미선정 |

**G2 통과 기준**: 최소 두 실행 후보, 같은 화면·이벤트·상태의 정확성, 실제 비용 자료,
State/Layout/Rendering 비교, SDK 연동 범위와 미지원 요구가 확보되어야 한다.
Mock 결과는 GPU 성능으로 보고하지 않는다. 출력이 없는 parser만으로 DSL UI 후보 완료를 선언하지 않는다.

2026-11-23 **G2 CONDITIONAL**. 독립 후보·공통 기능·엔진 및 플랫폼 연구를 재검증했다. 동일 조건의 작성·수정 생산성과 후보 통합 비용이 부족해 독립 P3 검토를 진행한다. [판정·근거](research/G2_REVIEW.md)

산출물: `docs/prototypes/CANDIDATE-A/B/C.md`, `STATE-MODEL-EXPERIMENTS.md`,
`LAYOUT-EXPERIMENTS.md`, `RENDERING-EXPERIMENTS.md`, `GRAPHICSSDK-ADAPTER.md`, `PROTOTYPE-RESULTS.md`.

## 8. Phase 3 — 평가·품질 게이트·최종 설계 기준선

**선행**: G2. **현재**: CONDITIONAL 범위의 독립 검토 진행중. 최종 아키텍처 승인은 보류한다. [P3 평가·품질 검토](research/PHASE3_ASSESSMENT.md)

| 작업 ID | 현재 상태 | 완료/미완료 사유·다음 행동 | 작업 순서 | 산출물 | 검증·완료 조건 |
|---|---|---|---|---|---|
| P3-01 | 완료 | A~G에서 같은 중첩 편집, 오류와 복구 및 Settings·Dashboard 목록을 검증했다. 적용 경과·별도 빌드 비용·미측정 범위를 기록했다. [상세](ROADMAP_STATUS.md#p3-01) | 후보별 동일 변경·오류 수정 과제 재실행 | [A~G 실행 결과](research/PHASE3_AUTHORING_MATRIX.md) | 동일 입력과 성공 조건의 기능 결과 및 비용 근거 확보 |
| P3-02 | 완료 | A~G의 42개 평가 항목에 증거를 등록했다. API·CPU 갱신 두 축을 정규화했고 결측 네 축과 종합 순위는 보류했다. [상세](ROADMAP_STATUS.md#p3-02) | 사전 가중치로 정량/정성 평가 | [평가 결과·원자료](research/PHASE3_EVIDENCE_ASSESSMENT.md) | 생산성 25%, API 20%, runtime 20%, 디자인 15%, 유지보수 10%, tooling 10% |
| P3-03 | 완료 | 31개 시나리오에서 관측 순서, 결측 경계 651건, 디자인·생산성의 동점 조건과 프로세스 편차를 검증했다. [상세](ROADMAP_STATUS.md#p3-03) | 민감도 분석과 불확실성 검토 | [시나리오와 결과](research/PHASE3_WEIGHT_SENSITIVITY.md) | 근소한 순위 변화를 압도적 승자로 해석하지 않음 |
| P3-04 | 완료 | 23개 기준의 설계·실험 구현·제품 통합 판정과 잔여 조건을 기록했다. ASan 수명 롤백 결함을 수정해 최종 검사 25개가 통과했다. 제품 게이트는 BLOCKED다. [상세](ROADMAP_STATUS.md#p3-04) | Architecture/Product/Performance/DX gate 심사 | [품질 게이트 판정과 근거](research/PHASE3_QUALITY_GATES.md) | 설계 수용 가능과 구현 검증을 별도 표시, 필수 실패 시 채택 불가 |
| P3-05 | 완료 | ADR 0001~0006에 선택·비교 대안·실험 범위·비용·재검토 조건을 확정했다. P3-07 예제와 제품 채택 조건을 연결했다. [상세](ROADMAP_STATUS.md#p3-05) | 작성·lifecycle·state·layout·render·style 선택 | [ADR 0001~0006 설계 결정](adr/README.md) | 대안/측정 근거/선택/미채택 이유/비용/위험/재검토 조건 |
| P3-06 | 완료 | 텍스트·IME·플랫폼 호스트, SDK 어댑터, Designer·Hot Reload·로드/빌드·진단을 결정했다. 실제 OS·표시·IDE·배포 AOT 수용 조건을 기록했다. [상세](ROADMAP_STATUS.md#p3-06) | text/IME·SDK·개발 도구 방향 선택 | [ADR 0007~0009 결정](adr/README.md) · [Release 실행 근거](research/PHASE3_PLATFORM_TOOLING_ADRS.md) | OS/SDK의 실제 한계와 후속 검증 경로 명시 |
| P3-07 | 완료 | 세 예제의 두 작성 경로 136프레임, 진단, 편집·증분 빌드, D3D12 하드웨어·WARP Viewport를 검증했다. [상세](ROADMAP_STATUS.md#p3-07) | 선택 API로 Settings/Dashboard/Editor 최소 예제 검증 | [실행 예제·API 사용성 검토](research/PHASE3_SELECTED_API.md) | binding/theme/component·원본 진단·도킹/Viewport 확장 확인 |
| P3-08 | 완료 | 기준선·검증 인덱스를 작성했고 사용자가 Phase 4 착수를 승인했다. G3 제품 수용 증거는 게이트별로 추적한다. [상세](ROADMAP_STATUS.md#p3-08) | 설계 기준선 확정 및 Phase 4 착수 승인 | [설계 기준선](PHASE3_DESIGN_BASELINE_DRAFT.md) · [P3-08 검증 인덱스](../benchmarks/results/phase3/2026-11-24/design-baseline-01/summary.json) | 설계 항목·구현 순서·위험과 잔여 증거를 등록하고 착수 결정을 기록 |
| P3-09 | 완료 | Editor의 C++ Builder·XML 경로 24프레임과 롤백 8건, 이전 작업자 완료 거부 8건, 종료 뒤 구독 0개를 확인했다. [상세](ROADMAP_STATUS.md#p3-09) | 독립 headless 통합 검증 | [선택 경로의 수명·실패 실행 기록](research/PHASE3_INTEGRATED_LIFETIME.md) | 재진입·실패·이전 핸들·종료 검증 및 Release·ASan 통과 |

**G3 통과 기준**: 조사→실험→점수→품질 gate→ADR→실행 API 예제가 연결되어야 한다.
**현재 G3 BLOCKED**. 사용자 승인으로 Phase 4 개발에 착수했다. 제품 통합 증거가 충족되면 G3를 재판정한다. [게이트별 결측](PHASE3_DESIGN_BASELINE_DRAFT.md#g3-판정과-남은-검증)
필수 영역이 결측이면 해당 선택은 보류한다. 필요한 추가 실험을 작업 ID로 등록한다.
보류된 선택에 의존하는 대규모 Core/DSL compiler 작업은 착수하지 않는다.
채택하지 않은 후보도 소스와 결과를 보존한다.

### P3 언어 보완과 후속 구현

기존 Phase 번호와 승인 조건을 유지한다. 언어 `0.1.0-preview`의 완료 범위는 설계·초안 문서와 하나의 Settings 경로다. 제품 패키지 버전은 현재 `0.0.1`이다. [작성 방식 결정](adr/0010-gxml-gcss.md) · [개발 인수인계](AI_HANDOFF.md)

| 작업 ID | 상태 | 범위와 완료 증거 |
|---|---|---|
| P3-10 | 완료 | P0~P3 상태·벤치마크, 공개 SDK 경계와 Sandbox 구조 검토. GXML·GCSS 방향과 기존 C++ 경로의 호환 범위를 ADR 0010에 기록. |
| P3-11 | 완료 | GXML 문법·스키마 초안에 요소·바인딩·권한·실험 구현 한계를 명시. [GXML 규격](GXML_SPEC.md) |
| P3-12 | 완료 | GCSS Core·Native·Graphics·Game 초안에 표준 호환 범위·동적 동작·런타임 위임을 정의. [GCSS 규격](GCSS_SPEC.md) |
| P3-13 | 완료 | 공통 컴파일러·IR·Runtime·Designer/LSP, 네 AOT 후보와 Sandbox 어댑터의 설계 및 비교 계획을 기록. [컴파일러 설계](GXML_COMPILER.md) |
| P3-14 | 완료 | Windows에서 제한 문법의 Settings 해석·C++ AOT 5프레임, 진단·결정론·입력 제한·성능과 기존 Release/ASan 회귀 검증. [실험 결과](research/GXML_PHASE3_REPORT.md) |
| P3-15 | 완료 | 언어 보완의 완료 범위, 기능별 상태, 버전·후속 Phase 대응, 마이그레이션과 인수인계 기록. |

아래 순서는 Core·렌더·레이아웃·도구 작업과 함께 사용한다. 각 제품 작업은 해당 기반 API와 플랫폼 검증 조건을 따른다.

| 작업 ID | 상태 | 언어 버전 후보 | 선행·수용 조건 |
|---|---|---|---|
| P4-08 | 완료 | 0.2 등록 스키마 | 등록 타입·속성·슬롯의 공유 레지스트리와 `--validate`·`--describe-schema`. XML 제한, 참조 타입, 컴포넌트·바인딩·리소스 순환과 기존 Settings 생성 호환 검증. [상세](ROADMAP_STATUS.md#p4-08) |
| P4-09 | 완료 | 0.2 공통 문서·GCSS Core | `--compile-core`와 C++ 작성이 같은 `DocumentSession`을 사용한다. 템플릿, 타입 바인딩·명령, 테마 토큰·리소스, 선택·cascade·상속 및 실제 컨트롤 상태를 대조했다. [상세](ROADMAP_STATUS.md#p4-09) |
| P5-08 | 완료 | 0.3 제품 IR 후보 | 버전형 `.guir`와 설치 Core 검증 로더, 등록 타입·리소스·원본 범위 및 7개 프레임 동등성. Graphics 지원·fallback·펜스 경계를 기록했다. [상세](ROADMAP_STATUS.md#p5-08) |
| P5-09 | 완료 | 0.3 AOT·배포 후보 | C++/Binary UI/Bytecode/Hybrid 네 출력, 전용 구성 명령·문자열 풀, Hybrid 토폴로지 지문, 콘텐츠 캐시와 CMake 증분 빌드. 10개·500개 노드에서 동일 화면과 비용을 측정했다. [상세](ROADMAP_STATUS.md#p5-09) |
| P8-07 | 완료 | 0.4 IDE | 공통 컴파일러 기반 LSP, 자동완성·hover·정의 이동·UTF-16 진단과 IR 원본 범위. 실제 VS Code의 저장 전 버퍼와 외부 파일 감시를 대조했다. [상세](ROADMAP_STATUS.md#p8-07) |
| P8-08 | 완료 | 0.4 시각 편집 | Core Canvas·Hierarchy·GXML/GCSS Inspector, 개정 기반 부분 패치·주석 보존·Undo/Redo와 소스/렌더러 오류 복구를 실제 VS Code에서 검증했다. [상세](ROADMAP_STATUS.md#p8-08) |
| P9-07 | 미진행 | 0.5 확장·소비자 | P5-07, P7과 P9-05. GCSS Game과 Native/Graphics 확장 소비, Sandbox 독립 어댑터, HUD·월드 UI·게임패드와 사용자 UI 권한·쿼터 검증. |
| P10-08 | 미진행 | 0.6 배포 후보 | P10-01~07 및 P5-09/P8/P9 언어 수용. 플랫폼·SDK 설치, 배포 모드, 제품 API·문서 포맷 호환성·성능 및 릴리스 회귀. |

## 9. Phase 4 — GraphicsUI Core

**Phase 4 Core 완료 · G4 통과**. P4-01~07에서 SDK 없는 Core 계약과 두 headless 예제를 검증했다. G3의 잔여 기술 조건은 제품 단계별 수용 기준으로 추적한다. [착수 결정](ROADMAP_STATUS.md#phase4-entry)

| 작업 ID | 현재 상태 | 완료/미완료 사유·다음 행동 | 구현 순서 | 산출물 | 검증·완료 조건 |
|---|---|---|---|---|---|
| P4-01 | 완료 | `GraphicsUI::Core` 0.0.1과 오류·할당·소유권 정책을 검증했다. Windows Release 8개·ASan 1개와 독립 설치 소비자가 통과했다. [상세](ROADMAP_STATUS.md#p4-01) | 공개 namespace/target/version/error/memory 계약 | 독립 C++23 Core와 [API 문서](CORE_API.md) | SDK/GPU 헤더 없는 Core, 기본 예외/오류 정책 일관성 |
| P4-02 | 완료 | Core가 retained 트리와 세대 핸들을 게시한다. 부모·자식, 재정렬·삭제, 콜백 중 해제, 할당 실패 롤백을 검증했다. [상세](ROADMAP_STATUS.md#p4-02) | 선택한 component/lifecycle/identity 모델 | [`ComponentTree`](CORE_API.md#컴포넌트-트리와-수명) | 부모/자식·reorder·삭제·callback 중 해제·수명 검사 |
| P4-03 | 완료 | 제품 상태 트랜잭션과 동적 computed, 세대 기반 구독 해제, UI 스레드 FIFO와 재진입·종료를 검증했다. [상세](ROADMAP_STATUS.md#p4-03) | State 및 subscription/computed/dispatch | [`StateStore`](CORE_API.md#state-store) | 변경 전파·해제·재진입·비동기 UI thread 전달 검사 |
| P4-04 | 완료 | capture/target/bubble, 포커스 순환, 포인터별 캡처와 단축키를 검증했다. 제거된 세대의 후속 입력을 거부한다. [상세](ROADMAP_STATUS.md#p4-04) | event routing/focus/pointer capture/shortcut | [`InputDispatcher`](CORE_API.md#input-dispatcher) | 삭제된 대상 접근 금지, focus 이동·capture 해제 검사 |
| P4-05 | 완료 | SDK 없이 Row/Column을 측정·배치한다. 크기 변경, 숨김, 조건부 제거·재삽입, 반복 컴포넌트 순서와 hit-test를 검증했다. [상세](ROADMAP_STATUS.md#p4-05) | 기본 Row/Column/제약·intrinsic layout | [Core 레이아웃 API](CORE_API.md#layout) | resize/hidden/조건부/repeated component의 결정적 배치 |
| P4-06 | 완료 | 배치 프레임을 도형·텍스트·클립의 불변 display list로 변환한다. Mock의 명령 순서·재현·실패 보존을 검증했다. [상세](ROADMAP_STATUS.md#p4-06) | RenderCommand와 Mock Renderer | [Core 렌더 API](CORE_API.md#rendering) | geometry/text/clip 순서·동일 입력 동일 recording |
| P4-07 | 완료 | Hello World와 Settings의 스냅샷, 저장 거부·입력·크기 변경과 Settings의 반복 마운트 및 설치 소비자를 검증했다. [상세](ROADMAP_STATUS.md#p4-07) | Hello World·Settings와 Core 테스트 | [headless 예제](CORE_API.md#headless-examples) | 반복 생성/제거·수명·상태·layout·event 정확성 |

**G4 PASS.** 두 제품 Core 예제가 창·GPU 없이 실행됐다. SDK 없는 Core와 독립 설치 예제, 스냅샷과 반복 수명 검사를 통과했다. [실행 절차와 증거](CORE_API.md#headless-examples)

## 10. Phase 5 — GraphicsSDK GPU Renderer

**현재**. G4와 P5-01~07을 완료했다. WARP·GTX에서 동일 GPU 큐의 Viewport 합성, CPU·GPU 구간, 리사이즈와 복구를 검증했다. 사용자가 Win32 데스크톱 표시를 직접 확인하여 Windows D3D12 범위에서 **G5 PASS**를 기록했다.

| 작업 ID | 현재 상태 | 완료/미완료 사유·다음 행동 | 구현 순서 | 산출물 | 검증·완료 조건 |
|---|---|---|---|---|---|
| P5-01 | 완료 | 고정 SDK의 공개 API로 D3D12 장치·기능을 협상했다. 하드웨어·WARP 전체 RGBA, 미지원 오류·명시적 Mock 대체, SDK 변경 거부와 Core 설치를 검증했다. [상세](ROADMAP_STATUS.md#p5-01) | RenderCommand→SDK adapter와 capability 협상 | [GraphicsUI::SdkRenderer](SDK_RENDERER.md) | public API만 사용, 미지원 기능의 명시적 오류/대체 경로 |
| P5-02 | 완료 | D3D12 하드웨어·WARP·validation에서 새 지오메트리 각각 712픽셀과 기존 사각형을 대조했다. 인덱스·포맷·행 정렬·데이터 용량 등 18개 경계를 거부했다. [상세](ROADMAP_STATUS.md#p5-02) | UI vertex/index/buffer/texture upload | [인덱스 지오메트리 및 RGBA8 업로드](SDK_RENDERER.md#인덱스-지오메트리와-rgba8-텍스처) | stride/alignment/format·index bounds 및 전체 RGBA readback 검증 |
| P5-03 | 완료 | WARP·GTX 1660 SUPER·하드웨어 validation의 100/125/150/200% DPI 1,004픽셀씩 대조했다. 최대 채널 차 1이고 validation 오류는 0건이었다. [상세](ROADMAP_STATUS.md#p5-03) | pipeline/blend/scissor/clip 및 painter order | [DisplayList 합성과 DPI](SDK_RENDERER.md#displaylist-합성과-dpi) | source-over·대상 알파·중첩 scissor·DPI 픽셀 경계 검증 |
| P5-04 | 완료 | WARP·GTX·validation의 DirectWrite 기준 2,688픽셀씩 일치. 한글 대체, COLR v0, 누락 표시, 아틀라스 1→3페이지 확장과 초기화 후 동일 출력을 검증했다. [상세](ROADMAP_STATUS.md#p5-04) | font atlas/text quad 및 resource cache | [글꼴 등록과 글리프 아틀라스](SDK_RENDERER.md#글꼴-등록과-글리프-아틀라스) | glyph upload·atlas 확장·참조 보존·누락 glyph 처리 |
| P5-05 | 완료 | 기준과 최적화 경로의 8,183,808픽셀이 바이트 단위로 일치했다. 다시 그린 프레임은 드로우 37→2회, 동일 프레임은 제출과 GPU 전송 0을 확인했다. [상세](ROADMAP_STATUS.md#p5-05) | batching/scene graph·offscreen cache | [렌더 계측과 완료 프레임 캐시](SDK_RENDERER.md#렌더-계측과-완료-프레임-캐시) | 최적화 전후 전체 이미지 일치, call/upload/cache 지표 확보 |
| P5-06 | 완료 | UI 해제 뒤 역순 완료, 숨긴 Win32 swapchain 리사이즈·이전 티켓 거부, WARP 2회·GTX 1회 장치 복구를 확인했다. [상세](ROADMAP_STATUS.md#p5-06) | fence·in-flight 자원·resize/device loss | [프레임 티켓과 복구](SDK_RENDERER.md#프레임-티켓과-win32-표면-수명) | submit 후 UI 삭제·resize·복구·실패 정리와 종료 자원 0 검증 |
| P5-07 | 완료 | WARP·GTX에서 Settings 합성·클립·복구, 픽셀 읽기 없는 Present와 CPU·GPU 구간을 검증했다. 데스크톱 표시는 사용자가 직접 확인했다. 자동 표시 지연은 `null`이다. [상세](ROADMAP_STATUS.md#p5-07) | CPU/GPU timing·외부 viewport·presentation | [Win32 Settings/Viewport 예제](SDK_RENDERER.md#win32-settings와-viewport) | 사용자 표시 확인·화면 밖 검증·GPU 질의 범위 및 자동 관측 결측 |

**G5 통과 기준**: 실제 UI geometry와 text, clip, upload, ownership, resize/loss 경로가 검증되어야 한다.
지원 backend는 실제 성공한 환경만 표기한다. Metal이나 미검증 Vulkan 경로를 지원 완료로 표시하지 않는다.
SDK 기능 부족이 발견되면 `GRAPHICSSDK_REQUIREMENTS.md`에 기록하고 SDK 원본은 변경하지 않는다.

## 11. Phase 6 — Layout·Theme·기본/데이터 컴포넌트

**선행**: G4의 Core/layout 계약. GPU 시각 검증은 G5 필요. **현재**: P6-01~04를 완료했다.

| 작업 ID | 현재 상태 | 완료/미완료 사유·다음 행동 | 구현 순서 | 산출물 | 검증·완료 조건 |
|---|---|---|---|---|---|
| P6-01 | 완료 | Flex 배분과 하위 트리 재측정, 균등 열 Grid, 부분 intrinsic 무효화 및 전체 측정과 일치하는 배치를 검증했다. [상세](ROADMAP_STATUS.md#p6-01) | flex/grid/intrinsic/min-max/overflow | [고급 레이아웃](CORE_API.md#layout) | 중첩 제약·부분 무효화·resize 참조 검증 |
| P6-02 | 완료 | Core의 간격·글꼴·색상 토큰과 폭 규칙, 무효화 및 테마 변경 실패 시 상태 보존을 검증했다. Settings에서 색상 전환은 배치를 재사용한다. [상세](ROADMAP_STATUS.md#p6-02) | responsive rules·spacing/font/color tokens | [테마와 반응형 스타일](CORE_API.md#style) | light/dark·폭 변경·테마 재게시와 무효화 |
| P6-03 | 완료 | Text·Button·Toggle·Slider·ComboBox·TextInput을 Settings에 연결했다. 포커스·캡처, 키보드·목록 선택, 확정 입력 검증을 확인했다. [상세](ROADMAP_STATUS.md#p6-03) | Text/Button/Toggle/Slider/ComboBox/TextInput | [기본 입력 컴포넌트](CORE_API.md#controls) | enabled/disabled/hover/focus/keyboard/validation 일관성 |
| P6-04 | 완료 | 1만·10만 항목의 각 257프레임에서 최대 7행을 실현하고, 스크롤·삽입·재정렬·삭제 뒤 키 기반 선택과 위치를 확인했다. [상세](ROADMAP_STATUS.md#p6-04) | ScrollView/ListView와 stable selection | [가상 목록](CORE_API.md#scroll) | 두 축 스크롤·소수 경계·대량 키 선택 및 모델 갱신 |
| P6-05 | 완료 | 정렬·필터·계층 펼치기와 모델 갱신 뒤 키 기반 선택을 검증했다. 10만 항목에서 보이는 행은 프레임당 최대 7개였다. [상세](ROADMAP_STATUS.md#p6-05) | TableView·TreeView | [데이터 뷰 API](CORE_API.md#data-views) | 1만·10만 항목, 계층 이동·재정렬·삭제 뒤 선택 검증 |
| P6-06 | 완료 | 자식 클립·그리기 순서와 D3D12 픽셀을 확인했다. 재생·재시작·취소가 동작하며 유휴 상태에서는 재기록이 없었다. [상세](ROADMAP_STATUS.md#p6-06) | 그라데이션·그림자·이동/균등 배율·불투명도·애니메이션 | [Core 표현 API](CORE_API.md#visual-effects) | DPI별 색·알파·클립 비교, 유휴 재기록 0회와 CPU 프레임 비용 기록 |
| P6-07 | 완료 | 공통 fixture와 M1을 제품 Core로 실행했다. 테마·800px 재배치·10만 행 가상화와 D3D12 화면 19개를 확인했다. [상세](ROADMAP_STATUS.md#p6-07) | Settings·Dashboard·Editor와 M1 | [공통 화면 예제](CORE_API.md#common-screens) | 입력·레이아웃·테마·가상화·M1 상태/화면과 공통 API 검토 |

**G6 PASS** · 공통 fixture의 세 화면을 재사용 가능한 Core API로 구성했다. 테마·반응형·가상화와 M1의 변경·오류·복구를 논리 입력 및 D3D12 화면 밖 렌더에서 검증했다. [완료 범위](ROADMAP_STATUS.md#p6-07)
Docking은 별도 작업이며 Split 구현으로 자동 완료 처리하지 않는다.

## 12. Phase 7 — Text·한글 IME·접근성·플랫폼 품질

**선행**: Phase 3의 경계 설계, G4/5/6의 입력·text 기반. **현재**: 제품 예제 자동 검증과 플랫폼별 실기 수용을 추적한다.

| 작업 ID | 현재 상태 | 완료/미완료 사유·다음 행동 | 구현 순서 | 산출물 | 검증·완료 조건 |
|---|---|---|---|---|---|
| P7-01 | 완료 | UTF-8 바이트 기준으로 스칼라·그래핌 경계를 제공한다. Windows에는 DirectWrite를 유지하고 이식형 후보를 격리 검증했다. [상세](ROADMAP_STATUS.md#p7-01) | Unicode·grapheme·shaping·fallback 정책 | [텍스트 처리 기준과 라이선스](TEXT_PIPELINE.md) | Unicode 17 공식 766개, DirectWrite 9개, HarfBuzz 7회·FreeType 래스터 3개 |
| P7-02 | 완료 | 그래핌 단위 편집을 Settings에 연결했다. 거부된 붙여넣기·이전 포커스의 입력을 검증했고 Win32에서 선택·캐럿의 픽셀 클립을 확인했다. [상세](ROADMAP_STATUS.md#p7-02) | 캐럿·선택·삭제·클립보드·undo/redo | [TextInput 편집 API](CORE_API.md#text-editing) | 조합 문자·emoji ZWJ·Indic 삭제, 범위 교체·복사·붙여넣기, 실행 취소와 선택 복원 |
| P7-03 | 진행중 | 제품 IMM32 조합·후보창을 연결하고 세 언어 입력 fixture를 검증했다. 실제 IME 입력과 후보창 관찰이 남았다. [상세](ROADMAP_STATUS.md#p7-03) | Windows IME 실기 검증 | [Settings 조합 예제](WINDOWS_IME.md) | 조합·확정·취소·포커스·DPI 자동 통과, 실제 한국어·일본어·중국어 입력 대기 |
| P7-04 | 진행중 | GTK4 내장 입력과 AppKit 클라이언트 자동 검증을 통과했다. 실제 입력기의 조합과 후보창 관찰이 남았다. [상세](ROADMAP_STATUS.md#p7-04) | Linux/macOS text-input bridge | [플랫폼별 입력 예제](NATIVE_TEXT_INPUT.md) | 실제 환경에서 조합·선택·포커스 이동과 후보 위치 기록 |
| P7-05 | 진행중 | Windows UI Automation 조회·동작·알림과 키보드 순회 자동 검증을 통과했다. 실제 스크린 리더와 Linux·macOS 어댑터 확인이 남았다. [상세](ROADMAP_STATUS.md#p7-05) | 의미 구조·키보드 탐색·OS 접근성 어댑터 | [Windows 접근성](WINDOWS_ACCESSIBILITY.md) | 역할·이름·값·상태·포커스와 실제 스크린 리더 확인 |
| P7-06 | 진행중 | WARP와 GTX 1660 SUPER에서 Win32 다중 창·DPI·OLE 드롭을 검증했다. 실물 모니터 이동·외부 드래그·시스템 클립보드, 다른 OS 확인이 남았다. [상세](ROADMAP_STATUS.md#p7-06) | 다중 DPI·다중 창·드래그 앤 드롭·국제화 | [Windows 플랫폼 품질](WINDOWS_PLATFORM.md) | 모니터 이동·배율·클립보드·입력 수명·문자 방향 검토 |

**G7 통과 기준**: 한글 문자열이 보이는 수준을 넘어 실제 IME composition과 편집이 동작해야 한다.
접근성은 API의 존재와 OS 보조 기술의 실제 인식 결과를 구분한다.
플랫폼별 미지원/미검증은 release 문서에 남기며 다른 OS의 성공을 그대로 전용하지 않는다.

## 13. Phase 8 — Developer Tools와 반복 개발 경험

Phase 1에서 확인한 병목을 바탕으로 P8-01~06의 Core·Win32 개발 도구를 검증했다. P8-07~08에서는 등록 스키마와 IR을 VS Code 언어 서비스와 시각 편집에 연결했다.

| 작업 ID | 현재 상태 | 완료/미완료 사유·다음 행동 | 구현 순서 | 산출물 | 검증·완료 조건 |
|---|---|---|---|---|---|
| P8-01 | 완료 | Core 콘솔과 Windows 패널이 실제 Settings 트리에서 선택, 제거·재삽입과 새 세대를 표시한다. [상세](ROADMAP_STATUS.md#p8-01) | UI tree·identity·선택 검사 | [컴포넌트 인스펙터](COMPONENT_INSPECTOR.md) | 실제 노드 선택·생성/삭제 반영, 수명 접근 안전성 |
| P8-02 | 완료 | Core 제약·캐시 결정, Settings 프레임 재사용과 오류 재현을 검증했다. [상세](ROADMAP_STATUS.md#p8-02) | 제약·배치·무효화·캐시 진단 | [레이아웃 디버거](LAYOUT_DEBUGGER.md) | 잘못된 제약과 invalidation 원인을 실제 오류 과제에서 찾음 |
| P8-03 | 완료 | Settings에서 실제 계산·구독 경로를 표시한다. 새 세대의 연결 누락, 정상 복구·알림과 만료 항목을 Core에서 재현했다. [상세](ROADMAP_STATUS.md#p8-03) | 평가 의존성과 구독 검사 | [바인딩 인스펙터](BINDING_INSPECTOR.md) | source→consumer 경로·끊어진 binding·잔존 구독 진단 |
| P8-04 | 완료 | Win32 Settings에서 CPU 단계, 업로드 바이트, 비동기 D3D12 타임스탬프를 표시한다. 기본 비활성화와 WARP·GTX에서 총 864프레임의 계측 비용을 검증했다. [상세](ROADMAP_STATUS.md#p8-04) | update/layout/render/upload/GPU partition | [프레임 프로파일러](FRAME_PROFILER.md) | CPU/GPU 분리, instrumentation overhead와 disabled 상태 기록 |
| P8-05 | 완료 | Win32 Settings 테마 토큰 편집, 오류 필드 진단, 이전 프레임 보존, 재적용과 초기화를 Core·WARP·GTX에서 검증했다. [상세](ROADMAP_STATUS.md#p8-05) | theme editor·live preview·reload | [테마 편집기](THEME_EDITOR.md) | 마지막 정상 화면 유지·오류 위치·상태 보존 범위·reload 실패 복구 |
| P8-06 | 완료 | 설치 Core로 카운터 실습을 빌드하고 초기·클릭·축소의 스냅샷을 대조했다. 수정·차이 탐지·원본 복구 4회를 검증했다. [상세](ROADMAP_STATUS.md#p8-06) | snapshot·component docs·API examples | [UI 회귀 및 학습 도구](SNAPSHOT_LEARNING.md) | 결정적인 스냅샷, 예제 외부 빌드, 실제 수정 시간 재측정 |

P8-07~08의 작업 상태와 수용 근거는 언어 후속 구현 표에서 확인한다. [언어 후속 구현](#p3-언어-보완과-후속-구현)

**G8 통과 기준**: 도구가 실제 binding/layout/performance 오류를 재현·진단하는 데 도움이 되어야 한다.
preview/hot reload 범위를 문법·style·C++ 구조별로 명시한다. 모든 변경의 무빌드 반영을 약속하지 않는다.

## 14. Phase 9 — 전문 앱 독립 데모

**선행**: G5/G6 및 데모가 사용하는 입력/플랫폼 기능의 검증. **현재**: Dock 저장, Media Editor의 타임라인과 D3D12 Preview, Game Editor의 공유 씬·Node Graph 및 깊이 Viewport를 검증했다. 전문 앱 장시간 통합 수용이 남아 있다.

| 작업 ID | 현재 상태 | 완료/미완료 사유·다음 행동 | 구현 순서 | 산출물 | 검증·완료 조건 |
|---|---|---|---|---|---|
| P9-01 | 완료 | Core 분할·탭·포커스·분리 창의 버전형 저장과 복원, 실제 Win32 HWND의 96·120·192 DPI 메시지·이동·재도킹·손상 파일 보호를 검증했다. [상세](ROADMAP_STATUS.md#p9-01) | Dock/undock/persistence | [Core API와 독립 데모](DOCKING.md) | drag/resize/tab/focus/layout 저장·복원·multi-DPI 자동 검사 |
| P9-02 | 완료 | Dock 패널의 샘플 라이브러리·Inspector·효과·오디오 상태를 연결했다. Win32 편집과 저장 복원, 10만 클립의 일괄 이동·트리밍·삭제·구간 조회를 검증했다. [상세](ROADMAP_STATUS.md#p9-02) | Media Editor shell + timeline/data model | [독립 Media Editor](MEDIA_EDITOR.md) | library/effects/inspector/audio-state·대량 timeline 조작 |
| P9-03 | 완료 | Media Foundation H.264와 고정 SDK의 D3D12 텍스처를 연결했다. WARP·GTX에서 역순 프레임 회수, 리사이즈·분리·재도킹과 종료를 검증했다. [상세](ROADMAP_STATUS.md#p9-03) | Media 실제 GPU/video 연결 | [실제 비디오 Preview](MEDIA_EDITOR.md#p9-03-실제-비디오-preview) | placeholder와 실제 video/texture 경로 구분, ownership/동기화 |
| P9-04 | 완료 | 5개 Dock 패널에 씬·선택·속성·자산·콘솔을 연결했다. 계층 8,194개 엔티티, Win32 선택·편집·거부·분리 및 저장 복원을 검증했다. [상세](ROADMAP_STATUS.md#p9-04) | Game Editor shell + scene/asset/property | [독립 Game Editor](GAME_EDITOR.md) | hierarchy/asset/console/inspector의 동시 모델 갱신 |
| P9-05 | 완료 | 1만 노드·19,800개 연결, 1,024개 가시 구간과 포인터 중심 줌을 검증했다. D32 깊이 검사·3D 피킹·카메라·입력 분배 및 표면 퇴역을 WARP·GTX에서 확인했다. [상세](ROADMAP_STATUS.md#p9-05) | node graph·3D viewport integration | [Graph·3D Viewport](GAME_EDITOR.md#p9-05-node-graph와-3d-viewport) | selection/zoom/pan·대규모 graph·외부 렌더링 입력 분배 |
| P9-06 | 진행중 | Viewport 12개/64MiB 재사용과 GTX validation-on 고정 표면 300+20초는 양쪽 통과. native resize 독립 진단 +161.99MiB 및 두 앱 full-churn 메모리 실패로 물리 GPU 원래 수용 미완료. [추가 보고서](EDITOR_VIEWPORT_REUSE.md) [상세](EDITOR_INTEGRATION.md) | 통합 회귀·장시간·실사용 과제 | [계측 실행기와 기준](EDITOR_INTEGRATION.md) | 입력/상태/UI/GPU 수명·idle·memory trend·회귀 재현 |

**G9 통과 기준**: 실제 앱 규모 workload에서 public API의 충분성과 성능을 검증한다.
Sandbox 또는 Media Platform의 기존 프로젝트를 수정·통합하지 않고 별도 데모로 만든다.
실제 미디어 decode·3D renderer를 쓰지 않는 구간은 placeholder/mock으로 표시한다.

## 15. Phase 10 — 최적화·배포·안정화

**선행**: 앞 단계의 기능/정확성 gate. 패키징·CI smoke는 초기부터 점진 도입. **현재**: 제품 release 미착수.

| 작업 ID | 현재 상태 | 완료/미완료 사유·다음 행동 | 구현 순서 | 산출물 | 검증·완료 조건 |
|---|---|---|---|---|---|
| P10-01 | 진행중 | Windows Settings/Media/Game correctness 6/6·18라운드·4,080 Present, CPU/GPU/메모리 기준선 확보. 다른 플랫폼·전체 출시 gate는 별도다. [상세](PRODUCT_BASELINE.md) | 실제 병목과 회귀 workload 선정 | CPU/GPU/memory baseline | 화면 correctness 통과 후 frame P50/P95/P99·분산·환경 기록 |
| P10-02 | 완료 | **최적화 평가 완료(Windows 범위).** 6개 후보·본 68쌍·28,480 Present·1,869,787,840픽셀; Settings 합성/Upload/geometry, Game Upload opt-in 채택. Command/batching/layout 및 Game geometry 미채택; Media strict gate 실패 및 채택 보류 보존. Release 120/120·설치 6/6·ASan 16/16. 플랫폼/제품 release gate 별도. [완료](P10_02_COMPLETION.md) | batching/upload/layout/cache/list 최적화 | 전/후 비교 및 결정 기록 | 같은 workload와 이미지, 메모리/복잡도 비용, 개선 없는 후보도 보존 |
| P10-03 | 미진행 | 제품 플랫폼별 CI·실제 GPU/IME/a11y 장비 검증표가 없다. 단일 Windows headless 통과로 대신하지 않는다. [상세](ROADMAP_STATUS.md#not-started) | Windows/Linux/macOS CI와 실제 장비 matrix | 플랫폼 지원표 | build/headless/runtime/GPU/IME/a11y 수준을 따로 표시 |
| P10-04 | 미진행 | Research install은 있지만 제품 Core/선택 Adapter 패키지가 없다. 깨끗한 외부 소비자 검증이 필요하다. [상세](ROADMAP_STATUS.md#not-started) | CMake install/find_package·외부 소비자 | 설치 패키지·consumer 예제 | SDK 없는 Core 소비, 선택 Adapter, 깨끗한 외부 프로젝트 빌드 |
| P10-05 | 미진행 | SDK pin/보호 정책은 있으나 안정 제품 API/ABI·version/deprecation·release notice는 미확정이다. [상세](ROADMAP_STATUS.md#not-started) | dependency/ABI/API/version/license 정책 | 배포·호환성·notice 문서 | SDK pin 업데이트와 재빌드, semantic version·deprecation 정책 |
| P10-06 | 미진행 | 제품 지원 범위/안정 API가 없어 release docs/examples/migration·배포 패키지는 미완이다. [상세](ROADMAP_STATUS.md#not-started) | docs/examples/migration·release packaging | API 문서·release candidate | 실제 실행 가능한 시작 예제, 지원/미지원·known issues 공개 |
| P10-07 | 미진행 | 제품 release candidate가 없어 장시간/실패 복구·필수 결함·최종 release gate 검토를 수행하지 않았다. [상세](ROADMAP_STATUS.md#not-started) | 장시간·자원·실패 복구 회귀와 release 검토 | release evidence checklist | 남은 필수 결함과 품질 gate 판정, 재현 명령·raw 결과 보존 |

**G10 통과 기준**: 독립 설치와 외부 사용, 재현 가능한 성능 자료, 플랫폼별 검증 상태,
라이선스/notice, API/ABI 정책, 남은 문제와 release 범위가 일치해야 한다.
Qt/Slint보다 빠르다는 일반적 주장은 동등한 검증 자료가 있을 때에만 해당 workload 범위로 제한한다.

## 16. CI와 SDK 업데이트 계획

| 검사 | 실행 시점 | 기준 | 실패 처리 |
|---|---|---|---|
| Headless Core/fixtures | PR/push | SDK 불필요 | 필수 실패 |
| Stable Integration | Adapter 변경·PR/push | lock의 검증 SDK commit | 필수 실패 |
| GPU Rendering | 지원 GPU runner 또는 기록된 로컬 실행 | stable SDK + 실제 backend | 실패와 장비 불가를 구분, 수동 증거 가능 범위 명시 |
| Latest Compatibility | 수동/정기 실행 workflow | 그 run 시작 때 해석한 최신 SDK SHA | 별도 경고/issue, stable pin 자동 변경 금지 |
| Consumer/Install | API/build 변경·release | 깨끗한 설치 패키지 | 필수 실패 |
| Snapshot/Regression | component/style/render 변경 | 고정 fixture/fonts/scaling | 의도적 변경은 before/after 근거와 함께 승인 |

SDK 업데이트 순서: 새 SHA 확보 → 별도 snapshot → public API diff → Adapter 조정 → Core/Adapter/
GPU/consumer 재빌드 → 이미지·수명·성능 회귀 → 호환성 문서 → lock 업데이트.
ABI 비호환 상태에서 오래된 바이너리와 새 SDK를 섞지 않는다.
여기 표는 구축 목표이며 모든 workflow가 이미 존재한다는 뜻이 아니다.

## 17. 측정·완료 증거·우선 실행 목록

각 작업 기록에는 ID, 상태, 선행 작업, 구현 commit, 실행 날짜, 환경, 실제 명령, raw 결과,
합격/실패/미실행 사유, 알려진 한계와 재검토 조건을 남긴다.
결측 지표는 `null`로 둔다. CPU mock sample을 GPU time으로, process wall time을 TTFI로 대체하지 않는다.
원시 결과를 덮어쓰기보다 새로운 run ID를 추가한다.

### 다음 실행 순서

1. **P1-02/05 Settings 완료**: 프레임워크 입력 검사 76개·캡처 8장·색상 16개 지점 통과. [결과·한계](research/09-COMPETITOR-IMPLEMENTATIONS.md).
2. **P1-03 Dashboard 완료**: 공통 실험 variant의 76개 검사, bounded list·반응형·오류 복구 통과. [근거](research/DASHBOARD_REPORT.md).
3. **P1-04/05 Editor 공통 기준선 완료**: tree→Inspector 편집·Ctrl+S·실제 내부 drag/drop 76개 검사. [근거](research/EDITOR_REPORT.md).
4. **P1-06 M1 변경 완료**: 네 대상 변경 검사 76개·캡처 24장·prospective 경과/실패 기록. [결과·한계](research/M1_REPORT.md).
5. **D1 검출과 P1-09 코드·진단 비교 완료.** stale Latency binding의 검출·복구를 네 대상에서 확인했고, 후속 P1-09에서 작성 범위와 두 정적 진단을 비교했다. P1-08에서 16회 반복 변경과 원인을 가린 자동 진단을 검증했다. [P1-08 반복 결과](research/REPEATED_CHANGE_REPORT.md) [D1 검출](research/DEBUG_BINDING_REPORT.md) · [P1-09 비교](research/COMPLEXITY_DIAGNOSTICS_REPORT.md).
6. **P1-11/14 R1 제한 범위 완료**: 시작→값 갱신 관찰의 40개 표본과 분리된 pilot을 보존했다. [범위·통계](research/RUNTIME_STARTUP_REPORT.md).
7. **P1-12/14 R2 LIST 제한 범위 완료**: 두 크기×네 대상×세 process에서 36,000개 측정값과 48장 캡처. [근거·한계](research/RUNTIME_LIST_REPORT.md). 화면 밖 ANIM 24개 프로세스·17,280프레임을 검증했다. [연속 계측](research/RUNTIME_ANIMATION_REPORT.md).
8. **P1-12~14 R3 계측 구현·본 재측정 보류**: pilot 통과·실패 본 실행·중간 종료 방어를 보존했다. PC를 비울 수 있는 구간에 새 ID로 재측정한다. [상태·한계](research/RUNTIME_IDLE_REPORT.md).
9. **P1-11/13/14 R4 후속 표시·입력 확인** — 숨긴 창 입력 검사, 미리보기 실행 기록, RmlUi 뷰포트 geometry 검사와 원본 픽셀·DOM 관찰 일치를 검증하고 세 회차의 반복 결과를 보존했다. 보관 자료의 오프라인 검증·552개 지표 전후 대조 도구도 추가했다. 실제 화면에서 단계 전환을 확인하고 프레임워크별 표시 경계를 고정해 별도 pilot을 진행한다. [예비 측정과 미리보기](research/RUNTIME_COMPONENTS_REPORT.md).
10. **P2 연구 비교와 어댑터 검증.** P2-12 중첩6경로/456Frame·순수 layout/전체·캐시 대안·C2 12snapshot/60build/864Frame·9compile/3startup 거부/복구와 종합 비교를 완료했다. 해당 실행의 CTest124개/Python430개와 감사10개의2,418hash 항목을 검증했다. P2-06 컴포넌트 수명, P2-07 상태 모델, P2-08 Flex·글꼴·증분 레이아웃, P2-09 렌더링 구조, P2-10 플랫폼 입력·접근성, P2-11 GraphicsSDK 렌더러 어댑터의 연구를 마쳤다. P1-09 코드·진단 비교와 P1-08 반복 변경·진단 계측을 완료했다. P1-10은 독립 참여자 등록을 기다린다. P1-11은 화면 밖 반복 계측을 검증하고 실제 창 표시 실행을 기다린다. [종합 결과](research/P2_12_COMPARISON_REPORT.md) · [P1-10 상태](ROADMAP_STATUS.md#p1-10) · [P1-11 현재 작업](ROADMAP_STATUS.md#p1-11).
11. **Phase 4 착수 승인 완료**. 근거 있는 설계를 제품용 Core로 승격하고 G3의 기술 조건을 개별 검증한다.

P0-03/04/08/09 보강 및 G0 검토는 [Phase 0 보고서](research/PHASE0_REPORT.md) 범위에서 완료했다.

### 단계 보고 형식

`완료 작업 → 구현/분석 산출물 → 검증한 사실 → 비교 결과 → 미검증 → 새 위험 → 다음 단계 영향 → 보류 결정`.
설계 선호와 실제 결과가 다르면 차이를 명시한다. 필수 근거가 부족한 영역을 완료로 바꾸지 않는다.

### 일정 산정 방식

Phase 1의 통제 trial과 Phase 2의 최소 두 후보를 마친 뒤 작업별 추정 공수를 산정한다.
그 전에는 임의의 주차별 완성 일정을 약속하지 않는다. 각 milestone은 위 gate와 실제 증거로 관리한다.
SDK Metal/플랫폼 bridge/실제 접근성 시험 장비처럼 외부 의존이 있는 항목은 별도 위험 경로로 관리한다.

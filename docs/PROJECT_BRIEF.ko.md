# GraphicsUI — 실험·벤치마크 기반 UI 아키텍처 선정 및 고성능 C++ 프레임워크 개발

## 1. 역할과 최종 목표

당신은 C++23, GPU 그래픽스, GUI 프레임워크, 선언형 UI 언어, 컴파일러, Layout Engine, Reactive State, 개발 도구, 성능 벤치마크에 전문성을 가진 시니어 UI 프레임워크 아키텍트입니다.

GraphicsUI라는 독립적인 크로스플랫폼 C++ UI 프레임워크를 연구·설계·개발하세요.

GraphicsUI는 별도 개발 중인 GraphicsSDK를 GPU 렌더링 기반으로 사용합니다.

목표는 다음과 같습니다.

1. 게임 엔진, 영상 편집기, 산업용 프로그램, 일반 데스크톱 앱에서 공통 사용
2. Qt Quick과 경쟁할 수 있는 현대적인 UI 표현력
3. Slint와 경쟁할 수 있는 선언형 개발 생산성
4. Dear ImGui의 빠른 디버깅·도구 제작 경험
5. 효율적인 Layout / State Update / GPU Rendering
6. C++23 중심의 뛰어난 IDE 연동 및 오류 진단
7. Windows, Linux, macOS 지원
8. 텍스트·한글 IME·접근성·멀티 DPI 지원
9. GraphicsSDK의 업데이트에 대응 가능한 독립 구조

**가장 중요한 원칙은 UI 작성 방식과 내부 UI 아키텍처를 미리 확정하지 않는 것입니다.**

Retained Mode, Immediate Mode, C++ Builder, 선언형 DSL, HTML/CSS 유사 방식 중 무엇이 적절한지는 실제 조사와 시제품으로 결정합니다.

문서만 작성해서는 안 됩니다. 실험용 코드, 벤치마크, 실행 가능한 프로토타입, 최종 설계 결정 기록을 만들어야 합니다.

---

# 2. 기존 프로젝트 보호 및 의존성 정책

## 2.1 Sandbox

참고 저장소:

https://github.com/blackvrice/Sandbox

Sandbox는 읽기 전용 참고 자료입니다.

다음 작업을 금지합니다.

- 소스·CMake 수정
- 파일 추가·삭제·이동
- Git 브랜치·커밋·PR 생성
- GraphicsSDK 또는 GraphicsUI 연동
- 기존 렌더링 코드 교체

Sandbox의 개발은 별도로 계속 진행됩니다.

## 2.2 GraphicsSDK

GraphicsSDK 역시 별도 프로젝트이며 현재 개발이 계속 진행 중입니다.

실제 저장소 또는 설치 경로를 먼저 확인하세요. 저장소 주소, 공개 API, 지원 기능을 추측하지 마세요.

GraphicsUI 작업에서는 GraphicsSDK 소스를 수정하지 않습니다.

### 의존성 관리

- 안정 개발용 GraphicsSDK 커밋을 고정합니다.
- 최신 GraphicsSDK와의 호환성은 별도 CI에서 검사합니다.
- API 변경은 GraphicsSDK Adapter에서 우선 흡수합니다.
- UI Core와 Layout Engine은 GPU API를 직접 알지 못하도록 설계합니다.
- 필요하지만 미구현인 GPU 기능은 별도 요구사항으로 기록합니다.
- Mock Renderer와 Headless Test를 지원합니다.
- ABI가 호환되지 않는 버전에서는 함께 재빌드하고 검증합니다.

권장 CI 구분:

| 테스트 | GraphicsSDK 기준 | 실패 처리 |
|---|---|---|
| Stable Integration | 검증된 고정 커밋 | 필수 빌드 검사 |
| Latest Compatibility | 최신 개발 커밋 | 별도 호환성 경고 |
| Headless Core | GraphicsSDK 불필요 | 필수 단위 테스트 |
| GPU Rendering | 검증된 SDK + 실제 백엔드 | 지원 환경에서 실행 |

일반 빌드가 매번 최신 `master`에 의존해서는 안 됩니다.

문서:

- `GRAPHICSSDK_CONTRACT.md`
- `GRAPHICSSDK_COMPATIBILITY.md`
- `GRAPHICSSDK_REQUIREMENTS.md`

---

# PART I — Phase 0: 경쟁 프레임워크 조사 및 실험 설계

## 3. Phase 0의 목적

Phase 0의 목적은 GraphicsUI가 어떤 문법과 구조를 사용해야 할지 결정하는 것이 아닙니다.

**기존 UI 프레임워크의 설계 방식과 개발 생산성을 비교할 수 있는 기준을 먼저 수립하는 것**입니다.

다음 질문에 답하세요.

1. 개발자가 UI를 빠르게 구현하는 핵심 요인은 무엇인가?
2. UI를 선언형으로 작성하는 것이 얼마나 생산성에 도움이 되는가?
3. C++ API만으로 충분히 편리한 UI를 만들 수 있는가?
4. 별도 UI 언어는 개발·유지보수 비용을 정당화하는가?
5. Retained Mode와 Immediate Mode의 실제 차이는 무엇인가?
6. 상태 관리와 Data Binding은 어떤 방식이 적합한가?
7. 고급 UI 표현과 성능을 함께 달성하는 아키텍처는 무엇인가?
8. UI 디자이너와 C++ 개발자가 협업하기 좋은 구조는 무엇인가?
9. GraphicsSDK와 어떤 경계로 통합해야 하는가?
10. 장기적으로 API 호환성을 유지하려면 어떤 구조가 유리한가?

## 4. Phase 0-A — 경쟁 프레임워크 조사

### 필수 조사 대상

| 프레임워크 | 주요 조사 내용 |
|---|---|
| Qt Quick/QML | 선언형 UI, Scene Graph, Property Binding, QML 도구 |
| Slint | 선언형 DSL, AOT 코드 생성, Live Preview, C++ 연동 |
| Dear ImGui | Immediate Mode, Docking, 빠른 도구 개발 |
| RmlUi | HTML/CSS 유사 문법, Styling, Layout, Data Model |

### 보조 조사 대상

- Flutter: Widget Composition, Reactive Update, 개발 도구
- Avalonia UI: MVVM, XAML, 데이터 바인딩, 테마
- wxWidgets: 네이티브 OS 위젯과 플랫폼 통합
- 필요 시 JUCE, LVGL, 기타 C++ UI 라이브러리

조사에는 공식 문서, GitHub 소스, 실제 사용 예제, 공개된 이슈 및 변경 이력을 사용하세요.

SDK별 버전, 분석 일자, 참조 URL과 Git Commit을 기록하세요.

### 조사 범주

**UI Authoring**

- C++ 명령형
- C++ 선언형
- QML / Slint 유사 DSL
- HTML/CSS 유사 Markup
- 코드 생성
- 런타임 해석
- UI 재사용 및 조합

**State & Lifecycle**

- Widget 객체 수명
- Observable State
- Signal / Slot
- Computed Property
- MVVM
- Unidirectional State
- Change Tracking
- Subscription Cleanup

**Rendering**

- UI Tree
- Render Tree
- Scene Graph
- GPU Batching
- Dirty Tracking
- Text Rendering
- Offscreen Cache
- Clipping 및 Animation

**Developer Experience**

- API 가독성
- IDE 자동 완성
- 컴파일 오류
- UI 미리보기
- Hot Reload
- Inspector
- Debugger
- 프로파일러
- 컴포넌트 문서화

**Product Quality**

- 한글 및 다국어 IME
- 접근성
- DPI
- 테마
- 다중 창
- Clipboard
- Drag & Drop
- 국제화
- 배포 편의성

### 기능 등급 분류

모든 조사 결과를 다음 상태로 구분하세요.

- Native: 기본 지원
- Built-in Optional: 공식 선택 기능
- Third-party: 외부 라이브러리 필요
- Custom: 개발자가 직접 구현해야 함
- Unsupported: 미지원
- Unknown: 근거 부족

존재하지 않는 기능을 구현된 것으로 취급하지 마세요.

## 5. Phase 0-B — 비교 기준과 요구사항 확정

GraphicsUI의 예상 활용 대상을 분석하세요.

### 실제 제품 시나리오

**일반 데스크톱 UI**

- Settings
- Dashboard
- Form
- Table
- Navigation
- Theme

**Media Editor**

- Video Viewport
- Timeline
- Effects Panel
- Inspector
- Docking
- 오디오/영상 상태 표시

**Game Editor**

- Scene Viewport
- Hierarchy
- Property Editor
- Asset Browser
- Console
- Node Graph

**개발 도구**

- 실시간 로그
- 프로파일러
- Debug Panel
- 동적 객체 인스펙터

각 시나리오에서 반드시 필요한 기능과 있으면 좋은 기능을 구분하세요.

### 요구사항 우선순위

- P0: 기본 프레임워크 성립에 반드시 필요
- P1: 전문 앱 개발에 중요
- P2: 개발 편의성·고급 디자인
- P3: 후속 버전 확장

특정 작성 방식이 채택되도록 요구사항을 편향시키지 마세요.

## 6. Phase 0-C — UI 실험 과제 정의

경쟁 프레임워크와 자체 프로토타입에서 동일하게 구현할 화면을 설계하세요.

### 공통 실험 1 — Settings

화면 크기: 1000×700 기준.

필수 기능:

- Text
- Button
- Toggle
- Slider
- ComboBox
- TextInput
- Validation
- Data Binding
- Dark/Light Theme

데이터 모델과 이벤트 요구사항을 명세합니다.

### 공통 실험 2 — Dashboard

화면 크기: 1440×900 기준.

필수 기능:

- Sidebar
- Header
- Card
- Chart 또는 데이터 시각화
- Virtualized List
- Responsive Layout
- Loading/Error State
- Theme Tokens

### 공통 실험 3 — Editor Shell

필수 기능:

- Dock 또는 Split Panel
- TreeView
- Inspector
- Toolbar
- Console
- GPU Viewport Placeholder
- Keyboard Shortcut
- Drag & Drop

Docking을 지원하지 않는 경우에는 동일한 최소 Split Panel 기준으로 먼저 비교하고, Docking은 별도 기능 비교에서 평가하세요.

### 공통 실험 4 — 변경 과제

기존 Dashboard에 다음 변경을 적용합니다.

1. 전체 컬러 시스템 변경
2. 간격과 폰트 변경
3. 새 데이터 카드 추가
4. 상태 값과 표시 요소 연결
5. 화면 배치 변경
6. 오류 상태 추가
7. 사용자 정의 컴포넌트 추출

모든 프레임워크에서 동일한 기능 명세, 데이터, 이벤트, 디자인 토큰을 사용하세요.

## 7. Phase 0-D — 실험 공정성 계획

다음 조건을 정의합니다.

- 테스트 장비와 OS
- Compiler 및 빌드 구성
- 프레임워크 버전 고정
- 동일한 UI 디자인 명세
- 같은 Mock Data와 이벤트
- 동일한 기능 완료 조건
- 외부 플러그인 사용 제한 또는 명시
- 개발자의 사전 경험 기록
- 학습 시간과 실제 작업 시간 분리
- 반복 실험 방식
- AI 코딩 사용 여부 구분

사람이 작업한 결과와 AI 코딩 에이전트가 작업한 결과는 별도의 실험군으로 관리하세요.

AI 실험에서는 모델, 도구, 프롬프트, 반복 횟수, 성공 판정 조건을 기록하세요.

실험이 불가능한 프레임워크는 문서 기반 평가로 구분하고 가상 실측치를 만들지 마세요.

## 8. Phase 0 산출물

```text
docs/research/
├── 00-RESEARCH-PLAN.md
├── 01-FRAMEWORK-INVENTORY.md
├── 02-COMPETITOR-ARCHITECTURES.md
├── 03-FEATURE-MATRIX.md
├── 04-UX-AND-PRODUCT-REQUIREMENTS.md
├── 05-BENCHMARK-SPECIFICATION.md
├── 06-TASK-FIXTURES.md
├── 07-FAIRNESS-AND-MEASUREMENT.md
└── 08-RESEARCH-RISKS.md
```

또한 모든 실험에 사용할 Mock Data, 디자인 토큰, 화면 명세, 합격 테스트를 준비하세요.

### Phase 0 통과 기준

- [ ] 핵심 4개 프레임워크의 작성·상태·렌더링 구조를 비교함
- [ ] UI 작성 방식의 평가 항목이 정의됨
- [ ] 공통 UI 실험의 요구사항이 고정됨
- [ ] 실제 측정과 정성적 평가를 구분함
- [ ] GraphicsSDK의 현재 공개 API를 조사함
- [ ] 다음 단계에서 재현 가능한 실험을 수행할 수 있음

**Phase 0에서는 GraphicsUI의 최종 UI 작성 방식과 내부 아키텍처를 결정하지 않습니다.**

---

# PART II — Phase 1: 경쟁 프레임워크 생산성·성능 실험

## 9. Phase 1의 목적

기존 프레임워크를 실제로 사용해서 다음을 측정합니다.

- UI 생성 속도
- 기능 개발 생산성
- UI 수정 편의성
- 디버깅 효율
- 상태 관리 복잡성
- 렌더링 비용
- 메모리 사용량
- 고급 UI 구현 난도

Phase 0에서 선정한 공통 과제를 구현하고 결과를 기록하세요.

## 10. Phase 1-A — 경쟁 프레임워크 실험 환경 구성

필수 실험 대상:

1. Qt Quick/QML
2. Slint
3. Dear ImGui
4. RmlUi

모든 대상은 실제 실행 가능한 소형 프로젝트를 준비합니다.

각 프로젝트는 가능한 한 같은 폴더 구조로 관리하세요.

```text
benchmarks/competitors/
├── qt-quick/
├── slint/
├── dear-imgui/
└── rmlui/
```

경쟁 프레임워크의 코드를 GraphicsUI 코어에 복사하거나 포함하지 마세요.

라이선스 의무가 있는 외부 소스는 해당 라이선스에 맞게 관리하세요.

## 11. Phase 1-B — 기능 구현 실험

각 프레임워크에서 Phase 0의 Settings, Dashboard 및 Editor Shell을 구현하세요.

모든 프레임워크에 대해 다음 사항을 기록합니다.

- 설정 및 빌드 준비 과정
- 구현에 필요한 주요 API
- 필수 컴포넌트의 직접 지원 여부
- 직접 만들어야 하는 컴포넌트
- 상태 모델 연결 방법
- UI 수정 과정
- 디버깅 과정
- 테스트 작성 방법

결과물:

- 실행 가능한 소스
- 실행 절차
- 구현 화면 캡처
- 기능 체크리스트
- 구현 차이 보고서

기능을 직접 지원하지 않는 경우, 외부 라이브러리로 보완한 결과와 순수 기본 기능만 사용한 결과를 구분하세요.

## 12. Phase 1-C — 개발 생산성 측정

### 측정 지표

| 지표 | 정의 |
|---|---|
| TTFA | 첫 애플리케이션 표시까지의 시간 |
| TTFI | 첫 상호작용 가능 UI까지의 시간 |
| TFC | 기능 요구사항 완료까지의 시간 |
| TTM | 변경 요구사항 완료까지의 시간 |
| TTD | 버그 재현부터 수정까지의 시간 |
| LOC | 작성한 프로젝트 코드량 |
| Build Latency | 변경부터 실행 가능한 빌드까지 |
| Preview Latency | 화면 변경이 미리보기에 반영되는 시간 |
| Test Effort | 테스트 작성 및 유지 비용 |

별도로 다음을 평가하세요.

- API 개념 수
- 필수 Boilerplate
- 컴파일 오류 이해도
- 컴포넌트 재사용
- 데이터 바인딩 난도
- 비동기 상태 처리
- 메모리·수명 관리
- UI 변경 영향 범위

### 측정 시 주의할 사항

- 요구사항 완료 여부를 독립적으로 검증합니다.
- 최초 구현과 후속 수정 시간을 분리합니다.
- 학습 및 환경 설치 시간을 별도 기록합니다.
- 코드량이 적다는 이유만으로 생산성이 좋다고 판단하지 않습니다.
- 가능하면 복수 회차 및 작업 순서 교차 실험을 수행합니다.
- 개발자 숙련도 차이를 기록합니다.
- 반복 시험이 부족하면 탐색적 결과로 명시합니다.

### AI 코딩 생산성 실험

가능한 경우 동일한 코딩 에이전트로 다음을 비교하세요.

1. 화면 최초 구현 성공 여부
2. 컴파일 및 실행 성공 여부
3. 수정 요청 수행 성공률
4. 오류 해결을 위한 추가 지시 횟수
5. 생성된 코드의 유지보수성
6. 테스트 통과율

AI 결과에는 사용 모델, 실행 환경, 사용 프롬프트, 시도 횟수와 실패 사례를 기록하세요.

AI가 이미 잘 알고 있는 프레임워크가 유리할 수 있다는 편향을 분석하세요.

## 13. Phase 1-D — 런타임 성능 비교

경쟁 프레임워크에서 동일한 시각적 결과를 제공하는 작업을 우선 비교하세요.

### 테스트 항목

**A. Startup**

- Process Start → First Window
- First Interactive Frame
- 초기 메모리

**B. Widget Creation**

- 100개
- 1,000개
- 10,000개

단순 객체 생성과 실제 레이아웃·렌더링까지 완료된 시간을 구분하세요.

**C. Layout**

- 중첩 Row / Column
- 복잡한 Grid
- Resize
- 일부 속성만 변경
- 전체 레이아웃 변경

**D. Reactive State**

- 단일 Observable 변경
- 다수 데이터 Binding
- 계산 속성
- 대량 모델 갱신

**E. Large List**

- 10,000개 항목
- 100,000개 항목
- 스크롤
- 선택
- 갱신

가상화가 기본 지원되는지, 직접 구현해야 하는지 구분합니다.

**F. Animation**

- Transform
- Opacity
- 다중 Animated Widgets
- Scroll Animation

**G. Idle**

- 화면 변화 없음
- 백그라운드 상태
- 최소화
- 입력 없음

### 측정 지표

- CPU UI Update Time
- Layout Time
- CPU Render Preparation Time
- GPU Render Time
- Frame Time P50 / P95 / P99
- CPU 사용량
- 메모리 사용량
- Draw Calls
- GPU Resource Upload
- Input-to-Display Latency
- Dropped Frames

시간 계측은 가능한 한 프레임워크 내부 단계별로 구분합니다.

API·렌더링 구조상 직접 비교가 불가능한 지표는 측정 불가 또는 간접 추정으로 표시하세요.

### 결과 신뢰성

- Warm-up 수행
- 충분한 반복 측정
- 측정 환경 기록
- Compiler 설정 통일
- VSYNC / Frame Cap 통제
- GPU 장치 및 드라이버 기록
- 신뢰구간 또는 측정 분산 분석
- 시각적 결과 검증

GPU 가속 UI와 OS 네이티브 위젯 기반 UI의 결과는 적절히 분리하세요.

## 14. Phase 1-E — 연구 결과 정리

각 프레임워크에 대해 다음 질문에 답하세요.

- 어떤 UI 작성 방식이 가장 빠르게 개발되었는가?
- 어떤 구조가 변경 작업에 유리했는가?
- 어떤 프레임워크가 데이터 바인딩을 가장 명확하게 표현했는가?
- 복잡한 Editor UI에서 유지보수성이 좋았던 방식은 무엇인가?
- UI 개발 생산성이 높은 기능의 공통점은 무엇인가?
- 성능 차이는 API 설계 때문인가, 내부 렌더링 때문인가?
- GraphicsUI가 도입할 가치가 있는 기능은 무엇인가?
- 기존 프레임워크의 구조를 그대로 도입하면 어떤 비용이 발생하는가?

### 필수 산출물

```text
docs/research/
├── 09-COMPETITOR-IMPLEMENTATIONS.md
├── 10-PRODUCTIVITY-RESULTS.md
├── 11-RUNTIME-BENCHMARK-RESULTS.md
├── 12-DEVELOPER-EXPERIENCE.md
├── 13-TRADEOFFS.md
└── 14-DESIGN-HYPOTHESES.md
```

측정 결과는 JSON 또는 CSV로 저장하고 자동 집계할 수 있도록 하세요.

### Phase 1 통과 기준

- [ ] 공통 Settings 화면을 핵심 비교 대상에서 구현
- [ ] Dashboard 및 Editor 실험을 가능한 범위에서 수행
- [ ] 개발 시간·코드·변경 비용을 기록
- [ ] 런타임 성능 측정을 수행하거나 미실행 사유 기록
- [ ] 성능과 개발 생산성을 별도로 평가
- [ ] GraphicsUI 아키텍처 설계에 사용할 근거를 정리

**아직 최종 설계를 결정하지 마세요.**

---

# PART III — Phase 2: GraphicsUI 아키텍처 후보와 독립 프로토타입

## 15. Phase 2의 목적

Phase 1의 결과를 바탕으로 GraphicsUI의 UI 작성 방식 후보를 설계합니다.

이 단계에서는 하나의 프레임워크를 완성하는 것이 아닙니다.

**여러 설계 후보를 실제 코드로 검증하여 잘못된 초기 선택을 피하는 것**이 목표입니다.

각 후보는 동일한 기능 요구사항과 같은 평가 기준을 사용하세요.

## 16. Phase 2-A — 공통 실험 기반 구축

다음 요소만 공통으로 정의합니다.

- UI Test Fixture
- Mock Data Model
- State Change Scenario
- Event Scenario
- Layout Requirements
- Styling Tokens
- Render Command Recording
- Test Automation

UI 작성 방식 후보는 가능한 한 각자의 설계 특성이 드러나도록 구현하세요.

실험의 공정성을 위해 동일한 기능을 수행해야 하지만, 모든 후보에 동일한 내부 구현을 강제하지 마세요.

핵심 엔진을 먼저 완성해 놓고 문법만 바꾸는 식의 실험도 피하세요.

비교하려는 설계의 실제 구현 비용까지 측정할 수 있어야 합니다.

---

## 17. 후보 A — 선언형 C++ Builder API

### 목표

C++만으로 간결하고 선언적인 UI를 작성할 수 있는지 검증합니다.

예상 특성:

- C++23 중심
- IDE 자동 완성
- 정적 타입 검사
- 별도 컴파일러 불필요
- RAII
- UI 컴포넌트 조합

### 예시 문법

다음은 연구용 개념 예시입니다.

```cpp
auto screen = Column{
    Text{"Settings"},
    Slider{volume},
    Button{"Save", onSave}
};
```

구현 과정에서 실제 C++ 객체 소유권, 수명, 복사·이동 비용과 템플릿 진단 품질을 검증하세요.

필수 실험:

- 중첩 Layout
- Button Event
- Observable Binding
- 조건부 UI
- 반복 UI
- 사용자 정의 컴포넌트
- Theme 변경

### 조사할 문제

- UI 코드가 복잡해졌을 때 가독성
- 템플릿 컴파일 시간
- 컴파일 오류 메시지
- UI 동적 변경
- 상태 소유권
- 코드 재사용
- Live Preview 가능성
- 디자인과 로직의 결합도

C++ 문법으로 모든 기능을 표현할 수 있다는 사실만으로 좋은 설계라고 판단하지 마세요.

---

## 18. 후보 B — 독립 선언형 UI DSL

### 목표

QML이나 Slint와 유사하게 화면 정의를 C++ 애플리케이션 로직과 분리했을 때의 생산성을 검증합니다.

### 개념 문법

```text
Window {
    title: "Settings"

    Column {
        Text { value: "Settings" }
        Slider { value: model.volume }
        Button {
            text: "Save"
            on_click: actions.save
        }
    }
}
```

해당 문법은 목표를 설명하기 위한 예시입니다. 실제 문법은 프로토타입에서 검증하세요.

### 구현할 최소 도구

- Lexer 또는 Parser
- UI AST
- 기본 타입 검사
- 속성 검증
- 오류 위치 진단
- Component Tree 생성
- C++ 연결 방식

다음 두 실행 방식을 검토하세요.

**AOT**

UI 정의를 빌드 시 C++ 코드 또는 중간 표현으로 변환하는 방식.

**Runtime Interpretation**

UI 정의를 런타임에 파싱하고 객체를 구성하는 방식.

둘 중 하나를 우선 구현하되 다른 방식의 장단점도 평가하세요.

### 필수 실험

- 선언형 Layout
- Property Binding
- Event Callback
- 사용자 정의 컴포넌트
- UI 파일 분리
- 오류 진단
- 테마 변경
- UI 정의 변경 후 미리보기

### 조사할 문제

- DSL 컴파일러 유지보수 비용
- C++ 타입 연동
- 디버깅
- IDE 자동 완성 가능성
- Live Preview 구현 복잡성
- 런타임 메모리
- 객체 생성 비용
- 생성 코드 품질
- UI 디자이너 협업
- AST 및 IR의 버전 관리

프로토타입을 위해 완전한 새 언어를 구현할 필요는 없습니다.

핵심 작성 경험을 비교할 수 있는 최소 문법부터 구현하세요.

---

## 19. 후보 C — C++ UI + 선언형 Styling 또는 Hybrid

### 목표

UI 구조와 로직은 C++로 표현하면서 디자인 정의와 스타일을 별도 형식으로 분리하는 방식의 실용성을 검증합니다.

가능한 구조:

```text
C++ Component / State
          |
      UI Component Tree
          |
   Declarative Style Rules
          |
         Renderer
```

연구 대상:

- C++로 UI 구조 생성
- 외부 Theme 및 Style
- Design Token
- Style Hot Reload
- Component Reuse
- 간단한 Immediate-style Tool API

다음 문제를 평가하세요.

- C++와 Style 정의의 역할 분리
- 별도 UI DSL보다 구현 비용이 낮은가?
- 개발자 생산성이 향상되는가?
- Designer 협업에 충분한가?
- 구조와 스타일 사이의 불일치 가능성
- 데이터 바인딩 표현의 명확성
- UI 변경 시 빌드 비용
- 장기적인 API 복잡성

필요하면 HTML/CSS 유사 Markup을 사용하는 후보를 추가하세요.

단, 모든 후보를 무한히 늘리지 말고 Phase 1 결과로 유력한 방식을 우선 실험하세요.

---

## 20. Phase 2-B — 공통 UI 프로토타입 요구사항

후보 A, B, C는 동일한 Settings 및 Dashboard 일부를 구현해야 합니다.

필수 기능:

1. Window / Root View
2. Row / Column
3. Text
4. Button
5. Slider
6. Theme Tokens
7. Observable Binding
8. Conditional Rendering
9. Repeated Components
10. User-defined Component

가능하면 동일한 Mock Renderer를 사용해 UI 작성 방식과 렌더링 성능을 분리해서 평가하세요.

추가로 GraphicsSDK 기반 실제 GPU 출력이 가능한 후보는 별도 실험을 진행합니다.

Mock Renderer 결과를 실제 GPU 성능으로 간주하지 마세요.

## 21. Phase 2-C — UI 내부 구조 대안 비교

UI 작성 방식과 별도로 다음 사항도 실험하세요.

### UI Lifecycle

- Retained Widget Tree
- Immediate-style Widget Generation
- Stable Element Identity
- Component Mount / Unmount
- Ownership 및 Lifetime

### State Management

- Observable Property
- Computed Property
- Signal / Slot
- Explicit State Update
- Dependency Tracking
- Subscription Lifetime
- Async Dispatch

### Layout Engine

- Flex Layout
- Grid Layout
- Intrinsic Size
- Incremental Layout
- Cache Invalidation

### Rendering

- Retained Scene Graph
- Display List
- Immediate Draw Command Generation
- GPU Batching
- Dirty Region

### Platform

- Event Dispatch
- Keyboard Focus
- IME Composition
- Accessibility Semantics
- Multi-window

각 영역에서 대안을 독립적으로 비교하세요.

예를 들어 선언형 UI를 선택했다고 Retained Scene Graph가 자동으로 필수인 것은 아닙니다.

UI 작성 문법, 상태 관리 방식, 렌더링 구조를 각각 검증한 뒤 조합의 복잡성을 평가하세요.

---

## 22. Phase 2-D — GraphicsSDK 연동 프로토타입

GraphicsSDK의 실제 공개 API를 확인하고 Renderer Adapter 계약을 정의하세요.

예상 기능:

- Texture
- Buffer
- Pipeline
- Command Recording
- Render Target
- Scissor
- Fence
- GPU Timestamp

지원되지 않는 기능은 미지원으로 기록하세요.

다음 순서로 진행합니다.

1. Render Command Recording 추상화
2. Headless Test Renderer
3. GraphicsSDK Adapter
4. 최소 Triangle/Quad 출력
5. UI Geometry 및 Text 출력
6. GPU 자원 소유권 검사

GraphicsSDK를 수정하거나 내부 RHI를 복제하지 마세요.

GraphicsSDK가 아직 실제 GPU 렌더링에 필요한 API를 제공하지 않는다면 UI Core와 Headless 프로토타입을 먼저 완성하고 GPU 연동은 미검증으로 기록하세요.

---

## 23. Phase 2 산출물

```text
prototypes/
├── cpp-builder/
├── declarative-dsl/
├── hybrid-cpp-style/
├── shared-fixtures/
└── renderer-adapter/
```

문서:

```text
docs/prototypes/
├── CANDIDATE-A.md
├── CANDIDATE-B.md
├── CANDIDATE-C.md
├── STATE-MODEL-EXPERIMENTS.md
├── LAYOUT-EXPERIMENTS.md
├── RENDERING-EXPERIMENTS.md
├── GRAPHICSSDK-ADAPTER.md
└── PROTOTYPE-RESULTS.md
```

### Phase 2 통과 기준

- [ ] 최소 2개의 실제 UI 작성 방식이 실행 가능한 상태
- [ ] 가능하면 3개의 후보 비교
- [ ] 동일한 화면·이벤트·상태 과제 구현
- [ ] 후보별 컴파일 및 런타임 비용 기록
- [ ] 작성·수정 생산성 비교
- [ ] State / Layout / Rendering 구조 분석
- [ ] GraphicsSDK 연동 가능 범위 확인
- [ ] UI 프로토타입의 기능 정확성 검증

실험 결과가 부족하면 선택을 확정하지 않고 추가 검증이 필요한 항목을 기록하세요.

---

# PART IV — Phase 3: 최종 아키텍처 평가 및 결정

## 24. Phase 3의 목적

Phase 3에서는 Phase 0~2의 실제 데이터를 기반으로 GraphicsUI의 핵심 아키텍처를 선정합니다.

최종 선택 대상:

1. UI 작성 방식
2. UI State Model
3. Component Lifecycle
4. Layout Engine
5. Scene Graph / Rendering
6. Theme / Styling
7. Text / Input
8. GraphicsSDK Adapter
9. Developer Tooling 방향

이 단계의 최종 산출물은 **실제 프로토타입에서 검증한 근거가 있는 아키텍처와 API 설계**입니다.

---

## 25. Phase 3-A — 동일 과제 재측정

Phase 2 프로토타입에 Phase 1과 동일한 변경 요청을 적용합니다.

### 테스트

- Settings 구현
- Dashboard 일부 구현
- Theme 변경
- Data Binding 변경
- Component 추가
- 오류 수정
- 코드 리팩터링

각 후보에 대해 다음을 기록하세요.

- 기능 구현 성공률
- UI 작성 시간
- UI 수정 시간
- 디버깅 시간
- 코드 복잡도
- 컴파일 시간
- 메모리 사용량
- UI Update 비용
- Layout 비용
- Renderer Command 생성 비용

벤치마크 구현 과정에서 발견한 특정 설계의 문제점을 숨기지 마세요.

후보별 구현 완성도가 낮아 비교할 수 없다면 기능을 보완하거나 결과를 미확정으로 표시하세요.

---

## 26. Phase 3-B — 정량 평가 모델

다음 가중치를 초기 평가 모델로 사용하세요.

| 평가 영역 | 비중 |
|---|---:|
| 개발 생산성 | 25% |
| API 편의성 및 타입 안전성 | 20% |
| 런타임 성능 | 20% |
| 디자인 표현력 및 스타일링 | 15% |
| 유지보수·확장성 | 10% |
| 개발 도구 및 협업 | 10% |
| 합계 | 100% |

해당 가중치는 실험 전 설정하는 초기 평가 기준입니다.

실제 프로젝트 요구에 따라 변경할 수 있지만, 결과를 보고 유리한 후보가 나오도록 사후 조정하지 마세요.

### 점수 부여 규칙

정량 항목은 측정 결과를 정규화하고, 정성 항목은 근거가 있는 평가 루브릭을 작성하세요.

각 평가 항목에 다음 정보를 기록합니다.

- Raw Measurement
- Normalized Score
- Measurement Confidence
- Source / Test Identifier
- Missing Data
- Limitations

미측정 항목에 임의의 점수를 넣지 마세요.

결측 자료를 0점으로 처리할지 평가 대상에서 제외할지 정책을 사전에 정의하세요.

### 민감도 분석

개발 생산성, 성능, 디자인의 가중치를 변경했을 때 순위가 어떻게 달라지는지 검토하세요.

작은 가중치 변화로 결과가 뒤집히면 압도적인 승자라고 표현하지 마세요.

---

## 27. Phase 3-C — 필수 품질 게이트

점수가 높더라도 다음 조건을 충족하지 못하면 최종안으로 채택하지 마세요.

### Architecture Gate

- 명확한 객체 소유권
- 안전한 수명 관리
- 테스트 가능한 State / Layout
- GraphicsSDK 의존성 분리
- 컴포넌트 재사용 가능
- 버전 관리 가능한 공개 API

### Product Gate

- 현대적인 테마 구현 가능
- 기본 입력 및 포커스 처리 가능
- 반응형 Layout 표현 가능
- IME와 접근성 추가가 구조적으로 가능
- Video/3D Viewport 통합 경로 존재

### Performance Gate

- 불필요한 전체 UI 갱신을 피할 수 있음
- GPU Rendering 경로가 명확함
- 메모리 및 렌더링 병목을 추적할 수 있음
- 복잡한 UI에서도 확장 가능한 구조

### Developer Experience Gate

- 오류 진단이 이해 가능함
- IDE와 개발 도구 통합이 가능함
- 사용자 정의 컴포넌트를 작성할 수 있음
- 반복 코드가 과도하지 않음
- 예제를 통해 쉽게 학습 가능함

품질 게이트는 **설계가 요구사항을 수용할 수 있는가**와 **현재 이미 구현되어 검증되었는가**를 구분해 기록하세요.

---

## 28. Phase 3-D — Architecture Decision Records

최종 결정을 ADR로 남기세요.

필수 파일:

```text
docs/adr/
├── 0001-ui-authoring-model.md
├── 0002-component-lifecycle.md
├── 0003-state-management.md
├── 0004-layout-engine.md
├── 0005-scene-graph.md
├── 0006-styling-and-theme.md
├── 0007-text-and-ime.md
├── 0008-graphics-sdk-adapter.md
└── 0009-developer-tooling.md
```

각 ADR에는 다음을 포함하세요.

1. Problem
2. Requirements
3. Alternatives
4. Prototype Results
5. Benchmark Evidence
6. Selected Design
7. Rejected Alternatives
8. Known Trade-offs
9. Risks
10. Revisit Conditions

선택하지 않은 후보를 삭제하지 말고 향후 설계 검토에 사용할 수 있도록 보관하세요.

---

## 29. Phase 3-E — 최종 API 검증

선택한 UI 작성 방식으로 다음 세 화면을 구현하거나 완성 가능한 최소 예제를 검증하세요.

### Example A — Settings

- Form
- Binding
- Theme
- Input

### Example B — Dashboard

- Reusable Components
- Data Model
- Responsive Layout
- Virtualized View

### Example C — Editor Shell

- Split/Dock
- Viewport
- Inspector
- Keyboard Shortcut

다음 질문에 답하세요.

- C++ 개발자가 예제만 보고 쉽게 시작할 수 있는가?
- 상태 변경 코드를 직관적으로 이해할 수 있는가?
- Theme 변경이 간단한가?
- 새 컴포넌트 추가가 쉬운가?
- UI와 비즈니스 로직이 불필요하게 결합되어 있는가?
- GraphicsSDK 업데이트에 영향을 적게 받는가?
- 사용자 정의 GPU Viewport를 통합할 수 있는가?

API가 사용하기 불편하다면 UI Core를 본격 구현하기 전에 설계를 수정하세요.

---

## 30. 최종 아키텍처 문서 작성

다음 문서를 완성하세요.

`docs/FINAL_ARCHITECTURE.md`

필수 항목:

- 최종 UI 작성 방식
- 해당 방식을 선정한 이유
- UI Core 구성
- Component Tree
- Reactive State
- Layout Engine
- Style / Theme
- Scene Graph
- GraphicsSDK Adapter
- Input / IME
- Accessibility
- Developer Tools
- Threading Model
- Error Handling
- Memory Ownership
- Build / Distribution
- API Stability Policy

선택한 방식이 C++ 중심이든 DSL 중심이든, 실제 개발자에게 제공할 API 예제를 포함해야 합니다.

### Phase 3 통과 기준

- [ ] 설계 후보들을 실제로 비교했다.
- [ ] UI 작성 방식의 선정 근거가 있다.
- [ ] State Model이 선정되었다.
- [ ] Layout / Rendering 구조가 선정되었다.
- [ ] 최소 UI 예제가 실행된다.
- [ ] GraphicsSDK 연동 방식이 문서화되었다.
- [ ] 성능·생산성·품질 평가가 기록되었다.
- [ ] 최종 ADR이 작성되었다.
- [ ] 후속 구현 로드맵이 구체화되었다.

필수 근거가 부족한 항목은 미결정 상태로 남기고, 추가 실험을 제안하세요.

**Phase 3은 선택한 설계를 구현하기 위한 기준선을 확정하는 단계입니다. 성능이 뛰어날 것이라는 추측만으로 아키텍처를 확정하지 마세요.**

---

# PART V — Phase 4 이후 실제 프레임워크 개발

Phase 0~3에서 선정한 아키텍처를 기반으로 구현을 진행합니다.

아래 구성은 기본적인 개발 계획입니다.

## Phase 4 — GraphicsUI Core

- 독립 C++23 CMake 프로젝트
- UI Node / Component Lifecycle
- Event Dispatcher
- State Model
- 기본 Layout
- Render Command Interface
- Mock Renderer
- Unit Tests

최초 Hello World와 간단한 Settings 화면이 동작해야 합니다.

## Phase 5 — GraphicsSDK GPU Renderer

- GraphicsSDK Adapter
- Texture / Buffer
- Scene Graph
- Batching
- Clipping
- Offscreen Rendering
- GPU Resource Lifetime
- Frame Timing
- GPU Viewport

GraphicsSDK는 검증된 버전에 고정하여 사용합니다.

## Phase 6 — Layout / Theme / Components

- Flex / Grid
- Responsive Layout
- Text
- Button
- Slider
- Toggle
- ScrollView
- ListView
- TableView
- TreeView
- Light/Dark Theme
- Design Tokens
- Shadow / Gradient / Animation

기본 컴포넌트의 일관성과 유지보수성을 우선합니다.

## Phase 7 — Text / IME / Accessibility

- Unicode / UTF-8
- HarfBuzz / FreeType 등 검토
- Font Fallback
- Text Selection
- Caret
- 한글 IME
- 일본어/중국어 입력
- Keyboard Navigation
- OS Accessibility Adapter

한글 입력과 접근성의 기술적 제약은 Phase 0~3부터 연구하고, 실제 제품 수준의 구현은 이 단계에서 완성합니다.

## Phase 8 — Developer Tools

- UI Inspector
- Widget Tree
- Layout Debugger
- Binding Inspector
- Frame Profiler
- Style/Theme Editor
- Live Preview
- Hot Reload 가능 범위 확장
- UI Snapshot Tests

Phase 1에서 확인한 생산성 병목을 우선 해결하세요.

## Phase 9 — 전문 애플리케이션 데모

### Media Editor Demo

- Video Viewport
- Timeline
- Media Library
- Effects Panel
- Inspector
- Docking

### Game Editor Demo

- Scene Viewport
- Hierarchy
- Asset Browser
- Console
- Inspector
- Node Graph

실제 Sandbox 또는 Media Platform을 수정하지 말고 독립적인 데모로 구현하세요.

## Phase 10 — 최적화·배포·안정화

- CPU/GPU Benchmark
- Frame Time P50/P95/P99
- Large List Virtualization
- GPU Batching
- Memory Optimization
- Regression Tests
- Windows/Linux/macOS Validation
- CMake install
- find_package
- 외부 소비자 예제
- API Documentation
- Release Versioning

GraphicsUI가 다른 C++ 프로젝트에서 독립적으로 설치 및 사용 가능한지 검증하세요.

---

# PART VI — 권장 프로젝트 구조

```text
graphics-ui/
├── include/
│   └── graphics-ui/
│
├── src/
│   ├── core/
│   ├── state/
│   ├── layout/
│   ├── style/
│   ├── text/
│   ├── input/
│   ├── scenegraph/
│   ├── rendering/
│   ├── platform/
│   └── accessibility/
│
├── adapters/
│   └── graphics-sdk/
│
├── research/
│   ├── competitors/
│   └── experiments/
│
├── prototypes/
│   ├── cpp-builder/
│   ├── declarative-dsl/
│   ├── hybrid-cpp-style/
│   └── shared-fixtures/
│
├── benchmarks/
│   ├── competitor-tests/
│   ├── productivity/
│   ├── runtime/
│   └── results/
│
├── components/
├── themes/
├── tools/
├── examples/
├── tests/
├── docs/
│   ├── research/
│   ├── prototypes/
│   └── adr/
│
├── cmake/
├── CMakeLists.txt
├── CMakePresets.json
├── README.md
└── LICENSE
```

최종 디렉터리 구조는 Phase 3에서 선택한 아키텍처에 맞춰 조정할 수 있습니다.

---

# PART VII — 연구 및 구현 결과 관리

## 31. 실험 데이터 관리

실제 실험 결과를 저장하세요.

예상 구조:

```text
benchmarks/results/
├── environments/
├── productivity/
├── runtime/
├── prototypes/
└── summary/
```

각 결과에는 다음 메타데이터를 기록합니다.

- 실험 ID
- 실행 일자
- 프레임워크와 버전
- Git Commit
- OS / CPU / GPU / RAM
- Compiler
- Build Configuration
- Workload
- 반복 횟수
- 측정 결과
- 실패 또는 제외 사유

데이터를 임의로 채우지 마세요.

## 32. 연구 진행 보고 방식

각 Phase 완료 시 다음 형식으로 보고하세요.

### Phase Report

- 완료 작업
- 구현·분석 산출물
- 검증한 사실
- 핵심 비교 결과
- 미검증 사항
- 새롭게 발견한 위험
- 다음 Phase에 미치는 영향
- 현재 설계 결정을 보류해야 하는 항목

초기 후보 선호도와 실제 실험 결론이 다르면 그 차이를 명시하세요.

## 33. 외부 라이선스

GraphicsUI는 다른 개발자가 오픈소스 및 비공개 상용 프로젝트에서 사용할 수 있는 범용 라이브러리를 목표로 합니다.

라이선스는 MIT 또는 Apache-2.0을 후보로 검토하세요.

하지만 외부 코드·폰트·아이콘·셰이더 등의 저작권 조건을 먼저 확인해야 합니다.

경쟁 프레임워크 분석을 위해 해당 프로그램을 사용하는 것과 소스 코드를 GraphicsUI에 편입하는 것은 별개입니다.

외부 소스를 재사용한다면 원본 라이선스와 고지 의무를 준수하세요.

---

# PART VIII — 필수 성공 기준

## 34. Phase 0~3 성공 조건

- [ ] 주요 경쟁 UI 프레임워크 조사 완료
- [ ] 개발 편의성·생산성 비교 기준 수립
- [ ] 동일 UI 실험 과제 작성
- [ ] 경쟁 프레임워크의 실제 코드·실험 결과 확보
- [ ] 런타임 성능과 생산성 결과 분리
- [ ] 최소 2가지 UI 작성 방식 프로토타입 완료
- [ ] 가능한 경우 3가지 후보 비교
- [ ] Reactive State 대안 검증
- [ ] Layout / Scene Graph 대안 분석
- [ ] API 가독성·오류 진단 비교
- [ ] GraphicsSDK 연동 계약 검증
- [ ] 평가 가중치 및 판단 근거 기록
- [ ] 최종 작성 방식 ADR 작성
- [ ] 최종 아키텍처 문서 작성
- [ ] 실제 동작하는 최소 UI 예제 확보
- [ ] 후속 개발 계획 확정

## 35. 전체 프로젝트 성공 조건

- [ ] 독립적인 C++23 GraphicsUI 라이브러리
- [ ] GraphicsSDK 기반 GPU UI 출력
- [ ] UI Layout / Styling / Data Binding
- [ ] 현대적인 Light/Dark Theme
- [ ] 애니메이션 지원
- [ ] 사용자 정의 컴포넌트
- [ ] 한글 IME 및 다국어 텍스트 처리
- [ ] 접근성 지원 또는 검증된 지원 상태
- [ ] 대규모 UI 가상화
- [ ] Media / Game Editor Demo
- [ ] 재현 가능한 벤치마크
- [ ] 외부 CMake 프로젝트 연동
- [ ] Windows/Linux/macOS 지원 상태 명확화
- [ ] GraphicsSDK 업데이트 대응 체계
- [ ] Sandbox와 GraphicsSDK의 기존 소스 변경 없음

각 항목은 실제 검증된 경우에만 완료로 처리하세요.

---

# 36. 최종 실행 지시

**GraphicsUI의 UI 작성 방식은 미리 결정하지 마세요.**

가장 먼저 Qt Quick, Slint, Dear ImGui, RmlUi 등 주요 경쟁 프레임워크가 어떻게 UI를 표현하고, 상태를 관리하며, 개발자의 생산성을 높이는지 조사하세요.

그다음 동일한 UI 과제를 실제 구현하여 개발 시간, 수정 비용, 코드 복잡성, 런타임 성능을 측정하세요.

이 결과를 바탕으로 최소 두 가지, 가능하면 세 가지 이상의 GraphicsUI 작성 방식 후보를 프로토타입으로 검증하세요.

다음 사항은 실제 비교 후 결정합니다.

- C++ Builder vs UI DSL vs Hybrid
- Retained vs Immediate
- Observable / Reactive State
- Layout Engine
- Scene Graph
- Styling System
- Developer Tooling
- GraphicsSDK Adapter

Phase 0~3에서는 조사를 위해 필요한 실험 코드와 프로토타입을 적극적으로 작성하되, **근거가 확정되기 전에 본격적인 UI 프레임워크 아키텍처를 고정하거나 대규모 구현을 시작하지 마세요.**

GraphicsSDK는 고정된 검증 버전을 사용하며, 최신 개발 버전과의 호환성은 별도 검증합니다.

GraphicsSDK 및 Sandbox의 기존 소스는 수정하지 마세요.

최종적으로 모든 설계 선택에는 조사 근거, 실험 결과, 성능 데이터, 생산성 분석 및 ADR이 있어야 합니다.

**목표는 UI를 단순히 그리는 것이 아니라, 개발자가 현대적인 데스크톱 애플리케이션을 빠르고 안전하게 만들 수 있는 고성능 범용 UI 프레임워크를 완성하는 것입니다.**

이제 Phase 0부터 실제 조사와 실험 규격 작성에 착수하고, Phase 1~3을 순서대로 검증한 후 후속 구현을 진행하세요.
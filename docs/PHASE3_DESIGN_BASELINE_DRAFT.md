# GraphicsUI Phase 3 설계 기준선

**2026-11-24 · 기준선 작성 및 Phase 4 착수 승인 완료**. ADR 0001~0009와 P3-07의 두 작성 경로를 이후 구현의 기준으로 기록했다. 사용자 승인에 따라 Phase 4 개발을 시작했다. **G2 CONDITIONAL · G3 BLOCKED**이며 필수 제품 증거가 충족되면 기술 수용을 다시 판정한다. [G2 판정](research/G2_REVIEW.md) · [설계 결정](adr/README.md) · [로드맵 상태](ROADMAP_STATUS.md#p3-08)

## 모듈과 실행 경계

```mermaid
flowchart LR
    Author["Typed C++ Builder · XML + 제한 CSS"] --> Model["검증된 공통 UI 문서와 컴포넌트 스키마"]
    Designer["Designer 편집 모델"] --> Model
    Model --> State["UI 소유 스레드 · 트랜잭션 · 바인딩 · 수명"]
    Input["Platform host · 입력 · IME · 접근성"] --> State
    State --> Layout["스타일 · measure · arrange"]
    Layout --> List["불변 렌더 기록"]
    List --> Adapter["GraphicsSDK 어댑터"]
    Adapter --> Surface["D3D12 offscreen 검증 · 제품 Surface 수용 대기"]
```

| 경계 | 검증할 계약 | 제품 채택에 필요한 증거 |
|---|---|---|
| 작성·변환 | C++ Builder와 XML은 같은 버전·키·속성·명령·스타일 참조 계약을 사용한다. 원본 위치와 작성 영역 소유권을 보존한다. | 공통 문서 비용, 실제 Builder·Designer 왕복과 선택 API의 소스 호환 조건. |
| 상태·수명 | UI 스레드가 retained 트리를 소유하고 typed 명령을 트랜잭션으로 적용한다. observable·computed의 구독과 이벤트·효과는 노드 세대에 귀속한다. | 통합 실패 롤백과 재진입·스레드 종료·수명 ASan 검증. |
| 레이아웃·스타일 | 제약 measure/arrange, Stack·Flex·Grid와 별도 Absolute 영역을 사용한다. measure 캐시는 관련 제약·개정에 연결하고 typed 토큰의 무효화 범위를 구분한다. | 다중 DPI, 다른 OS의 폰트·텍스트, 전체 배치 일치와 대형 화면 비용. |
| 렌더·GPU 수명 | UI는 불변 display list를 제출한다. 전체 재생을 기준으로 호환되는 인접 명령을 병합하고, 검증한 dirty 갱신을 적용한다. 어댑터가 펜스까지 GPU 자원을 보유한다. | 제품 Surface·장치 복구 및 실제 창의 표시·CPU/GPU·메모리. 기존 D3D12 결과는 화면 밖 범위다. |
| 입력·텍스트 | 호스트가 포커스·캡처·IME를 typed 입력으로 변환한다. 텍스트 run은 배치와 그리기에서 공유한다. Core의 접근성 스냅샷은 호스트가 게시한다. | 격리 Windows 입력·UIA·DirectWrite를 검증했다. 실제 한국어 IME·화면 읽기·DPI와 다른 OS가 남았다. |
| 도구·진단 | 공통 문서 스키마와 개정별 편집을 사용한다. Preview 후보를 검증한 뒤 교체하고 오류에 원본 위치와 개정을 연결한다. | 고정·중첩 Editor의 편집과 복구 검증을 확보했다. 상주 Preview·테마와 에셋·IDE·소비자 연동이 남았다. |

## UI 작성·컴포넌트·상태

선언형 작성 방향은 **GXML + GCSS**로 구체화했다. P3-10~15는 규격 초안과 Settings의 제한 문법을 확인했고 기존 typed C++ Builder 경로를 유지한다. 제품 문법·IR·도구의 수용은 별도 작업으로 진행한다. [작성 방식 ADR](adr/0010-gxml-gcss.md) · [언어 후속 작업](ROADMAP.md#p3-언어-보완과-후속-구현)

- typed C++ Builder와 XML + 제한 CSS를 같은 버전의 문서와 검사기로 내린다. 컴포넌트 등록 스키마가 노드 타입·슬롯·속성·명령을 정의한다. 비즈니스 상태와 명령 구현은 호스트 C++가 소유하고, 문서에는 바인딩 및 명령 참조와 원본 위치를 남긴다. P3-07에서 세 화면과 오류 위치가 일치했다. C++의 문자열 참조까지 컴파일 시점에 검증할 수 있는 범위는 제품 API 검토에 남긴다. [작성 결정](adr/0001-authoring.md) · [선택 API 실행](research/PHASE3_SELECTED_API.md)
- 부모 경로·컴포넌트 타입·안정 키가 같으면 속성·순서 변경에서 retained 인스턴스의 상태를 보존한다. 제거 후 재삽입, 타입 교체, 다른 부모로 이동은 새 세대를 부여한다. 쓰기는 타입이 명시된 명령으로 요청하고 검증된 트랜잭션을 한 번 게시한다. 읽기는 필드 observable과 읽기 전용 computed를 사용한다. 구독과 부작용은 인스턴스 세대에 귀속한다. [수명 결정](adr/0002-lifecycle.md) · [상태 결정](adr/0003-state.md)

## 메모리·소유권과 스레드·이벤트

| 소유자 | 소유 범위와 수명 |
|---|---|
| UI 소유 스레드 | 문서 개정, retained 트리, 상태·구독·효과를 소유한다. 외부 입력은 소유자·세대를 가진 핸들로 접근하고 제거된 객체에 대한 주소의 수명에는 의존하지 않는다. |
| 작업자와 도구 | 값 메시지와 불변 후보를 전달한다. UI 소유 스레드에서 소유자·세대·효과 일련번호를 확인한다. 콜백의 후속 변경은 새 트랜잭션으로 큐에 넣는다. |
| 플랫폼 호스트 | 창·출력 Surface의 네이티브 핸들·포커스·포인터 캡처·IME 세션을 소유한다. OS 입력을 논리 좌표 및 대상 세대를 가진 typed 이벤트로 정규화한다. |
| 렌더 어댑터 | 개정이 있는 불변 display list와 GPU 자원을 제출 단위로 보유한다. 제출한 참조는 펜스가 끝난 뒤 해제하고 장치·대상 교체 시 이전 세대의 사용을 거부한다. |

트리 변경을 스테이징한 뒤 게시하고 제거 대상의 구독·이벤트를 무효화한다. 중지 콜백은 새 스냅샷을 읽는다. 종료 시 새 게시를 차단하고 큐와 효과를 취소·해제한다. 트리·구독·캐시·대기 프레임의 보유량은 각각 기록하고, 장기 보유·피크 메모리를 제품 작업 부하에서 확인한다. P4-01에서 공개 오류·할당·소유권 계약을 정의했다. [Core 공개 계약](CORE_API.md) · [수명과 ASan 실행](research/PHASE3_QUALITY_GATES.md)

## 레이아웃·렌더링과 오류 복구

배치는 논리 좌표의 제약을 받아 measure하고 부모의 할당 영역에 arrange한다. P4-05에서 Row/Column과 내용 측정, overflow와 hit 영역을 Core에서 검증했다. Stack·Flex·검증한 Grid를 기본으로 두고 Absolute는 편집 캔버스와 오버레이에 적용한다. DPI·글꼴 공급자·토큰·입력 제약의 변경 범위만 무효화한다. 캐시를 적용한 배치는 전체 계산의 좌표·baseline과 대조한다. 텍스트 배치와 렌더는 같은 run의 줄 경계·글리프 위치를 사용한다. [레이아웃](adr/0004-layout.md) · [스타일](adr/0006-style.md) · [텍스트 입력](adr/0007-text-input.md)

렌더 기록은 그리기 순서, clip·변환·알파, 논리 자원 ID를 포함한다. P4-06에서 배치 좌표의 도형·텍스트·클립 display list와 Mock 전체 재생을 확인했다. 같은 상태의 인접 명령만 배치한다. 부분 갱신은 이전·새 bounds와 겹침의 복원 결과가 전체 재생과 일치하는 경우에 적용한다. resize·세대 교체·검증되지 않은 영역은 전체 재생한다. [렌더 기록 결정](adr/0005-rendering.md) · [Core 렌더 API](CORE_API.md#rendering)

문법·타입·자원 검사 실패와 상태 충돌은 원인·원본 위치·문서/노드 ID·개정을 반환한다. 변경 후보의 참조와 구독을 해제하고 마지막 유효 트리·Preview를 유지한다. 지원하지 않는 Surface·포맷·기능과 장치 실패는 호출자가 구분할 수 있는 오류로 전달한다. 제출 실패 시 준비 중인 프레임만 정리한다. 장치 복구는 CPU 문서와 자원 descriptor에서 새 장치·대상 세대를 구성한다. [도구·Preview 오류 계약](adr/0009-tooling-designer.md) · [GPU 복구 계약](adr/0008-sdk-adapter.md)

## GraphicsSDK·호스트와 플랫폼 범위

Core의 공개 타입은 논리 명령과 자원 ID를 사용한다. 독립 어댑터가 고정한 `GraphicsSDK::Core`의 공개 API로 지원 조회, 획득·제출·표시·리사이즈와 자원 수명을 관리한다. 검증 pin은 `9ae01bb7cd7d5dae23f1064b20ee6641e0117848`이다. 새 pin에는 공개 API 차이, 호스트·어댑터 재빌드, 같은 조건의 CPU/GPU/설치 소비자 검증을 연결한다. [SDK 잠금과 검증 절차](GRAPHICSSDK_COMPATIBILITY.md) · [SDK 공개 계약](GRAPHICSSDK_CONTRACT.md)

| 플랫폼 | 확인한 범위 | 채택 보류 범위 |
|---|---|---|
| Windows D3D12 | 하드웨어·WARP 화면 밖 출력, WARP 장치 재생성, DirectWrite 크기·baseline과 글리프, 격리 Win32 입력과 UI Automation 조회 | swapchain 실제 표시·리사이즈, 실제 하드웨어 손실, 외부 GPU 자원 공유, 라이브 한국어 IME·스크린 리더·멀티윈도우/DPI |
| Linux Vulkan | 공통 호스트·어댑터 설계 | 실제 Vulkan Surface와 호스트, 글꼴·IME·접근성 후보, 실행·복구 |
| macOS Metal | 공통 호스트·어댑터 설계 | 고정 SDK의 Metal 지원과 실제 Surface·글꼴·IME·접근성, 실행·복구 |

P3-07의 Viewport는 자식 대상의 readback을 UI 이미지로 다시 올려 합성했다. 제품 외부 Viewport가 필요한 장치·큐 공유, 입력 우선순위, 접근성 동작과 Surface 수명은 해당 OS와 backend에서 검증한다. [플랫폼·SDK 재검증](research/PHASE3_PLATFORM_TOOLING_ADRS.md) · [화면 밖 Viewport 실행](research/PHASE3_SELECTED_API.md)

## Designer 모델과 편집 계약

문서 모델은 `schema_version`, `document_id`, `revision`, 컴포넌트 선언, 루트 노드, 스타일 참조, 에셋 참조를 포함한다. 노드는 안정 ID, 등록 타입, typed 속성, 슬롯과 정렬된 자식, `Binding`·`Command` 참조를 갖는다. 소스 위치와 Designer 전용 선택·가이드 상태를 별도 메타데이터로 유지한다. 런타임과 Designer가 같은 사용자 동작과 identity 계약을 검증한다. P3-07은 등록한 고정 문서의 의미 보존과 개정별 교체를 확인했다. [도구 결정](adr/0009-tooling-designer.md)

고정 Editor Shell에서 typed C++ 정의와 XML의 의미 왕복, 텍스트·배치 편집, undo/redo와 Preview rollback을 검증했다. 새 세션에는 기존 상태 값을 전달하고 교체 전 핸들은 만료시켰다. 범용 문서 형식, 중첩 문서와 증분 적용에는 추가 검증이 필요하다. [Designer 편집 실험](research/PHASE3_DESIGNER_ROUNDTRIP.md)

| Designer 기능 | 편집 모델과 실행 경계 |
|---|---|
| Canvas 및 반응형 Preview | 실제 layout/렌더 기록에서 뷰포트·DPI·테마별 결과를 받는다. 선택, anchor·크기 조절, 정렬 가이드는 같은 ID로 적용한다. |
| Explorer·Inspector | Explorer는 자식 순서와 슬롯을 보고, Inspector는 typed 스키마에서 설명·범위·기본값을 받는다. Drag & Drop은 재배치 트랜잭션으로 처리한다. |
| 컴포넌트·스타일 편집 | 라이브러리 선언·인스턴스 속성·테마 토큰을 별도 소유한다. 플러그인은 스키마와 검증된 등록 정보를 제공한다. 사용자 정의 C++ 컴포넌트는 공개한 편집 가능 속성과 동작만 노출한다. |
| 바인딩·이벤트 | 참조할 상태와 명령의 타입·대상을 검사한다. UI 문서는 명령 ID와 인자를 가지며 C++ 구현 파일과 생성 파일의 소유권을 분리한다. |
| Undo/Redo·소스 편집 | 편집은 `expected_revision`, 대상 ID, 이전·새 값을 가진 원자적 요청이다. 현재 개정과 맞지 않으면 충돌 정보를 반환한다. 패치가 유효하면 redo 역연산과 소스 매핑을 기록한다. |
| 양방향 동기화 | 지원하는 표현은 의미·ID·순서를 보존해 다시 파싱한다. round-trip에 포함되지 않는 사용자 코드와 알 수 없는 구문은 원문 소유 영역으로 표시한다. 소스 진단은 파일·위치와 가능한 모델 ID를 제공한다. |
| 실시간 Preview·Hot Reload | 새 파일의 파싱·타입·자원 참조를 검증한 뒤 미리보기 개정을 교체한다. 키·타입·상태 스키마가 맞으면 상태 보존을 시도한다. 나머지는 교체 사유와 복구 가능한 마지막 개정을 남긴다. |
| 멀티윈도우·docking·Viewport | Designer 작업 공간 배치와 사용자 UI 문서를 각각 버전 관리한다. 외부 GPU Viewport에는 소유자, 입력 우선순위, 자원 세대와 펜스의 계약을 적용한다. |

Designer 순서는 Core·기본 컴포넌트, 최소 Canvas/Inspector, 기존 도구를 사용할 수 있는 임시 호스트, GraphicsUI 자체 전환, 자체 예제·도구 제작으로 잡는다. 디버깅은 트리·binding·배치·렌더 기록을 같은 프레임과 원본 위치에 연결한다. 프로파일러는 CPU 준비·제출·펜스 대기, GPU 실행, OS 표시, 메모리와 계측 오버헤드를 각각 기록한다. [도구와 계측 계약](adr/0009-tooling-designer.md)

## Sandbox Studio 통합 경계

Sandbox는 읽기 전용 참조다. 연동은 별도 소비자 프로젝트에서 공개 UI 문서·컴포넌트 등록·입력·Preview 계약으로 검증한다. Studio의 명령·에셋을 소비자 어댑터가 변환하고 Core·설치 export와 빌드에는 Sandbox 의존성을 두지 않는다. HUD·메뉴의 재사용, 문서 왕복, GPU Viewport의 입력과 자원 수명은 독립 데모에서 확인한다. 실제 Sandbox Studio 연결과 제품 소스 변경은 별도 범위다. [Sandbox README](https://github.com/blackvrice/Sandbox/blob/master/README.md) · [Sandbox Creator Foundation](https://github.com/blackvrice/Sandbox/blob/master/docs/roadmap/versions/v0.10.md) · [독립 데모](ROADMAP.md#14-phase-9--전문-앱-독립-데모)

## 빌드·배포와 API 안정성

개발 기본 경로는 XML + 제한 CSS의 런타임 로드다. 배포 기본 후보는 같은 검증 문서를 만드는 typed C++ AOT와 원본 위치 매핑이다. 빌드는 문서·생성기·스키마·스타일·테마·해결된 자원에 의존하며 검증 완료 뒤 산출물을 게시한다. 기존 DSL은 AOT 생성·원본 매핑을 검증했다. 선택 XML/CSS는 런타임과 배포 산출물의 동일 문서·오류 위치·빌드 무효화를 추가 검증한다. [도구 결정](adr/0009-tooling-designer.md)

제품은 독립 C++23 CMake Core와 선택형 SDK 어댑터를 목표로 한다. P4-01에서 SDK 없는 Core의 공개 대상·버전·오류 정책과 독립 설치 소비자를 검증했다. 공개 C++ 소스/API·ABI, 파일 스키마·마이그레이션, 플러그인 계약과 SDK pin은 각각 버전 경계를 둔다. 제품 공개 전 지원 플랫폼과 SDK 어댑터 설치의 빌드·실행을 확인하고 파괴적 변경의 대체 API와 마이그레이션을 기록한다. 배포 ABI와 플러그인 호환은 P10-04/05에서 검증한다. [Core 설치 계약](CORE_API.md) · [배포 작업](ROADMAP.md#15-phase-10--최적화배포안정화)

| P3-07 확인 과제 | 확인한 실행 범위 | 제품 API 채택 전 추가 검증 |
|---|---|---|
| Settings | typed 입력·Save, 격리 텍스트 확정·취소 및 이전 대상 거부, 잘못된 바인딩의 원본 진단을 대조했다. | 실제 OS IME 후보창·보조기기 및 제품 Inspector에서의 편집·진단. |
| Dashboard | 같은 MetricCard 반복, 삽입·제거·역순·그리드·테마와 두 경로의 기록 일치를 검증했다. | 대형 목록·복합 테마의 통합 런타임 비용과 장시간 갱신. |
| Editor Shell | Inspector 선택 유지, 같은 창 안의 도킹, D3D12 화면 밖 Viewport 합성·크기 변경, 등록 문서의 Designer 왕복·복구 및 증분 빌드를 검증했다. | 실제 IDE·상주 Preview, 멀티윈도우 도킹과 외부 GPU 자원 공유·실제 표시. |

## Phase 4 이후 구현 순서

사용자의 Phase 4 착수 승인에 따라 아래 의존 순서로 구현하며 G3의 기술 수용 근거를 개별 단계에서 검증한다.

| 단계 | 구현 순서와 통과 증거 |
|---|---|
| P4-01~07 Core | 공개 C++23 계약 → retained 수명·State → 이벤트 → 기본 배치 → 렌더 기록·Mock → GPU 없는 Hello World·Settings와 수명·복구·설치 검사. |
| P5-01~07 GPU | G4·고정 SDK → 독립 어댑터·geometry·합성 → 글리프·캐시 → 펜스·리사이즈·복구 → 실제 표시·Viewport와 CPU/GPU 계측. |
| P6-01~07 UI 구성 | G4의 Core와 배치 → Flex/Grid·테마 → 입력·가상 목록·데이터 컴포넌트 → 표현·애니메이션 → 제품 세 화면과 변경 과제. GPU 경로가 필요한 항목은 G5 결과를 사용한다. |
| P7-01~06 플랫폼 | 텍스트 편집·shaping·fallback → 해당 OS IME → 접근성·키보드·다중 창/DPI → 실제 사용자 입력과 보조기기 검증. |
| P8-01~06 개발 도구 | 트리·배치·바인딩 검사기와 프레임 계측 → 상주 Preview·파일 감시·오류 복구 → Canvas/Inspector와 외부 예제·진단 검증. |
| P9-01~06 독립 데모 | G5/G6와 필요한 플랫폼 품질 확보 → docking·Media·Game 화면 → 실제 공유 자원·입력과 장시간 수명. |
| P10-01~07 배포 | 제품 정확성 기록 → 부하별 최적화 → 지원 플랫폼과 독립 설치 → API/ABI·업데이트·라이선스 정책 → 장시간 검증과 출시 판정. |

## G3 판정과 남은 검증

**G3 BLOCKED**다. P3-01~07의 비교·평가·ADR·최소 예제는 기준선의 추적 근거다. G2는 공통 통합 비용과 독립 작업자 자료가 남아 **CONDITIONAL**이다. P3-02~03의 종합 점수와 순위는 결측 정책에 따라 보류한다. 제품 채택에는 네 필수 품질 게이트의 실제 수용 증거와 G3 재판정이 필요하다. [후보 비교](research/PHASE3_AUTHORING_MATRIX.md) · [관측과 결측](research/PHASE3_EVIDENCE_ASSESSMENT.md) · [가중치 민감도](research/PHASE3_WEIGHT_SENSITIVITY.md)

| 게이트·판정 | 확보한 근거 | 결측·위험과 다음 검증 |
|---|---|---|
| Architecture · BLOCKED | P3-09에서 두 선택 Editor 경로의 게시·재진입·실패 롤백·작업자 종료를 검증했다. G4에서 SDK 없는 Core 패키지와 두 headless 예제의 배치·입력·렌더 기록, 반복 트리 수명을 확인했다. | 제품 OS 입력·효과 통합, GPU/멀티윈도우 Preview 수명, 배포 설치·확장·ABI 수용이 남았다. 배포 호환성은 P10-04·05에서 검증한다. |
| Product · BLOCKED | 세 최소 예제, 테마·고정 Designer·격리 입력/UIA, D3D12 화면 밖 Viewport | 라이브 IME 후보창·스크린 리더, 다중 창·DPI·docking, 실제 표시와 외부 GPU 공유가 남았다. 관련 독립 프로브의 결과를 P5-06·07, P7-01~06, P9-01·05의 수용 조건에 연결한다. |
| Performance · BLOCKED | 독립 CPU·캐시·dirty 정확성, 화면 밖 GPU 패스와 픽셀·펜스 검증 | 선택 경로의 대형 UI·장시간 메모리·응답 분포와 입력→표시·유휴가 남았다. P1-11~14의 실제 환경 자료와 제품 부하의 CPU·GPU·표시·메모리 계측을 대조한다. |
| Developer Experience · BLOCKED | 작성 경로의 원본 진단, 등록 Designer의 rollback, CSS/C++ 증분 빌드 | P1-10 독립 작업자 과제와 실제 IDE 자동완성·진단, 파일 감시를 포함한 범용 Preview가 남았다. 독립 IDE/감시 실험을 제품 P8-05·06의 검증과 연결한다. XML/CSS AOT와 제품 저장 형식도 수용 전이다. |

P3-09는 등록된 headless Editor에서 **통합 수명·실패 경계**를 검증했다. 현재 창 표시·실제 입력 환경과 참여자 대기는 P1-10~14의 기존 절차를 따른다. G3 재판정에는 변경 소스, 실행 범위, 원자료와 게이트별 결측을 남긴다. [P3-09 실행 근거](research/PHASE3_INTEGRATED_LIFETIME.md) · [네 제품 게이트의 등록 기준](../fixtures/phase3-quality-gates.json)

P3-08에서 기존 증거 인덱스 7개와 등록 해시 306개, ADR 9개를 점검했다. P3-07 Release 바이너리를 재사용해 CTest 7개와 선택 API 136프레임·오류 문서 2건·화면 밖 Viewport 10단계를 다시 검증했다. 하드웨어와 WARP의 합성 픽셀 6,358,528개가 일치했고, 선택 API 및 GPU 출력 6개의 해시가 이전 실행과 같았다. [P3-08 검증 인덱스](../benchmarks/results/phase3/2026-11-24/design-baseline-01/summary.json)

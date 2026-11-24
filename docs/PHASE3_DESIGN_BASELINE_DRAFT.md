# GraphicsUI Phase 3 설계 기준선 초안

**G2 CONDITIONAL · G3 BLOCKED · Phase 4 진입 대기**. ADR 0001~0009의 핵심 설계와 플랫폼·SDK·도구 경계를 반영했다. P3-07의 선택 API 실행과 제품 수용 증거를 P3-08 기준선 판정에 사용한다. [G2 판정](research/G2_REVIEW.md) · [품질 게이트](research/PHASE3_QUALITY_GATES.md) · [설계 결정](adr/README.md)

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

지원 목표는 Windows D3D12, Linux Vulkan, macOS Metal이다. 호스트는 OS 창·Surface의 네이티브 핸들·입력 브리지를 소유하고 어댑터는 GraphicsSDK 공개 API로 대상과 제출을 관리한다. Windows 첫 검증 경로는 D3D12 화면 밖 출력과 DirectWrite·격리 Win32 입력이다. 제품 swapchain·실제 표시, 하드웨어 손실, 외부 Viewport 공유, Linux·macOS의 실행은 조합별로 수용한다. [플랫폼 결정](adr/0007-text-input.md) · [어댑터 결정](adr/0008-sdk-adapter.md) · [P3-06 실행 근거](research/PHASE3_PLATFORM_TOOLING_ADRS.md)

## Designer 모델과 편집 계약

문서 초안은 `schema_version`, `document_id`, `revision`, 컴포넌트 선언, 루트 노드, 스타일 참조, 에셋 참조를 포함한다. 노드는 안정 ID, 등록 타입, typed 속성, 슬롯과 정렬된 자식, `Binding`·`Command` 참조를 갖는다. 소스 위치와 Designer 전용 선택·가이드 상태를 별도 메타데이터로 유지한다. 런타임과 Designer가 같은 사용자 동작과 identity 계약을 검증한다. 문서 버전·편집 충돌·Preview 발행 계약을 도구 ADR에 정의했다. P3-07에서 등록 문서의 소스 보존과 개정별 교체를 확인한다. [도구 결정](adr/0009-tooling-designer.md)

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

Designer 순서는 Core·기본 컴포넌트, 최소 Canvas/Inspector, 기존 도구를 사용할 수 있는 임시 호스트, GraphicsUI 자체 전환, 자체 예제·도구 제작, 독립 Sandbox Studio 연동 검증으로 잡는다. Sandbox의 Game UI Designer·HUD/버튼/메뉴, 문서 왕복, Studio/런타임 경계를 읽기 전용으로 참조했다. Preview와 프로젝트별 명령·자산의 변환은 소비자 어댑터에서 검증하며 Sandbox 소스·런타임에 대한 의존성을 Core에 넣지 않는다. [Sandbox README](https://github.com/blackvrice/Sandbox/blob/master/README.md) · [Sandbox Creator Foundation](https://github.com/blackvrice/Sandbox/blob/master/docs/roadmap/versions/v0.10.md)

## 빌드·배포와 API 입증

개발 기본 경로는 XML + 제한 CSS의 런타임 로드다. 배포 기본 후보는 같은 검증 문서를 만드는 typed C++ AOT와 원본 위치 매핑이다. 증분 단위는 실제 소스·생성기·스키마·토큰·해결된 자원 의존성으로 결정한다. 기존 DSL의 AOT·재생성 실험을 참고하고, 선택 XML/CSS의 실행 결과·진단·원본 매핑 동등성과 패키징을 검증한다. 공개 C++ ABI, 파일 형식 및 플러그인 계약은 각각 버전 경계를 둔다. 제품 패키지 버전 결정은 공개 계약 수용과 함께 관리한다. [도구 결정](adr/0009-tooling-designer.md)

| P3-07 확인 과제 | 축소 실행 범위 | 최종 API 전 추가 검증 |
|---|---|---|
| Settings | 사용자 입력·오류·상태·테마·Save 기록을 재사용한다. | 선택 API로 typed 양방향 상태, 텍스트 확정·취소와 대상 세대, Designer 속성 및 진단을 검증한다. |
| Dashboard | 같은 C2 변경, MetricCard·동적 행·Stable ID·역순·테마를 재사용한다. | 모델 재사용·이벤트·변경 시 증분 빌드 및 동일 조건 런타임 비용을 기록한다. |
| Editor Shell | 세 패널과 C++ 명령, Inspector 선택 전파, 고정 문서의 C++·XML 편집 왕복과 Preview rollback을 검증했다. | 선택 API의 동일 명령, 중첩 Designer 문서·Hot Reload 복구·docking, 화면 밖 Viewport 합성과 크기 변경을 검증한다. |

P3-01~06의 선택을 기준으로 P3-07 최소 예제를 착수할 수 있다. **P3-08 기준선은 초안**이다. 실제 제품 통합, 독립 사용자군, 표시·유휴·입력, 한국어 IME·접근성·다른 OS, 후보 통합 비용과 범용 Designer 검증이 남았다. G3 승인을 받은 뒤 Core·수명/State, SDK Surface 렌더러, Layout/Theme/Components, 텍스트·IME·접근성 순으로 제품 릴리스 작업을 시작한다.

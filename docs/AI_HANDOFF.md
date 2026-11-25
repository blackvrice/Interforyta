# GraphicsUI 개발 인수인계

2026-11-25. **P6-01~07 완료 · G6 PASS**. Core의 세 공통 화면과 M1 입력·상태·렌더링, 밝은/어두운 테마·800px 재배치·10만 행 가상화, 화면 밖 D3D12 캡처 19개를 검증했다. **P7-01 완료**. Unicode 17 그래핌·스칼라 바이트 경계와 DirectWrite의 글리프 배치·시스템 글꼴 대체를 검증했다. **P7-02 완료**. TextInput의 그래핌 편집·클립보드·실행 취소를 Settings에 연결하고 Win32 캐럿·선택 픽셀을 확인했다. **P7-03 진행중**. Win32 Settings의 IMM32 조합·확정·취소와 후보창 배치를 구현했다. 숨긴 창의 세 언어 fixture는 통과했고 실제 IME·후보창 확인이 남았다. **P5-01~07 완료 · Windows D3D12 G5 PASS**. WARP·GTX 1660 SUPER에서 Settings·Viewport 합성, CPU·GPU 계측과 복구를 검증했다. P5-07의 Win32 데스크톱 표시는 사용자가 직접 확인했고 자동 표시 지연은 `null`이다. **G4 통과**. G3 기술 판정은 **BLOCKED**이며 실제 플랫폼·제품 부하·IDE와 통합 수용 검증이 남아 있다. P4-08·09 언어 스키마와 GCSS 작업은 각각의 선행 조건으로 추적한다. [로드맵 상세](ROADMAP_STATUS.md) · [SDK 어댑터](SDK_RENDERER.md) · [설계 기준선](PHASE3_DESIGN_BASELINE_DRAFT.md)

- 작업 시작 시 `git status --short --branch`, 최근 커밋, [로드맵](ROADMAP.md)을 확인한다. 기존 사용자 변경과 원자료는 보존한다. GraphicsSDK와 Sandbox는 별도 프로젝트다. SDK 안정 입력은 [pin과 호환성 규칙](GRAPHICSSDK_COMPATIBILITY.md)을 따른다.
- `GraphicsUI::Core`는 SDK 의존성이 없는 정적 C++23 대상이다. 패키지는 `GraphicsUI 0.0.1 EXACT`로 고정하고 Core만 설치하려면 `--component Core`를 사용한다. `ComponentTree`는 새 트리 게시 뒤 제거 알림을 보내며, 상태·구독의 기반으로 세대 핸들을 제공한다. [공개 API와 검증](CORE_API.md) · [설계 결정](adr/README.md)
- `StateStore`는 UI 스레드에서 다중 필드와 읽기 전용 계산 값을 게시한다. 구독은 컴포넌트 세대에 연결한다. 작업자는 `StateSender`로 값 메시지를 보내고 UI 스레드가 FIFO를 처리한다. [상태 API](CORE_API.md#state-store)
- `InputDispatcher`는 호스트가 제공한 논리 입력을 트리에서 라우팅하고 세대·가시성 개정으로 포커스와 캡처를 무효화한다. `LayoutFrame::hitTest()`의 결과를 dispatcher로 넘길 수 있다. 실제 OS 메시지는 호스트의 후속 작업이다. [입력 API](CORE_API.md#input-dispatcher)
- `Button`·`Toggle`·`Slider`·`ComboBox`는 Core의 포커스와 캡처에 연결해 활성화 또는 값을 제안한다. `TextInput`은 현재 포커스 세션의 전체 UTF-8 값을 검증한다. `makeText()`는 스타일이 반영된 UTF-8 그리기 명령을 만든다. [기본 입력 API](CORE_API.md#controls)
- `ScrollView`는 두 축의 유효 오프셋과 좌표 변환을 제공한다. `ListView`는 고정 높이의 보이는 행, 잘린 입력 영역과 키 기반 선택을 제공한다. [가상 목록 API](CORE_API.md#scroll)
- `TableView`는 정수·텍스트 열 정렬, 텍스트 필터와 두 축 스크롤을 지원한다. `TreeView`는 부모 키로 계층을 만들고 펼침 상태와 검색 결과의 조상 경로를 유지한다. 두 뷰는 숨겨진 항목의 선택을 키로 보존한다. [데이터 뷰 API](CORE_API.md#data-views)
- `measureLayout()`은 스냅샷과 노드별 제약에서 Row/Column, 균등 열 Grid와 가로·세로 Flex 크기를 계산한다. Flex는 배분한 주축 크기로 하위 트리를 다시 측정한다. `LayoutCache::measure()`는 같은 leaf와 내용 제안의 intrinsic 크기를 재사용한다. `arrangeLayout()`이 부모 우선 깊이 순회 순서의 좌표·overflow·hit 영역을 만든다. [레이아웃 API](CORE_API.md#layout)
- `StyleEngine`은 Core C++ 테마의 색상·간격·글꼴 토큰과 폭 규칙을 해석한다. 테마와 해석 프레임을 함께 게시하고, 레이아웃과 그리기의 변경을 각각 보고한다. Settings는 색 전환에서 배치를 재사용한다. [스타일 API](CORE_API.md#style)
- `buildDisplayList()`는 `LayoutFrame`의 세대 핸들에 도형·UTF-8 텍스트·클립을 연결한다. Mock 렌더 기록은 Hello World·Settings의 headless 기준 스냅샷이다. 예제 소스는 설치된 Core를 소비하는 독립 CMake 프로젝트로도 검증한다. [렌더 API](CORE_API.md#rendering) · [예제와 검증](CORE_API.md#headless-examples)
- `RenderNode::visual`은 자식 페인트의 이동·균등 배율·개별 명령 알파를 합성한다. `VisualAnimation`의 `changed`와 `needs_tick`으로 기록과 예약을 제어한다. [표현 효과 API](CORE_API.md#visual-effects)
- `gui_core_screens`는 공통 JSON에서 Settings·Dashboard·Editor·M1 입력을 생성해 Core를 검증한다. Windows의 `gui_sdk_common_screens`는 같은 상태 전이의 D3D12 캡처를 만든다. [공통 화면 예제](CORE_API.md#common-screens)
- `textBoundaries()`는 원문의 스칼라·확장 그래핌 바이트 오프셋을 돌려준다. 그래핌은 편집 논리 경계에 쓰고 DirectWrite의 UTF-16 클러스터는 화면 배치에 사용한다. [텍스트 처리 기준](TEXT_PIPELINE.md)
- `TextInput::edit()`은 현재 포커스 세션에서 그래핌 범위를 편집하고 호스트의 값 게시가 수락된 경우에 저장한다. Win32 Settings는 DirectWrite의 히트와 UTF-16 클립보드 어댑터를 연결한다. [편집 API](CORE_API.md#text-editing)
- Win32 Settings는 조합을 미리보기로 그리고, 확정 시에만 TextInput의 선택을 교체한다. 포커스 세션과 DPI를 확인하는 자동 실행과 실제 IME 재현 경로를 기록했다. [Windows IME](WINDOWS_IME.md)
- **P7-04 진행중.** Linux GTK4·macOS AppKit 이름 입력 예제의 자동 검증을 마쳤다. Linux 내장 입력의 키 시퀀스와 macOS AppKit 클라이언트의 조합·선택을 확인했다. 실제 데스크톱의 언어별 입력기와 후보창 관찰이 남았다. [네이티브 입력](NATIVE_TEXT_INPUT.md) · [P7-04 상세](ROADMAP_STATUS.md#p7-04)
- **P7-05 진행중.** Settings 의미 구조의 Windows UI Automation 동작·알림을 실제 UIA 클라이언트로 검증했다. 실제 스크린 리더와 Linux·macOS 접근성 경로의 수용 검증이 남았다. [Windows 접근성](WINDOWS_ACCESSIBILITY.md) · [P7-05 상세](ROADMAP_STATUS.md#p7-05)
- **P7-06 진행중.** Win32 Settings 두 창의 표면·입력 세션, 100%·125%·200% DPI 메시지와 OLE 유니코드 드롭을 WARP·GTX 1660 SUPER에서 검증했다. 실제 모니터 이동·외부 드래그·시스템 클립보드와 다른 OS 수용이 남았다. [Windows 플랫폼 품질](WINDOWS_PLATFORM.md) · [P7-06 상세](ROADMAP_STATUS.md#p7-06)
- **P8-01 완료.** `ComponentInspector`는 Core 트리·배치 사본과 세대 기반 선택을 제공한다. `gui_core_inspector` 콘솔과 Windows Settings의 `F12` 패널에서 실제 노드 선택·제거·재삽입을 검증한다. [컴포넌트 인스펙터](COMPONENT_INSPECTOR.md) · [P8-01 상세](ROADMAP_STATUS.md#p8-01)
- **P8-02 완료.** `LayoutDiagnostics`가 부모·로컬 제약과 최종 크기, 오류 컴포넌트와 intrinsic 캐시 결정을 제공한다. Settings의 프레임 재계산 이유와 CLI `layout-probe`를 통해 재현한다. [레이아웃 디버거](LAYOUT_DEBUGGER.md) · [P8-02 상세](ROADMAP_STATUS.md#p8-02)
- **P8-03 완료.** `StateStore::inspectBindings()`는 게시된 계산 의존 관계와 구독의 세대·수명을 반환한다. Settings의 Save 경로와 CLI `binding-probe`에서 재삽입 시 연결 누락, 복구와 만료 항목을 검증했다. [바인딩 인스펙터](BINDING_INSPECTOR.md) · [P8-03 상세](ROADMAP_STATUS.md#p8-03)
- **P8-04 완료.** Windows Settings의 `F11`은 CPU 단계·전송량·GPU 패스 타임스탬프를 표시한다. SDK의 한 샘플 슬롯으로 펜스를 기다리지 않고 완료를 조회하며 WARP·GTX에서 세 계측 모드의 비용을 기록했다. [프레임 프로파일러](FRAME_PROFILER.md) · [P8-04 상세](ROADMAP_STATUS.md#p8-04)
- GXML/GCSS는 [GXML 문법·스키마](GXML_SPEC.md), [GCSS Core와 확장](GCSS_SPEC.md), [컴파일러·IR·Designer·LSP](GXML_COMPILER.md)부터 확인한다. CLI `tools/gxmlc.py`는 Expat과 기존 `gui_dsl_codegen`을 사용한다. 기존 DSL·마크업·Builder의 진입점을 유지한다.
- 독립 옵션은 `GUI_BUILD_GXML_STUDY=ON`, 대상은 `gui_gxml_study`, 회귀는 `gxml_compiler_contracts`다. 지정한 실행 결과와 입력 해시는 새 출력 위치에 보존한다. Release/ASan·성능 재현 경로는 실험 보고서에 있다. [검사·빌드 명령](research/GXML_PHASE3_REPORT.md#재현)
- GXML·GCSS **0.1.0-preview**는 P3-10~15에서 문법 초안·공통 IR 설계·최소 실행을 확인했다. 다음 언어 작업에는 공개 등록 스키마와 GCSS Core 확대가 있다. 네이티브·Binary UI·Bytecode·Hybrid 비교, 제품 저장 포맷, Designer/LSP, GCSS 확장과 실제 플랫폼 GPU의 수용 검증이 남아 있다. [후속 구현 지도](ROADMAP.md#p3-언어-보완과-후속-구현)

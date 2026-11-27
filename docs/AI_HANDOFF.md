# GraphicsUI 개발 인수인계

**2026-11-27 확장 개발 전환:** P10-02 Windows 후보 평가 완료 기록 보존. 다음 관리 항목은 [정본 대시보드](DEVELOPMENT_STATUS.md)에서 선택한다. [P11~P19 상세 로드맵](EXTENSION_ROADMAP.md) · [소스·GUI-UP-01~14 감사](FRAMEWORK_EXPANSION_AUDIT.md) · [Native IDE/Designer 설계](IDE_DESIGNER_ARCHITECTURE.md).
P11-00 GUI-UP-13 경고 정리 검증 완료. GPU/IDE 등 신규 기능 구현은 별도 ID에서 진행한다. P9-06 물리 resize/실기 실패 및 기존 P10 미완료 기준을 신규 연결 작업에서 추적한다.
작업 상태 변경은 `docs/DEVELOPMENT_TASKS.json` 수정 후 `python tools/development_roadmap.py --write`, `--check`로 동기화한다. 실제 다음 항목은 `--next`로 선행 상태를 확인하며 장비·권한은 별도 확인한다. 이전 작업 설명/실패/원자료를 삭제하거나 재귀속하지 않는다.

2026-11-27. **P6-01~07 완료 · G6 PASS**. Core의 세 공통 화면과 M1 입력·상태·렌더링, 밝은/어두운 테마·800px 재배치·10만 행 가상화, 화면 밖 D3D12 캡처 19개를 검증했다. **P7-01 완료**. Unicode 17 그래핌·스칼라 바이트 경계와 DirectWrite의 글리프 배치·시스템 글꼴 대체를 검증했다. **P7-02 완료**. TextInput의 그래핌 편집·클립보드·실행 취소를 Settings에 연결하고 Win32 캐럿·선택 픽셀을 확인했다. **P7-03 진행중**. Win32 Settings의 IMM32 조합·확정·취소와 후보창 배치를 구현했다. 숨긴 창의 세 언어 fixture는 통과했고 실제 IME·후보창 확인이 남았다. **P5-01~07 완료 · Windows D3D12 G5 PASS**. WARP·GTX 1660 SUPER에서 Settings·Viewport 합성, CPU·GPU 계측과 복구를 검증했다. P5-07의 Win32 데스크톱 표시는 사용자가 직접 확인했고 자동 표시 지연은 `null`이다. **G4 통과**. G3 기술 판정은 **BLOCKED**이며 실제 플랫폼·제품 부하·IDE와 통합 수용 검증이 남아 있다. **P4-08·09 완료**. GXML 등록 스키마와 공통 문서·GCSS Core 실행을 검증했다. [로드맵 상세](ROADMAP_STATUS.md) · [SDK 어댑터](SDK_RENDERER.md) · [설계 기준선](PHASE3_DESIGN_BASELINE_DRAFT.md)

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
- **P8-05 완료.** Windows Settings의 `F9`가 현재 테마 토큰을 편집한다. 밝은·어두운 테마와 창별 상태를 유지하며, 오류를 고칠 때까지 마지막 정상 프레임을 보존한다. [테마 편집기](THEME_EDITOR.md) · [P8-05 상세](ROADMAP_STATUS.md#p8-05)
- **P8-06 완료.** `CoreExamples` 설치 항목에서 카운터를 따로 빌드할 수 있다. 스냅샷 두 실행과 기준 비교, 첫 불일치 표시, 실제 수정·갱신·복구 4회를 검증했다. [카운터 실습](SNAPSHOT_LEARNING.md) · [P8-06 상세](ROADMAP_STATUS.md#p8-06)
- GXML/GCSS는 [GXML 문법·스키마](GXML_SPEC.md), [GCSS Core와 확장](GCSS_SPEC.md), [컴파일러·IR·Designer·LSP](GXML_COMPILER.md)부터 확인한다. CLI `tools/gxmlc.py`는 Expat과 기존 `gui_dsl_codegen`을 사용한다. 기존 DSL·마크업·Builder의 진입점을 유지한다.
- **P4-08 완료.** `tools/gxml_schema.py`의 공유 레지스트리는 `--validate`와 기존 Settings 파서에 연결된다. 0.2 중첩 슬롯·참조 검증과 기존 Settings의 5개 AOT·Preview 프레임, 생성물 지문을 대조했다. [등록 검증](GXML_SCHEMA.md) · [P4-08 상세](ROADMAP_STATUS.md#p4-08)
- **P4-09 완료.** `--compile-core`가 GXML·GCSS에서 `Document` 작성 헤더를 만든다. `DocumentSession`은 실제 Core 컨트롤과 GCSS 상태 선택을 연결한다. 독립 C++ 문서와 Settings 7개 프레임의 배치·출력이 일치했다. [공통 문서](GXML_CORE_DOCUMENT.md) · [P4-09 상세](ROADMAP_STATUS.md#p4-09)
- **P5-08 완료.** `--compile-ir`가 버전형 `.guir`를 생성하고 설치 Core의 `loadDocumentIr()`가 바이트·레지스트리·원본 범위를 검증한다. Settings의 IR·생성 C++·직접 C++ 경로에서 7개 프레임을 대조했다. [포맷과 검증](GXML_DOCUMENT_IR.md) · [P5-08 상세](ROADMAP_STATUS.md#p5-08)
- **P5-09 완료.** 네 후보를 같은 Core의 10개·500개 노드에서 검증했다. 스타일 변경은 데이터 후보의 산출물을 갱신하고 Hybrid 토폴로지와 실행 파일을 재사용한다. 캐시와 비교 수치는 Windows 설치 Core 기준이다. [형식과 측정 재현](GXML_AOT_DEPLOYMENT.md) · [P5-09 상세](ROADMAP_STATUS.md#p5-09)
- `GUI_BUILD_GXML_STUDY=ON`에서 `gui_gxml_study`, `gui_gxml_core_document`, `gui_gxml_aot`를 빌드한다. 회귀는 `gxml_compiler_contracts`, `gxml_core_document_contracts`, `gxml_ir_contracts`, `gxml_aot_contracts`, `gxml_lsp_contracts`다. [검사·빌드 명령](GXML_AOT_DEPLOYMENT.md)
- **P8-07 완료.** `tools/gxml_lsp.py`가 등록 스키마 기반 자동완성·hover·정의 이동·진단과 현재 IR 위치를 제공한다. VS Code의 저장 전 편집과 외부 모델 변경·복원을 검증했다. [언어 서비스](GXML_LANGUAGE_SERVICE.md) · [P8-07 상세](ROADMAP_STATUS.md#p8-07)
- **P8-08 완료.** VS Code의 **GraphicsUI: Open Designer**가 Canvas·Hierarchy 및 GXML·GCSS Inspector를 연다. LSP가 개정을 확인하고 한 범위의 패치를 제안한다. `gui_gxml_designer_preview`의 Core 프레임으로 Undo/Redo와 소스·렌더러 오류 복구를 검증했다. [Designer](GXML_DESIGNER.md) · [P8-08 상세](ROADMAP_STATUS.md#p8-08)
- **P9-01 완료.** `DockLayout`은 안정 패널 ID의 분할·탭·포커스와 분리 창을 버전형 바이트로 저장한다. 실제 숨긴 Win32 창의 96·120·192 DPI 메시지와 위치·재도킹·손상 파일 거부, 설치 Core의 독립 데모를 검증했다. [Dock API와 데모](DOCKING.md) · [P9-01 상세](ROADMAP_STATUS.md#p9-01)
- **P9-02 완료.** 독립 Media Editor는 6개 Dock 패널과 정수 프레임 타임라인을 제공한다. 10만 클립의 일괄 편집·구간 조회를 대조하고, 숨긴 Win32 창의 패널 조작·픽셀·레이아웃 저장과 설치 Core 소비자를 확인했다. [실행과 계약](MEDIA_EDITOR.md) · [P9-02 상세](ROADMAP_STATUS.md#p9-02)
- **P9-03 완료.** Media Editor의 `--video`가 Media Foundation H.264와 고정 SDK의 D3D12 텍스처를 연결한다. WARP·GTX 1660 SUPER에서 역순 프레임 회수, 분리 표면과 종료까지 검증했다. [실행과 검증](MEDIA_EDITOR.md#p9-03-실제-비디오-preview) · [P9-03 상세](ROADMAP_STATUS.md#p9-03)
- **P9-04 완료.** 독립 Game Editor는 공유 씬 모델, 5개 Dock 패널, 8,194개 엔티티의 가상 계층과 2D Scene을 제공한다. 숨긴 Win32 창에서 속성·자산·계층 갱신, 분리 Inspector DPI 변경, 개정과 배치 복원을 검증했다. [실행과 계약](GAME_EDITOR.md) · [P9-04 상세](ROADMAP_STATUS.md#p9-04)
- **P9-05 완료.** Node Graph의 10,000개 노드·19,800개 연결 중 가시 영역 조회를 대조했다. SDK의 RGBA8/D32 Viewport와 Win32 씬 카메라·피킹·독립 Graph 입력, 리사이즈·분리·재도킹을 WARP·GTX에서 검증했다. [실행과 계약](GAME_EDITOR.md#p9-05-node-graph와-3d-viewport) · [P9-05 상세](ROADMAP_STATUS.md#p9-05)
- **P9-06 진행중 — 물리 GPU 환경 대기.** 반복 workload와 메모리·유휴 계측, 불투명 Viewport 직접 합성, 표면 retirement 및 HWND 재사용을 추가했다. 최종 WARP validation 60+20초는 양쪽 통과. GTX 1660 SUPER validation에서는 양쪽 추세 실패, SDK 단독 400회 텍스처 생성·해제도 +122.00 MiB(검증 off +0.00 MiB)를 재현했다. 검증 조건을 낮추지 말고 SDK/validation/driver 원인 검토 후 300+20초 물리 GPU 본 수용을 재개한다. [계측과 원인 분리](EDITOR_INTEGRATION.md) · [로드맵](ROADMAP_STATUS.md#p9-06-active)

- **P9-06 후속 (Viewport reuse 검증).** 12개·명목 64MiB opt-in cache를 활성화했다. GTX validation-on 고정 surface 300+20초 두 편집기, 합계 2,285회·788,876,026픽셀 통과. 원래 surface-churn은 다시 기준 초과 중단됐고 독립 swapchain resize가 validation-on +161.99 MiB를 재현했다. P9-06은 진행중이며 SDK pin과 원래 기준을 유지한다. [재사용과 surface 결과](EDITOR_VIEWPORT_REUSE.md)

- **P10-01 진행중 — Windows 기준선 확보.** GTX와 Intel UHD 770 모두 반복 native resize 분리 진단에서 메모리 증가를 재현해 P9-06 원래 수용을 보존했다. 독립 Windows 제품 baseline은 실제 Settings/Media/Game correctness 6개, 18라운드 4,080 Present·254,084,880픽셀을 확인했다. CPU 단계·GPU 합성 pass·완료 대기·cycle wall·메모리 분포 및 픽셀 지문을 보존한다. 전체 플랫폼/제품 gate 완료와 별개다. [제품 기준선](PRODUCT_BASELINE.md)

- **P10-02 진행중 — 현재 포커스.** 첫 후보 `Options::reuse_composition_targets`(한 extent, 3 RGBA16Float, 명목 64MiB)를 WARP/GTX 4쌍씩 A/B 검증 후 `adopt_opt_in` 채택했다. GTX recording P50 53.50~55.11%·CPU P50 38.07~39.57% 개선, 추가 native 3.19MiB, 같은 참조/카운터. Media/Game no-op 대조. 기존 기본 동작과 SDK pin 유지. [비교](COMPOSITION_TARGET_REUSE.md)

- **P10-02 두 번째 후보 — 진행중.** `Options::reuse_upload_buffers`는 fence 완료 슬롯만 재사용(기본 false, 16개/16MiB), busy는 신규 할당, 기록/제출 실패 시 예약 삭제. Settings·Game opt-in 채택, Media 핸들 검사 미완료. Settings GTX upload P50 96.70~96.92%·CPU P50 14.08~16.82% 개선. 본 비교 완료 20쌍·9,280 Present·550,732,480픽셀, 실패 보존. ASan 12/12·설치 6/6·Release 115/116(GXML IR timeout; 독립 1/1 통과, 원 실패 유지). 다음: Media fresh GDI/USER 핸들 검사 원인 분리 및 독립 command-list 후보. [상세](UPLOAD_BUFFER_REUSE.md)

- **P10-02 Media GUI handle 분리 진단 — 진행중.** 실제 GDI/USER receipt, strict mismatch·현재 프로세스 HWND inventory, opt-in 단계 trace 및 별도 decode-only 대조를 구현했다. 제품 8건 중 6건 USER drift(GDI·관측 HWND 불변), decoder-only 1/2건 USER 4→3, 두 건 모두 worker join 후 시작 전 2개 복귀. 특정 native 객체와 GTX +1 원인은 미확정; 기존 gate/Media 채택 보류 유지. 다음 독립 후보 command-list. [진단](MEDIA_GUI_HANDLE_DIAGNOSTIC.md)

- **P10-02 세 번째 후보 — 평가 완료(미채택), ID 진행중.** `Options::reuse_command_lists`(기본 false, 1개, fence 완료 reset/타이밍 보호/resize purge/recovery). 실제 WARP/GTX 16쌍·7,680 Present·423,905,280픽셀, Settings steady 개선에도 popup/WARP 기준 미달, Game GTX record/CPU 43.79/34.06% 개선에도 WARP 전체 process CPU +23.57% 상한 초과. Media 짧은 diagnostic만; 이전 실패 보존. Release 118/118·설치 6/6·ASan 14/14 통과. 다음 독립 batching·layout/cache. [비교](COMMAND_LIST_REUSE.md)

- **P10-02 완료 — 최적화 평가 범위.** 6개 후보·본 68쌍·28,480 Present·1,869,787,840픽셀. 마지막 batching 미채택, prepared geometry Settings만 opt-in 채택(prepare 97.75~98.28%, CPU 10.63~13.88% 개선), Game geometry 및 Settings layout 미채택. 실제 채택 조합 smoke·전체 Release 120/120·ASan 16/16·설치 6/6. Media USER gate/타 플랫폼·G9/G10은 별도 미완료. 다음 관리 ID P10-03 착수대기. [완료 판정](P10_02_COMPLETION.md)

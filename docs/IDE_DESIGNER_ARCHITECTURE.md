# GraphicsUI Native Framework / IDE / Designer 아키텍처

2026-11-27 설계 기준선. 구현·실기 결과는 [작업 등록부](DEVELOPMENT_TASKS.json)에서 관리한다. 기존 [감사](FRAMEWORK_EXPANSION_AUDIT.md)와 [Core API](CORE_API.md)의 실제 제품 계약을 확장하되 이름만으로 새 모듈을 만들지 않는다.

## 1. 제품 경계와 의존성

C++23, Native Windows D3D12 / Linux Vulkan / macOS Metal, GraphicsSDK only GPU API. Core는 OS/GPU 독립. 제품은 ImGui·Qt·Electron·Chromium을 링크하거나 필요로 하지 않는다. 기존 VS Code 도구는 선택 개발 클라이언트로 유지한다. SDK의 backend 공개 API를 사용하며 별도 native GPU 구현을 우회 추가하지 않는다.

```mermaid
graph TD
  IDE[Native IDE executable] --> Designer[Designer view + engine]
  IDE --> Editor[Editor control]
  IDE --> Services[Language / build / debug services]
  IDE --> Platform[Platform / application host]
  Designer --> Documents[Document / authoring model]
  Designer --> Controls[Controls extension]
  Designer --> Platform
  Editor --> Text[Text model / layout]
  Editor --> Controls
  Services --> Documents
  Documents --> Core[GraphicsUI::Core]
  Controls --> Core
  Text --> Core
  Platform --> Controls
  Platform --> Rendering[GraphicsUI::SdkRenderer]
  Rendering --> Core
  Rendering --> SDK[GraphicsSDK::Core]
  Game[GameRuntime] --> Documents
  Game --> Controls
  Game --> Rendering
  Compiler[GXML GCSS compiler / independent tools] -. validated versioned IR .-> Documents
```

화살표는 소비→선행 의존. Core → IDE/Designer/Platform/SDK 화살표 없음. Platform의 portable host contract는 Core가 소비하는 데이터·callback으로 정의하며 native OS 구현은 선택 모듈에 둔다. 실제 renderer의 외부 gfx 타입은 SDK 전용 공개 header에서만 노출할 수 있다. 독립 Core 설치에 SDK 패키지 탐색이 생기지 않아야 한다.

| 개념 모듈 | 실제 대상/승격 경계 (제안 명칭) | 독립 확인 |
|---|---|---|
| Core | 기존 GraphicsUI::Core, state/tree/input/layout/display/style와 소형 값 타입·기본 control 유지 | SDK/OS 미포함 compile, headless tests |
| Rendering | 기존 GraphicsUI::SdkRenderer 유지; SDK frame context, texture registry, device generation, surface/backend | Core-only 및 외부 GraphicsSDK target 소비, GPU exact pixels |
| Platform | GraphicsUI::Platform 선택 target, OS 별 native windows/input/DPI/clipboard/IME/a11y | host fake, OS fixture, 실제 session |
| Controls | GraphicsUI::Controls: Core에서 이미 공개한 타입 유지, 확장 UI만 분리; 실제 필요시 Core 내부 구조를 후속 ADR에서 결정 | menu/selection/dock/graph/view public consumer |
| Text | GraphicsUI::Text, large-document model, text metrics contract, backend 선택; font 라이선스 고지 | Unicode corpus/large buffer, shaping/IME matrix |
| Documents | 기존 Core DocumentSession/IR API 유지, GraphicsUI::Documents로 독립 확장 가능한 편집 모델·host adapter | roundtrip/schema/rollback/mixed authoring |
| GXML/GCSS | 기존 Python compiler/registry/AOT/LSP build tools; runtime은 C++ Documents | 0.2/0.3 corpus, compile incremental, install AOT no Python runtime dependency |
| Editor | GraphicsUI::Editor reusable multiline control, language-neutral token/diagnostic spans | in-memory editor and external project |
| Designer | GraphicsUI::Designer reusable transactions/projection, Native view는 별도 consumer | no IDE includes; source roundtrip & actual render preview |
| LanguageServices | protocol/process adapters for clangd, GXML LSP; build/debug adapters Tooling layer, no UI dependency | fake server/process, installed actual tool |
| GameRuntime | GraphicsUI::GameRuntime data-only restricted runtime | standalone consumer budgets |
| IDE | 별도 executable/consumer. Core에 프로젝트/솔루션/Git/디버거 개념 없음 | product running on native host |

실제 CMake target 이름/소스 분리는 작업별 public API review와 independent build 뒤 확정한다. 새 명칭은 현재 존재/링크된 것으로 간주하지 않는다.

## 2. P11 GPU/호스트 계약

- SDK source 선택: 기존 verified pin 기본 보존; 새 explicit external-target mode는 선행 `GraphicsSDK::Core`를 사용하고 snapshot/add_subdirectory를 호출하지 않는다. 두 선택 동시 활성/누락/지원되지 않는 version/capability는 configure 또는 명시적 runtime error. 설치 optional component는 동일 package target 공유. 서로 다른 SDK revision을 한 프로세스에 링크하거나 native pointer를 임의 cast하지 않는다.
- 내부 소유 (existing) 및 borrowed device/context 분리. Host가 backend/device identity/generation, queue 및 frame target, 크기/format/content state를 제공. UI는 정해진 record/submit owner 계약에 따라 command list 생성 또는 제공된 recorder에 기록한다. 기본은 host submit 모드의 명확한 fence handoff, independent submit 모드는 SDK가 지원하는 동일 queue contract가 있을 때만 선택. host queue·device·swapchain을 파괴/resize/present하지 않는다.
- P11-02 현재 구현은 UI가 자체 command list를 기록하고 host가 동기 single-use `HostSubmission`을 호출하거나 명시적으로 UI-direct submit을 선택한다. 동일 Device의 기본 graphics queue만 지원하며 native fence를 그대로 반환한다. 타깃/texture, 사용자 supplied recorder, multi-queue 및 surface 공유는 후속 지원 범위를 별도 검증한다. [계약](P11_EXTERNAL_DEVICE_CONTEXT.md).
- UI draw resources와 external borrowed textures는 submit batch가 완료 fence까지 보유; handle은 generation+registry identity. 다른 device/generation/queue owner, null target, invalid extent/UV, stale frame은 side effect 전에 거부. 취소/submit 실패는 published state와 보유 자원을 롤백. device lost에서는 retire 또는 host notification 후 새 context로 명시 재등록; owned route만 자체 recreate 가능.
- P11-03: Core 논리 DrawImage와 same-device RGBA8 image registry 및 일반 external target 제출을 구현했다. UI는 host texture를 직접 샘플링하고 target 전체를 clear/compose한다. 기존 target load/preserve는 후속. [계약](P11_EXTERNAL_IMAGE_TARGET.md).
- P11-04: D3D12 GPU host scene texture와 host-acquired RGBA8 swapchain buffer를 동일 graphics queue에서 연결하고 실제 fence를 반환한다. Host만 acquire/present/resize/destroy하며, UI가 borrowed command list를 보관하지 않는다. [계약과 검증](P11_D3D12_EXTERNAL_SURFACE.md).
- P11-05 차단(부분 구현·검증 완료): 동일 renderer의 Vulkan backend, offline validated SPIR-V로 Windows GTX owned/borrowed GPU와 Linux isolated lavapipe/Xvfb XCB native BGRA8 경로를 실행했다. Linux 선택형 PangoFT2 grayscale glyph는 software oracle 368,640 exact pixels 통과. Linux physical 및 공통 host 실기와 portable color glyph/편집은 별도. [구현과 제약](P11_VULKAN_RENDERER.md) · [Linux glyph](P11_LINUX_GLYPH_PROVIDER.md).
- Core DrawImage는 불변 논리 ID+source UV+destination rect+tint/clip; backend registry가 gfx texture/view와 sample synchronization resolve. CPU copy/readback을 표시 경로에 넣지 않고 zero-copy 조건(동일 device, 호환 usage, format/state)만 수용. 샘플러·알파·색 공간·premultiplication contract를 테스트한다. 미지원은 error; Mock은 명시적 선택이며 GPU 성공으로 집계 금지.
- 독립 surface별 size/DPI/swapchain generation/fence/dirty state. resize는 UI 순서와 SDK ownership 동기화, 최소화/zero-size stop, 복구 시 reference pixel/old ticket reject. P9-06 핵심 실기: 실제 surface churn 300초 active+20 idle; GTX/Intel 실패 재현을 업스트림과 분리한 뒤 원래 gate를 충족한다. 고정 surface 대체 금지.
- P11-12 공통 Host portable 계약: `ApplicationHost`의 generation형 창과 독립 Core tree/dispatcher, canonical key·DPI/focus/capture/scroll·IME token·clipboard, 실제 숨김 Win32 메시지 fixture. [계약 및 검증](P11_APPLICATION_HOST.md).
- P11-13 완료: 실제 Win32 Settings 제품은 shared ApplicationHost와 창별 tree/dispatcher를 사용하고 canonical input·DPI/focus/capture·IMM32/UTF-16·clipboard를 연결한다. WARP/GTX validation-on 및 원래 IME, 표면, UIA, 개발도구, Core/ASan 회귀 통과. [제품 연결](P11_WIN32_SETTINGS_HOST.md).
- P11-14 완료: 선택형 Linux X11Host는 실제 Xlib event queue/shared XCB native surface, XKB key/scroll/grab/focus·local XIM UTF-8 commit 및 bounded clipboard. private Xvfb actual events/147 assertions, stable software Vulkan BGRA8 34,560 exact pixels. 외부 IME inline preedit/Wayland 및 AppKit·physical Linux는 후속 수용. [Linux native Host](P11_LINUX_X11_HOST.md).
- P11-15 완료: Linux XIM callback-style XIC와 실제 외부 XIM transport fixture에서 START/DRAW/CARET/DONE/COMMIT, UTF-8 offset·증분 preview와 실제 TextInput undo/redo, focus-bound stale commit 거부. private Xvfb protocol 33/local 148, Release·ASan 3/3씩, stable Vulkan 20/20. 실제 다국어 IME/candidate geometry 및 AppKit/Wayland 실기는 남음. [Linux 외부 XIM](P11_LINUX_XIM_INLINE.md).
- P11-16 완료: Linux X11 XIM callback-style XIC에 logical caret baseline·DPI 및 signed client spot 전달, 중복 제거·focus/target/lifetime 거부. actual server 8/8 exact receipts, external 65/local 149, Release/ASan 3/3, O3 대상 10/10·O2 전체 20/20 (초기 O3 unchanged Settings GCC13 ICE 보존). 실제 후보 UI/feedback/AppKit/Wayland는 후속. [XIM spot](P11_LINUX_XIM_SPOT.md).
- P11-17 완료: 공통 UTF-8 feedback span 및 grapheme projection, 실제 XIM mixed/동일 문자열 restyle/neutral 교체, Settings 강조/underlines. native external 77 / Core56, headless rect3, WARP styled 193 pixels validation 0, O2 stable21/21·ASan5/5, 설치 각1/1. **P11-18 차단** (libX11 no-string wire feedback 손실; 실패 보존). AppKit/actual IME 별도. [IME style](P11_IME_FEEDBACK_STYLE.md).
- 공통 host: canonical logical key, pointer/capture/scroll, text composition vs commit, clipboard read/write, monotonic time, focus traversal 및 OS semantics mapping, DPI/logical-to-physical conversion. Windows Win32, Linux native window protocol/IME bridge, macOS AppKit; GTK4의 기존 실험을 제품 Qt/GTK runtime 강제 요소로 만들지 않는다. 지원 Linux display server 조합은 실제 검증 후 명시한다.

## 3. Controls / Text / GXML

컨트롤은 상태·layout·render·OS bridge를 분리한다. overlay z-order와 input priority는 popup/modal stack과 포커스 복원 계약으로 결정한다. 범용 drag payload는 type/schema/operation/source generation, 파일 드롭은 host가 소유하는 검증된 경로/handle; 취소 및 stale source/drop target 검증. DockModel은 host detach/re-dock controller와 통신하고 저장 파일 버전, 창 위치/모니터 사라짐 및 DPI 복원 검증. stable-key multi-select의 anchor/primary와 hidden-key 정책, viewport virtualization 및 property transaction을 공유한다. NodeGraph는 example에서 모델/파괴/geometry를 분리해 외부 작성 API로 검증한다.

Text document 버전과 view selection/caret/scroll state를 분리. Flat, gap/rope/piece-table 후보를 동일 edit traces(1/10/100MiB, Unicode·random/sequential/undo, memory)로 검증하고 선택 근거 기록. **P13-01 완료:** Windows/Linux 72/72 runs·43,776 samples·8,801,605,888 exact bytes, coalescing-vector Piece Table 선정(통합 score 1.0807). [실측과 한계](P13_DOCUMENT_BUFFER_STUDY.md). P13-02에서 제품 version/index/undo 및 장기 조각 탐색·add-storage 계약을 검증한다. UTF-8 저장 및 grapheme logic, UTF-16 LSP 위치와 content-version 변환; visual bidi cluster와 editing boundary 구분. 가시 줄+overscan만 shaping/render, line index/update 및 fold/search/cursors/undo batch 단위. font fallback·raster는 DirectWrite 기존 기준과 portable shaping 후보/HarfBuzz·FreeType 및 OS backend 비교; license/revision 및 한국어 fallback·복합 문자. 자동완성·진단·breakpoint·syntax span은 revision-tagged DTO. Tree-sitter는 후보, 언어 서비스와 control은 분리한다.

GXML/GCSS 기존 registry, schema, IR validation source map을 단일 타입 정의로 유지. 새 컨트롤은 native C++와 language registry가 동일 property/slot 검증을 공유하며 backward compatibility corpus 실행. 사용자 component 및 component/control template, resource dictionary, design token, styles, event/command binding, responsive layout는 현재 지원 schema 범위를 명시하고 확장한다. DocumentSession이 기존 root 또는 host subtree에 mount 가능하도록 parent ownership/ID/StateStore/dispatcher를 연결하되 자체 host mode 보존. host focus/caret/selection/IME/clipboard/wheel API는 현재 세대와 문서 개정으로 보호. Hot reload는 parse/validate/compile→candidate→UI-thread commit, stable identity compatible state만 이동, 실패시 기존 정상 tree/IR 유지. release AOT는 source+schema+flags+dependency hash를 manifest에 기록하고 변경된 출력만 갱신; existing C++/IR/Bytecode/Hybrid 후보에 대한 P5-09 근거 재사용하고 최종 패키징은 P19에서 확정한다.

## 4. IDE 제품 명세 및 경쟁 참고

기능 흐름을 참고하며 기존 제품의 외관, 소스, 브랜드·아이콘을 재현하지 않는다. GraphicsUI 고유의 레이아웃과 스타일을 만든다.

| 참고 제품/공식 문서 | 참고할 흐름 | GraphicsUI의 결정/차이 |
|---|---|---|
| [Microsoft Visual Studio](https://learn.microsoft.com/en-us/visualstudio/get-started/visual-studio-ide?view=vs-2022) | 통합 개발·빌드·디버그·테스트·배포, 소스 관리 | Native shell→tool adapters, 자체 compiler/debugger 필수 아님 |
| [Qt Creator](https://doc.qt.io/qtcreator/creator-overview.html) | 여러 플랫폼, project/build system 분리, UI design과 code-workflow | CMake Presets/File API 기반 프로젝트 모델, GraphicsUI GPU runtime만 사용 |
| [WPF/XAML Designer](https://learn.microsoft.com/en-us/visualstudio/xaml-tools/xaml-designer?view=vs-2022) | 선언형 문서의 시각적 편집·진단 | GXML/GCSS 및 C++ mixed, 동일 Core/IR로 native runtime preview |
| [clangd 기능](https://clangd.llvm.org/features) | C++ completion, diagnostic, navigation | compile_commands.json/LSP 연결 후보 우선, offline fake와 실제 tool 대조; 자체 언어 서버 비용 비교 |

경쟁 기능 조사이지 성능 우열 또는 전체 기능 동등성을 입증한 것이 아니다.

**MVP** P15-01/02: 시작 화면, 최근/새 CMake 프로젝트, 독립 Dock shell, explorer, 문서 탭, save/dirty, Output 및 종료 복구. P16-01/02 Designer 엔진/Canvas prototype은 P14 공통 문서 뒤 P15 shell과 병행 가능; 두 작업은 독립 executable/contract로 검증 후 연결한다. **확장** P15-03~10: C++/GXML/GCSS editor, completion/diagnostics, 검색·symbol/definition, CMake configure/build configuration/AOT/run + cancel, output/error list, console/terminal, Git status/diff/stage with user action, Debug Adapter Protocol candidate integration (breakpoint/watch/call stack), CPU/GPU/memory profiler, templates 및 component package/extension manifests, 설정 및 layout 저장, localization/accessibility. 프로젝트 열기만으로 명령이나 extension 실행 금지; 도구·작업 경로와 argv를 검사하고 실행 상태/취소/종료/진단을 명확히 표시. Git destructive operation은 사용자 명시 동작을 요구한다.

IDE workspace는 project/model inventory, document buffer manager, command routing, tool session/progress, UI views로 분리한다. CMake configure 실패와 tool missing은 IDE 충돌이 아닌 diagnostics. Language worker 결과는 문서 버전·workspace session에 맞을 때만 반영. IDE 시작부터 자체 target을 build/run하고 dirty editor와 외부 파일 변경을 보호해야 한다. Debugger adapters 및 shell은 사용자에게 실행 컨텍스트를 밝히고 프로세스 연결/해제 수명을 테스트한다.

## 5. Visual Designer 제품 명세

독립 Designer engine이 (source buffer revision, schema, selection, transaction history, validation) 소유. Native view는 Canvas, Toolbox, hierarchy/property grid, design/source split. Apply는 AST/source span 기반 최소 패치; GXML/GCSS 양쪽 revision 확인, 기존 주석·공백과 미편집 영역 보존, undo/redo 단일 transaction. 충돌 시 후보 폐기/재조회, text와 design을 각각 다른 true source로 저장하지 않는다. 기존 `gxml_designer.py` patch·LSP 기능을 프로토콜/호스트에 재사용하거나 동등성 확인 뒤 공유 라이브러리로 승격한다.

배치 drag/drop, 다중 선택/move/resize/snap/grid/alignment, Flex/Grid/Stack/Anchor 중 실제 지원 schema만 노출. property/style/theme(디자인 토큰, GCSS), component/control template, copy/paste, binding, event/command의 유효 타입·위치 검증. 해상도/DPI/theme preview와 실제 runtime app preview를 구분 (rendered Core vs 실제 app host). runtime preview는 별도 process/host context, 오류·time-out·close를 isolation; 미승인 프로젝트 native 코드의 자동 실행 금지. live preview/hot reload는 마지막 정상 frame과 오류 위치, dirty file/selection/panel/zoom 복원. Designer가 IDE의 시작/설정 화면 중 적합한 화면을 실제 GXML/GCSS로 제작해 build, diff, modify, hot reload, runtime screenshot와 작업시간/오류 복구를 기록한다. 시각 편집을 기존 VS Code와 따로 구현해 언어 규칙이 분기되지 않도록 공통 schema 및 roundtrip corpus를 공유한다.

## 6. Game Runtime, 성능, 안정화

GameRuntime은 data-only validated GXML/IR, capability table과 host event/asset registry를 사용한다. native code 직접 실행 및 파일·네트워크 직접 접근 기본 거부; node/input/texture bytes/메모리/시간/이벤트 큐 제한을 적용하고 reject 후 상태 보존. screen-space HUD, world-space transform/depth/occlusion, gamepad focus, input capture/game share, resolution/aspect, 외부 game target 합성은 일반 consumer API다. Sandbox 특정 타입 없이 테스트한다. 경량 package 및 feature capabilities 기록.

P18은 IDE+Designer+GameRuntime+기존 Settings/Media/Game 실제 workload 완성 후 측정. 후보별 이전/이후 동일 경로, 장치, driver, validation, compiler/optimization, 화면·event trace·warmup, shader, surface churn 및 소비자 target pin. CPU update/layout/record/submit/wait와 GPU timestamp 별도, P50/95/99·1% low·input latency·RAM/VRAM·usage·draw/upload/alloc·startup/idle/hot reload/AOT. GPU timestamp unavailable 등은 null. image/reference state 정확성 선행; 기존 P10-02 strict USER/handle/memory/quality gate 완화 금지. 평균 FPS만으로 채택 안 함, 신규 후보는 opt-in/rollback 및 미채택 결과 보존. [기준선](PRODUCT_BASELINE.md) [P10-02 판정](P10_02_COMPLETION.md).

## 7. 테스트/출시 매트릭스

| 환경 | 자동 | 실제·수용 |
|---|---|---|
| 공통 SDK 없는 Core | Windows MSVC/Linux GCC·Clang/macOS Clang, Release/ASan 가능한 구성, public consumer install; invalid input/rollback/generation/roundtrip | 사용자/전경 연구 조건 별도 |
| Windows D3D12 | WARP+hardware, validation, exact RGBA, external target/texture, resize and lost | 물리 GPU, 실제 창/DPI/multi-window/IME 3 언어/스크린리더/파일 drop |
| Linux Vulkan | software/reference 따로 기록; validation, exact RGBA, external target, surface ownership | 실제 GPU/native compositor, 다중 모니터·IME/접근성 실기 |
| macOS Metal | compile/headless·offscreen/hosted 장치 distinct; API validation, pixels/target | 물리 Metal device, 실제 AppKit surfaces, IME/a11y 실기 |
| IDE/Designer | fake tool sessions, actual installed CMake/clangd/LSP/DAP when present, editor corpus, roundtrip, build/run self UI | 화면 상호작용, drag/layout, DPI/theme transform, actual runtime preview, keyboard/screen reader |
| Game/통합 | resource budget, rejection tests, pixels/soak/exit cleanup, cross-package install | 실제 game frame target, pad, latency/idle/physical surfaces 300+20초 |

각 작업은 configure/build/toolchain, test name/count, command, log path, expected vs actual, commit, platform/backend/adapter, timestamp를 새 evidence 경로로 기록한다. CI workspace/hosted/runtime/physical pass를 별개 열로 기록하며 미실행/결측/실패에서 완료로 승격하지 않는다. release train은 public ABI semver/deprecation, exported dependencies/notice, clean external SDK consumer, platform installer 및 migration, accessibility/keyboard, 실기 matrix, strict soak과 remaining required defects check를 거친다.

## 8. 위험·지속 관리

| 위험 | 우선/담당 | 검증·완화 |
|---|---|---|
| SDK 다른 revision·중복 링크 / stale fence | P11/GraphicsUI 및 필요 시 SDK upstream | explicit mode, external target consumer link, owner checks·old generation rejection |
| physical surface memory growth | P11-09, P18-08 / backend owner | independent isolated SDK trace, 원래 gate 및 실패 데이터 |
| Core의 IDE/Sandbox 침투 | 각 module owner | CMake graph/public header independent tests; consumer API |
| 언어/compiler/Designer 데이터 분기 | P14/P16 | 단일 registry/version/source patch, compatibility and conflict cases |
| large text latency/font variation | P13/P18 | 후보 벤치마크, reference clusters, actual locale font tests |
| tool process/extension trust, runtime UI resource abuse | P15/P17 | explicit trust/capability budgets, timeout/cancel and no implicit native code |
| 환경/CI 제한 | P19 | local/headless과 실제 hardware 분리, blocked reason/owner 명시, release gate 유지 |
| 성능 기준 cherry-pick/API premature freeze | P18/P19 | paired same conditions, failed candidate retention, stable release only after integration |

작업 상태와 선행/검증은 [정본](DEVELOPMENT_TASKS.json)에서 편집하고 `tools/development_roadmap.py --write`로 생성 문서를 갱신, `--check`로 일치/그래프 검증한다.

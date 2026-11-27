# GraphicsUI 확장 개발 로드맵 — P11~P19

**자동 생성:** `docs/DEVELOPMENT_TASKS.json` · `tools/development_roadmap.py --write`.
기준일: 2026-11-27 · [상태 대시보드](DEVELOPMENT_STATUS.md) · [P0~P10 이력](ROADMAP.md)

설계가 곧 구현 완료는 아니다. 선행 대기와 물리/외부 차단을 구분하며 증거가 없으면 완료하지 않는다.
`▶`는 실제 진행중 항목에만 붙인다. 다음 우선 항목은 대시보드에서 확인한다.

[소스·GUI-UP 감사](FRAMEWORK_EXPANSION_AUDIT.md) · [Native IDE/Designer 설계](IDE_DESIGNER_ARCHITECTURE.md)

## P11 — GPU Rendering Foundation Expansion

| ID | 현재 상태 | 상세 상태/차단 조건 | 범위 | 선행 작업 | 완료 기준 | 테스트 | 증거 |
|---|---|---|---|---|---|---|---|
| **P11-00** Core 진단 경고 정리 | 완료 | GUI-UP-13 수정; 새 Release Core 및 관련 4/4 회귀 통과. | layout.cpp의 nodiscard 반환 무시를 명시적으로 처리하고 기존 오류·trace 보존 | P8-02 | C4834 없이 새 Release Core 빌드, 오류 진단/배치 회귀 동작 유지 | MSVC /W4; core_layout_contracts, core_inspector_contracts, core_layout_debugger_contracts, core_binding_inspector_contracts | [P11_BASELINE_VERIFICATION.md](P11_BASELINE_VERIFICATION.md) |
| **P11-01** 외부 GraphicsSDK target 계약 | 완료 | Windows Release: 최신 및 stable SDK source/installed 단일 target·fingerprint 일치, 각각 negative 11/11, 최신 Mock/WARP 4/4·32픽셀 exact, stable 회귀 CTest 8/8, 독립 Core 설치 1/1. 외부 Device 공유/3 OS 제품 수용 별도. | 기존 verified pin 기본과 명시 외부 GraphicsSDK::Core 모드, single SDK/revision ABI 검증 | P11-00, P5-01 | 외부 target만 소비, missing/dual/invalid mode 거부, pin 경로 및 SDK 없는 Core 유지 | 독립 CMake consumer configure/link/run; negative configurations; link graph 검사 | [P11_EXTERNAL_SDK_TARGET.md](P11_EXTERNAL_SDK_TARGET.md) · [../benchmarks/results/phase11/2026-11-27/external-sdk-target-01/manifest.json](../benchmarks/results/phase11/2026-11-27/external-sdk-target-01/manifest.json) |
| **P11-02** Device/queue/command/fence 공유 | 미진행(착수 가능) | 다음 우선 실행. 외부 SDK target 계약 완료; borrowed Device/queue/command/fence 수명 구현·검증 착수 전. | owned/borrowed context, recording/submit owner, generation·fence·batch 수명 | P11-01, P5-06 | host 자원 비파괴, stale/foreign fence/queue/device 거부, 실패 rollback 및 completed batch retire | SDK public context fixture, multi in-flight·cancel/submit fail·destroy deterministic tests | 미확보 |
| **P11-03** DrawImage·외부 Texture/Target | 미진행(선행 대기) | 신규 범위 미구현·미검증; 선행 및 환경 조건 충족 후 착수. 미완료 선행: P11-02. | Core 논리 texture handle, UV/tint/clip/alpha, SDK texture resolver, zero-copy shared target | P11-02, P5-03 | Core OS/GPU 독립, texture state·generation 검증, 동일 device zero-copy 및 수명 유지 | Mock command tests, exact pixel oracle, foreign/stale/invalid UV/format cases | 미확보 |
| **P11-04** D3D12 외부 GPU 경로 | 미진행(선행 대기) | 신규 범위 미구현·미검증; 선행 및 환경 조건 충족 후 착수. 미완료 선행: P11-03. | 기존 D3D12 shader/batching·swapchain API를 borrowed target 및 SDK texture 합성에 연결 | P11-03 | WARP/물리 D3D12 전체 픽셀, 실제 external render target 동작·validation 및 수명 확인 | D3D12 hardware+WARP shared-device consumer; validation and readback | 미확보 |
| **P11-05** Vulkan 제품 렌더러 | 미진행(선행 대기) | 신규 범위 미구현·미검증; 선행 및 환경 조건 충족 후 착수. 미완료 선행: P11-03. 환경/차단: Linux Vulkan 실제 실행 환경 필요 (가용성 확인 후 자동/실기 검증). | 동일 display list, glyph/texture, pipeline/scissor, borrowed context Vulkan | P11-03 | 실제 Vulkan 장치에서 동일 oracle, surface/validation·texture/queue ownership 검증; Mock 불허 | Linux Vulkan software 격리 및 physical device validation color/clip/alpha/readback | 미확보 |
| **P11-06** Metal 제품 렌더러 | 미진행(선행 대기) | 신규 범위 미구현·미검증; 선행 및 환경 조건 충족 후 착수. 미완료 선행: P11-03. 환경/차단: macOS Metal 실제 물리 장치 필요 (가용성 확인 후 실제 실행). | 동일 display list, glyph/texture, borrowed context 및 Metal target | P11-03 | 실제 Metal 장치에서 동일 oracle, external texture 및 fence 수명·presentation | macOS Metal physical runtime and API validation; offscreen/onscreen captures | 미확보 |
| **P11-07** 다중 Surface/Swapchain | 미진행(선행 대기) | 신규 범위 미구현·미검증; 선행 및 환경 조건 충족 후 착수. 미완료 선행: P11-04, P11-05, P11-06, P11-11. | 독립 target/session generation, resize/zero extent/minimize/DPI 및 multi in-flight | P11-04, P11-05, P11-06, P11-11 | 동시 창별 state·present·resize 독립, 오래된 티켓 거부, 종료 후 live resources 0 | 각 backend 2개 창·서로 다른 DPI·반복 resize, 실제 화면 | 미확보 |
| **P11-08** Device lost/재연결 | 미진행(선행 대기) | 신규 범위 미구현·미검증; 선행 및 환경 조건 충족 후 착수. 미완료 선행: P11-04, P11-05, P11-06. | 외부 host 통지 및 context 교체, 내부 owned 복구, asset re-registration | P11-04, P11-05, P11-06 | old generation 재사용 거부, host device 임의 destroy 금지, 복구 픽셀·수명 일치 | platform-supported fault injection/actual loss 구분; release/ASan cleanup | 미확보 |
| **P11-09** 실제 surface churn 메모리 원인/수용 | 차단 | 원래 물리 GPU 수용 실패 유지; 독립 원인 분석 가능하나 수용 증거 미충족. 미완료 선행: P11-04. 환경/차단: 원래 physical full-churn 증거 미충족. GTX validation-on 및 Intel UHD 770 독립 resize 메모리 증가; GraphicsSDK/driver 분리 조사 및 실제 장치 gate 필요. | P9-06 재현·SDK/driver 원인 분리, 필요 upstream issue·수정 후 원래 Media/Game gate | P11-04, P5-06, P9-05 | 각 앱 물리 GPU validation-on full-churn 300초+20초 idle; 기존 memory/handle/pixel/idle 기준 모두 통과 | 독립 SDK resize 400회 비교, original run_editor_soak strict; GTX/Intel failed receipts 유지 | [EDITOR_INTEGRATION.md](EDITOR_INTEGRATION.md) · [EDITOR_VIEWPORT_REUSE.md](EDITOR_VIEWPORT_REUSE.md) |
| **P11-10** 외부 SDK 통합 소비자 | 미진행(선행 대기) | 신규 범위 미구현·미검증; 선행 및 환경 조건 충족 후 착수. 미완료 선행: P11-07, P11-08. | 독립 CMake 외부 앱이 renderer·scene·UI를 동일 SDK로 사용; Sandbox 의존 금지 | P11-07, P11-08 | Windows/Linux/macOS physical backend single-target/device 및 actual external viewport | clean external consumer build/run and link audit; pixel/fence/resize | 미확보 |
| **P11-11** 공통 Application Host 기반 | 미진행(착수 가능) | 신규 범위 미구현·미검증; 선행 및 환경 조건 충족 후 착수. | canonical key/IME/clipboard/DPI/window/pointer/scroll/focus contract, native host adapter | P11-00, P4-04, P7-02 | Core에 OS type 없음, 기존 key compatibility 및 host lifecycle, 각 OS native window/IME protocol fixture | fake host, Win32/Linux native/AppKit integration and input trace; real IME P19-05 | 미확보 |

## P12 — Advanced UI Controls

| ID | 현재 상태 | 상세 상태/차단 조건 | 범위 | 선행 작업 | 완료 기준 | 테스트 | 증거 |
|---|---|---|---|---|---|---|---|
| **P12-01** 메뉴와 overlay foundation | 미진행(선행 대기) | 신규 범위 미구현·미검증; 선행 및 환경 조건 충족 후 착수. 미완료 선행: P11-11. | MenuBar/MenuItem/ContextMenu/Popup, route priority and keyboard/focus stack | P11-11, P6-03 | outside click·Esc·submenu·shortcuts·focus restore와 topmost 일관 | headless input sequence, clipped nested menu pixel oracle | 미확보 |
| **P12-02** Toolbar/StatusBar/Ribbon | 미진행(선행 대기) | 신규 범위 미구현·미검증; 선행 및 환경 조건 충족 후 착수. 미완료 선행: P12-01. | command bindings, enabled/checked/label/shortcut, overflow responsive | P12-01 | 세 controls 공개 API, shared command state, 좁은 창 overflow 및 keyboard | standalone C++ consumer and snapshot, command actions/disabled | 미확보 |
| **P12-03** Modal/Dialog/Tooltip | 미진행(선행 대기) | 신규 범위 미구현·미검증; 선행 및 환경 조건 충족 후 착수. 미완료 선행: P12-01. | dialog result/cancel, modality, tooltip delay and anchor placement | P12-01 | 입력 차단·Esc·focus restore, tooltip noninteractive, callback 수명 | nested overlays, time-driven tooltip and actual native host dialog | 미확보 |
| **P12-04** 범용 Drag & Drop | 미진행(선행 대기) | 신규 범위 미구현·미검증; 선행 및 환경 조건 충족 후 착수. 미완료 선행: P11-11. | typed payload, hit test, drop/cancel, visual session, keyboard alternative | P11-11, P4-04 | source/target generation, payload type reject, cross-panel move/copy/cancel | headless stale/invalid targets, move/drag interaction replay | 미확보 |
| **P12-05** Docking workspace/독립 창/DPI/OS drop | 미진행(선행 대기) | 신규 범위 미구현·미검증; 선행 및 환경 조건 충족 후 착수. 미완료 선행: P12-04, P11-11. | 기존 DockModel, public window controller, cross-monitor docking, OS 파일 drop | P12-04, P11-11, P9-01 | 분리/재도킹과 versioned restore, DPI/좌표, native file drop 및 cancel 각 OS | fake topology, real multi-monitor/dynamic DPI/OS external drag and clipboard | 미확보 |
| **P12-06** List/Tree/DataGrid 다중 선택 | 미진행(선행 대기) | 신규 범위 미구현·미검증; 선행 및 환경 조건 충족 후 착수. 미완료 선행: P11-11. | stable-key range/add/remove, sorting/filtering/anchor/hidden selection policy | P6-05, P11-11 | 100k rows 다중 선택과 재정렬/삭제, focus and atomic selection change | headless randomized oracle + external consumer; keyboard/scroll trace | 미확보 |
| **P12-07** PropertyGrid·편집 transaction | 미진행(선행 대기) | 신규 범위 미구현·미검증; 선행 및 환경 조건 충족 후 착수. 미완료 선행: P12-06. | typed properties, validators, multi selection mixed value, undo/redo | P12-06, P6-03 | invalid write keeps last state; atomic multi-update and undo, public APIs | typed model fixture and native inspector sample | 미확보 |
| **P12-08** Splitter/TabControl | 미진행(선행 대기) | 신규 범위 미구현·미검증; 선행 및 환경 조건 충족 후 착수. 미완료 선행: P12-01. | resizable panes, keyboard navigation, tab selection/order/close/dirty | P12-01, P9-01 | constraint, focus, close refusal, stable identity and persistence | headless constraints/pointer keyboard + native resize screenshots | 미확보 |
| **P12-09** NodeGraph 공개 라이브러리 | 미진행(선행 대기) | 신규 범위 미구현·미검증; 선행 및 환경 조건 충족 후 착수. 미완료 선행: P12-04. | 게임 예제 graph model/view 재사용; ports/edges/hit/zoom/pan/selection | P12-04, P6-05, P9-05 | 10k nodes/19,800 edges baseline 보존, 외부 앱에서 domain-independent API | same graph workload and external CMake consumer, invalid dangling ports | 미확보 |
| **P12-10** Canvas/Scroll/가상화 | 미진행(선행 대기) | 신규 범위 미구현·미검증; 선행 및 환경 조건 충족 후 착수. 미완료 선행: P12-06, P12-08. | viewport transforms, large lists/tree/grid/canvas realization and clipping | P12-06, P12-08 | 100k rows bounded visible+overscan, transform and selection stable; no hidden materialization | scale workload 10k/100k, scroll edge/pixel/hit oracle | 미확보 |
| **P12-11** 공개 Control semantic 통합 | 미진행(선행 대기) | 신규 범위 미구현·미검증; 선행 및 환경 조건 충족 후 착수. 미완료 선행: P12-02, P12-03, P12-05, P12-07, P12-09, P12-10. | P12 controls 키보드, action roles, focus·names and accessible tree contract | P12-02, P12-03, P12-05, P12-07, P12-09, P12-10 | all extended controls public consumer, semantic snapshot·actual keyboard interaction | standalone installed/build-tree control gallery; automated semantic tests; actual OS AT P19-05 | 미확보 |

## P13 — Text and Code Editing Engine

| ID | 현재 상태 | 상세 상태/차단 조건 | 범위 | 선행 작업 | 완료 기준 | 테스트 | 증거 |
|---|---|---|---|---|---|---|---|
| **P13-01** 대용량 문서 자료구조 비교 | 미진행(착수 가능) | 신규 범위 미구현·미검증; 선행 및 환경 조건 충족 후 착수. | flat/gap/rope/piece table, edit/read/undo/memory, Unicode document traces | P7-01, P7-02 | 동일 1/10/100MiB 자료·편집 결과 및 P50/95/99, memory, 측정으로 선택 | repeat benchmark with fixed seeds and exact text oracle, failed candidates | 미확보 |
| **P13-02** 버전형 TextDocument/line index | 미진행(선행 대기) | 신규 범위 미구현·미검증; 선행 및 환경 조건 충족 후 착수. 미완료 선행: P13-01. | 선정 구조, UTF-8 grapheme/line index, snapshot·edits·undo groups | P13-01 | random edits match reference, stale revision reject, rollback, bounded history | property-based Unicode edit/index tests, memory accounting | 미확보 |
| **P13-03** 다중 줄 Editor control | 미진행(선행 대기) | 신규 범위 미구현·미검증; 선행 및 환경 조건 충족 후 착수. 미완료 선행: P13-02, P12-10, P11-11. | caret/selection, viewport overscan, line numbers, scroll, clipboard | P13-02, P12-10, P11-11 | 대량 문서 visible-only layout, selection/paste/IME contract and focus | 100MiB buffer, edit/caret pixel/clip tests, external consumer | 미확보 |
| **P13-04** 다중 커서/검색/치환/접기 | 미진행(선행 대기) | 신규 범위 미구현·미검증; 선행 및 환경 조건 충족 후 착수. 미완료 선행: P13-03. | multi-caret selections, search/replace all, indentation and undo/redo/fold | P13-03 | overlap deterministic, folded ranges/line index stable, atomic undo/redo | multi-edit/search fixtures, random edit differential tests | 미확보 |
| **P13-05** Syntax parsing 후보/색상 spans | 미진행(선행 대기) | 신규 범위 미구현·미검증; 선행 및 환경 조건 충족 후 착수. 미완료 선행: P13-02. | Tree-sitter 및 직접 lexical 후보 비교; incremental dirty lines; language-neutral spans | P13-02 | 동일 C++/GXML/GCSS corpus, partial edits correctness/time/memory and selected license | parse benchmark incremental/reference/error cases, stale syntax span rejected | 미확보 |
| **P13-06** portable shaping/raster/font fallback | 미진행(선행 대기) | 신규 범위 미구현·미검증; 선행 및 환경 조건 충족 후 착수. 미완료 선행: P13-03, P11-11. | DirectWrite 유지·portable candidate, Linux/macOS text generation, Unicode/bidi/한국어 IME | P13-03, P11-11, P7-01 | font fallback·complex scripts·cluster/IME/caret/pixel 비교 세 backend, license notes | official Unicode fixtures, per-platform shaping captures; actual IME P19-05 | 미확보 |
| **P13-07** LSP/clangd vs own language service | 미진행(선행 대기) | 신규 범위 미구현·미검증; 선행 및 환경 조건 충족 후 착수. 미완료 선행: P13-02. | existing GXML LSP, C++ clangd/own comparison, versioned diagnostics/completion/navigation | P13-02, P8-07 | protocol correctness, stale replies ignored, cancellation, decision based on features/latency/maintenance | fake LSP transcripts, real installed clangd/GXML server, C++ project navigation | 미확보 |
| **P13-08** 코드 편집기 통합 | 미진행(선행 대기) | 신규 범위 미구현·미검증; 선행 및 환경 조건 충족 후 착수. 미완료 선행: P13-04, P13-05, P13-06, P13-07, P12-01. | syntax, fold, diagnostics underline, breakpoint markers, completion popup, accessibility | P13-04, P13-05, P13-06, P13-07, P12-01 | C++/GXML/GCSS independent editor control, decorations no document mutation, actual keyboard/IME | standalone Editor app, large edit traces, semantic tree, native text capture | 미확보 |

## P14 — GXML / GCSS Framework Expansion

| ID | 현재 상태 | 상세 상태/차단 조건 | 범위 | 선행 작업 | 완료 기준 | 테스트 | 증거 |
|---|---|---|---|---|---|---|---|
| **P14-01** GXML/GCSS control schema 확장 | 미진행(선행 대기) | 신규 범위 미구현·미검증; 선행 및 환경 조건 충족 후 착수. 미완료 선행: P12-11. | P12 advanced control mapping properties/slots/validation; C++/GXML parity | P12-11, P4-08, P4-09 | 공유 등록부·지원 범위·기존 문서 호환, 동일 state/display | schema corpus + invalid properties and direct C++ vs compiled frames | 미확보 |
| **P14-02** Custom component/templates/resources | 미진행(선행 대기) | 신규 범위 미구현·미검증; 선행 및 환경 조건 충족 후 착수. 미완료 선행: P14-01. | component/control templates, resource dictionary, GCSS tokens/themes | P14-01 | scope/type/cycle detection and correct override, generation/rollback | roundtrip schema/reference fixture and theme snapshots | 미확보 |
| **P14-03** DocumentSession host mount | 미진행(선행 대기) | 신규 범위 미구현·미검증; 선행 및 환경 조건 충족 후 착수. 미완료 선행: P14-01, P11-11. | 외부 host tree/dispatcher/state, C++ Builder 혼합 mount 및 기존 독립 모드 | P14-01, P11-11, P4-09 | 동일 tree identity·UI thread lifecycle, unmount/capture/snapshot rollback | mixed C++/GXML host tests, nested mounts/missing target/old session | 미확보 |
| **P14-04** DocumentSession input/portability | 미진행(선행 대기) | 신규 범위 미구현·미검증; 선행 및 환경 조건 충족 후 착수. 미완료 선행: P14-03, P13-03. | focus query/moveFocus, caret/selection/IME preedit, actual clipboard, wheel/scroll | P14-03, P13-03 | host actual callbacks nonempty, paste/scroll/focus and stale edit guard, C++/GXML parity | input fixture and standalone native mixed host example | 미확보 |
| **P14-05** Binding/event/command/responsive layout | 미진행(선행 대기) | 신규 범위 미구현·미검증; 선행 및 환경 조건 충족 후 착수. 미완료 선행: P14-02, P14-03. | typed data, command/event maps, breakpoint width and supported layout/Anchor extension decision | P14-02, P14-03, P6-01 | invalid binding rollback, cycle/unknown command diagnostics, actual supported Flex/Grid/Stack/Anchor | same model and direct C++/GXML responsive layouts | 미확보 |
| **P14-06** transactional Hot Reload | 미진행(선행 대기) | 신규 범위 미구현·미검증; 선행 및 환경 조건 충족 후 착수. 미완료 선행: P14-04, P14-05. | versioned parse/compile candidate; stable ID/state, atomic swap/last good frame | P14-04, P14-05, P8-08 | valid edit live and invalid edit diagnostic preserves prior frame/state | multi-file stale candidate, invalid→fix, IME/focus/state retention fixture | 미확보 |
| **P14-07** 증분 GXML/GCSS AOT·호환 | 미진행(선행 대기) | 신규 범위 미구현·미검증; 선행 및 환경 조건 충족 후 착수. 미완료 선행: P14-06. | 기존 AOT 4경로·content cache, dependency/source map, Release deployment candidate | P14-06, P5-09 | clean/rebuild/no-op/style/schema/import cases, deterministic outputs & old corpus decode | independent CMake AOT example, timestamp/hash, 4 candidate behavior comparison | 미확보 |
| **P14-08** 언어 서버/소스맵 통합 | 미진행(선행 대기) | 신규 범위 미구현·미검증; 선행 및 환경 조건 충족 후 착수. 미완료 선행: P14-07, P13-07. | shared schema and source positions, language server versioning, IDE-independent API | P14-07, P13-07 | GXML/GCSS UTF-16 location/diagnostic/completion/definition, VS Code compatibility | existing gxml LSP/Designer tests and actual editor buffer transcripts | 미확보 |

## P15 — GraphicsUI Native IDE

| ID | 현재 상태 | 상세 상태/차단 조건 | 범위 | 선행 작업 | 완료 기준 | 테스트 | 증거 |
|---|---|---|---|---|---|---|---|
| **P15-01** Native IDE MVP Shell | 미진행(선행 대기) | 신규 범위 미구현·미검증; 선행 및 환경 조건 충족 후 착수. 미완료 선행: P11-04, P11-11, P12-01, P12-08. | original Native UI, start/recent/workspace shell, dock/tool panels, save/exit | P11-04, P11-11, P12-01, P12-08 | minimal Windows real shell, public Controls consumption, no web/Qt/ImGui runtime; Linux/macOS after real backend | external-style app build, start/menu/dock/close screenshots and dependency audit | 미확보 |
| **P15-02** 프로젝트/솔루션 탐색·문서 탭 | 미진행(선행 대기) | 신규 범위 미구현·미검증; 선행 및 환경 조건 충족 후 착수. 미완료 선행: P15-01, P12-06. | new project wizard, CMake project model, explorer/file tabs/dirty save/restore | P15-01, P12-06 | open/new/reopen project, multiple UTF-8 docs, refused save and unsaved close | temporary CMake workspace integration with UI interaction trace | 미확보 |
| **P15-03** IDE Code Editor | 미진행(선행 대기) | 신규 범위 미구현·미검증; 선행 및 환경 조건 충족 후 착수. 미완료 선행: P15-02, P13-08, P14-08. | C++/GXML/GCSS editor, completion/diagnostics and source navigation | P15-02, P13-08, P14-08 | three languages edit/save, actual service result local position and error links | real clangd/GXML tools and fake transcripts, large file edits | 미확보 |
| **P15-04** 전체 프로젝트 검색/심볼 | 미진행(선행 대기) | 신규 범위 미구현·미검증; 선행 및 환경 조건 충족 후 착수. 미완료 선행: P15-03. | filesystem indexing, search and replace, symbols and go to definition | P15-03 | cancel/change race safe, generated/excluded paths declared, results versioned | synthetic workspace exact hits/failures, actual C++ symbols | 미확보 |
| **P15-05** Build configuration/CMake/AOT/run | 미진행(선행 대기) | 신규 범위 미구현·미검증; 선행 및 환경 조건 충족 후 착수. 미완료 선행: P15-02, P14-07. | CMake Presets/File API, configure/build/execute, cancel and Output/Error List | P15-02, P14-07 | actual sample debug/release and AOT build/run, failures structured; no auto execution on open | clean generated project configure/build/run, compiler error source map and cancel | 미확보 |
| **P15-06** Console/Terminal/Git | 미진행(선행 대기) | 신규 범위 미구현·미검증; 선행 및 환경 조건 충족 후 착수. 미완료 선행: P15-05. | terminal process lifecycle, Output, Git status/diff/stage/commit via explicit UI | P15-05 | Unicode console, exit/cancel, no silent Git mutations; status accurate | fixture process and disposable local repository, tool missing/error cases | 미확보 |
| **P15-07** Debugger/DAP adapter | 미진행(선행 대기) | 신규 범위 미구현·미검증; 선행 및 환경 조건 충족 후 착수. 미완료 선행: P15-03, P15-05. | candidate debugger and DAP, breakpoint/watch/call stack, process ownership | P15-03, P15-05 | debug real small executable, breakpoint/stack/watch/terminate; supports explicit user run | fake DAP lifecycle + installed adapter actual target, cancellation | 미확보 |
| **P15-08** CPU/GPU/Memory Profiler 통합 | 미진행(선행 대기) | 신규 범위 미구현·미검증; 선행 및 환경 조건 충족 후 착수. 미완료 선행: P15-05. | P8-04 profiling and process CPU/memory, wait/GPU timestamp distinction | P15-05, P8-04 | known workload metrics show provenance, unavailable GPU fields null, instrumentation overhead | actual Settings/IDE workload with profiling on/off and time samples | 미확보 |
| **P15-09** 템플릿/확장·컴포넌트 패키지 | 미진행(선행 대기) | 신규 범위 미구현·미검증; 선행 및 환경 조건 충족 후 착수. 미완료 선행: P15-05, P14-08. | manifest, compatibility, package discovery, trust/installation and project templates | P15-05, P14-08 | offline template creation, explicit extension activation and version failure, no implicit native code | disposable profile package fixtures and external generated project build | 미확보 |
| **P15-10** IDE workspace 완성/3 OS 수용 | 미진행(선행 대기) | 신규 범위 미구현·미검증; 선행 및 환경 조건 충족 후 착수. 미완료 선행: P15-04, P15-06, P15-07, P15-08, P15-09, P12-05, P11-10. | layout settings, detach/redock, localization, keyboard/semantics, previous functions integrated | P15-04, P15-06, P15-07, P15-08, P15-09, P12-05, P11-10 | actual 3 OS IDE build/edit/debug/run, save layout recovery, supported locales | real platform product interaction and screenshots, persisted damaged state | 미확보 |

## P16 — GraphicsUI Visual Designer

| ID | 현재 상태 | 상세 상태/차단 조건 | 범위 | 선행 작업 | 완료 기준 | 테스트 | 증거 |
|---|---|---|---|---|---|---|---|
| **P16-01** 재사용 Designer engine | 미진행(선행 대기) | 신규 범위 미구현·미검증; 선행 및 환경 조건 충족 후 착수. 미완료 선행: P14-02, P14-06. | versioned document/source patch, selection/transactions, existing tools/gxml_designer reuse | P14-02, P14-06, P8-08 | GXML/GCSS roundtrip minimal edit, stale/invalid rollback; engine no IDE dependency | existing VS Code patch corpus plus independent engine consumer | 미확보 |
| **P16-02** Native Designer Canvas MVP | 미진행(선행 대기) | 신규 범위 미구현·미검증; 선행 및 환경 조건 충족 후 착수. 미완료 선행: P16-01, P12-07, P12-10, P11-04. | Canvas/Toolbox/Component Tree/Property panel with shared Core/IR preview | P16-01, P12-07, P12-10, P11-04 | actual native independent sample select/edit/preview, source IDs correct and last good retained | native sample screenshot, headless source/selection oracle | 미확보 |
| **P16-03** 배치 DnD/move/resize/multi-select | 미진행(선행 대기) | 신규 범위 미구현·미검증; 선행 및 환경 조건 충족 후 착수. 미완료 선행: P16-02, P12-04. | grid/snap/alignment, layout-vs-absolute semantics, toolbox drop | P16-02, P12-04 | valid Flex/Grid/Stack/Anchor rules only; selection and geometry stable, undoable changes | drag scenarios across layout/resize/DPI, source diffs and runtime pixel | 미확보 |
| **P16-04** 편집 명령/템플릿·복사 | 미진행(선행 대기) | 신규 범위 미구현·미검증; 선행 및 환경 조건 충족 후 착수. 미완료 선행: P16-03, P14-02. | copy/paste, undo/redo, custom component/control template, structural edits | P16-03, P14-02 | clone IDs/references safe, single atomic transaction, state source roundtrip | nested document structural tests, undo/redo and invalid copy | 미확보 |
| **P16-05** Property/GCSS/Theme/Binding editor | 미진행(선행 대기) | 신규 범위 미구현·미검증; 선행 및 환경 조건 충족 후 착수. 미완료 선행: P16-02, P14-05. | design tokens, style inspector, typed binding/event/command, bidirectional editing | P16-02, P14-05 | source ↔ properties single canonical buffer, type validation, last good frame | property/style source edit differential fixtures, undo/diagnostics | 미확보 |
| **P16-06** Design/Source Split View | 미진행(선행 대기) | 신규 범위 미구현·미검증; 선행 및 환경 조건 충족 후 착수. 미완료 선행: P16-04, P16-05, P15-03. | GXML/GCSS source/editor integration and focus/selection mapping | P16-04, P16-05, P15-03 | text/design concurrent versions reject stale, selection navigation and exact untouched source preserved | two buffer race, bidirectional edit/undo and diagnostic interaction | 미확보 |
| **P16-07** 해상도/DPI/theme/runtime Preview | 미진행(선행 대기) | 신규 범위 미구현·미검증; 선행 및 환경 조건 충족 후 착수. 미완료 선행: P16-06, P14-06, P11-10. | responsive matrix and actual isolated app preview, live reload, cancel/runtime error | P16-06, P14-06, P11-10 | actual host pixels for resolutions/DPI/dark/light and runtime, preview failure keeps last valid | 3 backend capture, actual app process, malformed source/timeout/cancel | 미확보 |
| **P16-08** Designer 상태 저장/복구·IDE 연동 | 미진행(선행 대기) | 신규 범위 미구현·미검증; 선행 및 환경 조건 충족 후 착수. 미완료 선행: P16-07, P15-10. | selection/zoom/panel state, dirty document and restore, reusable engine public consumer | P16-07, P15-10 | restart restore and damaged state handling, independent Designer engine and IDE tab | external engine consumer build, actual edit/close/reopen workflow | 미확보 |
| **P16-09** IDE 자체 화면 Designer 제작 | 미진행(선행 대기) | 신규 범위 미구현·미검증; 선행 및 환경 조건 충족 후 착수. 미완료 선행: P16-08, P14-07. | 자체 시작 또는 설정 화면 GXML/GCSS로 만들고 AOT/hot reload, 생산성 검증 | P16-08, P14-07 | 실제 IDE runtime UI에서 제작·수정·build/run/preview cycle, 시간과 실패 기록 | measured edit trace, source diff/reference screenshots and no new runtime dependency | 미확보 |

## P17 — Game Runtime UI

| ID | 현재 상태 | 상세 상태/차단 조건 | 범위 | 선행 작업 | 완료 기준 | 테스트 | 증거 |
|---|---|---|---|---|---|---|---|
| **P17-01** 게임 runtime data-only contract | 미진행(선행 대기) | 신규 범위 미구현·미검증; 선행 및 환경 조건 충족 후 착수. 미완료 선행: P14-07. | GXML/IR restricted registry, capability whitelist, host asset/events, no native code/file/network | P14-07, P9-05 | unsupported capabilities explicit reject, no implicit external effects, valid data mounts | negative capability fixtures and standalone host sample | 미확보 |
| **P17-02** 사용자 UI 예산/제한 | 미진행(선행 대기) | 신규 범위 미구현·미검증; 선행 및 환경 조건 충족 후 착수. 미완료 선행: P17-01. | node/texture bytes/memory/CPU/event count/queue limits and rollback | P17-01 | boundary quotas deterministic, oversized document/events reject with existing state unchanged | synthetic limit tests, capacity/latency samples and cleanup | 미확보 |
| **P17-03** Screen-space HUD 및 aspect | 미진행(선행 대기) | 신규 범위 미구현·미검증; 선행 및 환경 조건 충족 후 착수. 미완료 선행: P17-01, P14-05. | responsive HUD, resolution/aspect scaling, anchors and safe area | P17-01, P14-05 | same game model HUD correct on resolutions and aspect, no hidden capture | headless layout and actual GPU pixel at multires | 미확보 |
| **P17-04** World-space UI/외부 game target | 미진행(선행 대기) | 신규 범위 미구현·미검증; 선행 및 환경 조건 충족 후 착수. 미완료 선행: P17-03, P11-10. | world transform/depth/occlusion/picking, zero-copy blended UI | P17-03, P11-10 | same-device target integration and depth/reference pixels, lifetime/capture correct | real D3D12/Vulkan/Metal external scene sample | 미확보 |
| **P17-05** Gamepad navigation / input ownership | 미진행(선행 대기) | 신규 범위 미구현·미검증; 선행 및 환경 조건 충족 후 착수. 미완료 선행: P17-03, P11-11. | logical gamepad keys, focus graph, game vs GUI capture and cancellation | P17-03, P11-11 | keyboard/gamepad independent, focus/selection and no stuck input on close | fake pad sequence and actual hardware gamepad input | 미확보 |
| **P17-06** 경량 GameRuntime 배포 경로 | 미진행(선행 대기) | 신규 범위 미구현·미검증; 선행 및 환경 조건 충족 후 착수. 미완료 선행: P17-02, P17-04, P17-05. | standalone user UI host, data IR and selective feature modules, no IDE dependency | P17-02, P17-04, P17-05 | independent clean build/run; manifest includes limits/backend support actual | package dependency audit and game consumer integration | 미확보 |
| **P17-07** P9-07 게임 수용 검증 | 미진행(선행 대기) | 신규 범위 미구현·미검증; 선행 및 환경 조건 충족 후 착수. 미완료 선행: P17-06, P12-11, P13-06. | generic external project HUD/world/gamepad, GCSS Game/Native/Graphics support and policy | P17-06, P12-11, P13-06 | 원래 P9-07 조건과 GUI-UP-11 충족; Sandbox specific API 없음; 미지원 명시 | external consumer reference captures, actual pad/permissions/budgets/cleanup | 미확보 |

## P18 — Integrated Performance Optimization

| ID | 현재 상태 | 상세 상태/차단 조건 | 범위 | 선행 작업 | 완료 기준 | 테스트 | 증거 |
|---|---|---|---|---|---|---|---|
| **P18-01** 통합 성능 기준선 | 미진행(선행 대기) | 신규 범위 미구현·미검증; 선행 및 환경 조건 충족 후 착수. 미완료 선행: P15-10, P16-09, P17-07. | P10-01 Windows reference 유지, IDE/Designer/game/workload feature/driver trace and platform baseline | P15-10, P16-09, P17-07 | same environment corpus, correctness first, CPU/GPU P50/95/99/1% low latency RAM/VRAM + null policy | all target workloads repeated independent process; include original P10-01 runs | 미확보 |
| **P18-02** Startup/idle 최적화 | 미진행(선행 대기) | 신규 범위 미구현·미검증; 선행 및 환경 조건 충족 후 착수. 미완료 선행: P18-01. | startup stages, no unnecessary tick/present, instrumentation latency | P18-01 | paired startup/idle evidence, correctness, no new busy polling and original strict gates | repeated startup and 20s idle across product apps, before/after | 미확보 |
| **P18-03** Layout cache/dirty/incremental | 미진행(선행 대기) | 신규 범위 미구현·미검증; 선행 및 환경 조건 충족 후 착수. 미완료 선행: P18-01. | dirty region, cache invalidation, incremental layout and large component trees | P18-01 | reference full layout/image equals candidate including invalidation, data-supported adoption | layout/dirty synthetic + IDE/Designer product edit before/after | 미확보 |
| **P18-04** GPU batching/command reuse | 미진행(선행 대기) | 신규 범위 미구현·미검증; 선행 및 환경 조건 충족 후 착수. 미완료 선행: P18-01. | draw call, upload/record/submit cost and compatible queue ownership | P18-01 | identical pixels, old candidate rejects stay rejected unless newly measured strict pass | paired D3D12/Vulkan/Metal workload and validation, command/resource metrics | 미확보 |
| **P18-05** Upload/glyph/texture allocation | 미진행(선행 대기) | 신규 범위 미구현·미검증; 선행 및 환경 조건 충족 후 착수. 미완료 선행: P18-01. | upload staging, glyph atlas/texture cache, allocation/memory budgets | P18-01 | bounded cache, exact glyph/texture pixels, original handle/memory/idle gates | before/after editing/text/image workloads, eviction and in-flight lifetime tests | 미확보 |
| **P18-06** 대용량 문서/data view 성능 | 미진행(선행 대기) | 신규 범위 미구현·미검증; 선행 및 환경 조건 충족 후 착수. 미완료 선행: P18-01, P13-08. | large code edit and trees/data control virtualization, memory and p99 incremental | P18-01, P13-08 | reference content/layout and stable selection, latency/memory/visible item count measured | 1/10/100MiB docs, 100k data rows and large component tree paired | 미확보 |
| **P18-07** Hot Reload/AOT build 비용 | 미진행(선행 대기) | 신규 범위 미구현·미검증; 선행 및 환경 조건 충족 후 착수. 미완료 선행: P18-01, P14-07. | incremental compile/reload vs clean, source update correctness | P18-01, P14-07 | same outputs/cached artifacts, latency and CPU memory, invalid source preserves last good | repeated code/style/schema change and no-op/clean build | 미확보 |
| **P18-08** 통합 장시간 memory/latency | 미진행(선행 대기) | 신규 범위 미구현·미검증; 선행 및 환경 조건 충족 후 착수. 미완료 선행: P18-02, P18-03, P18-04, P18-05, P18-06, P18-07, P11-09. | physical GPU runtime physical churn, long IDE/Designer edits, Game/Media/Settings lifetime | P18-02, P18-03, P18-04, P18-05, P18-06, P18-07, P11-09 | original P9-06 300+20 full-churn and strict P10 gates, no regression and idle cleanup | real physical validation and release paired soak; retained failures and logs | 미확보 |
| **P18-09** 최종 후보 채택 판정 | 미진행(선행 대기) | 신규 범위 미구현·미검증; 선행 및 환경 조건 충족 후 착수. 미완료 선행: P18-08. | prior P10-02 preserve; all new optimizations separate opt-in/adopt/reject decisions | P18-08 | all paired results, reference pixels and strict gate decisions, no unmeasured speed claims | replay regression checks and manifest/result audit | 미확보 |

## P19 — Product Stabilization

| ID | 현재 상태 | 상세 상태/차단 조건 | 범위 | 선행 작업 | 완료 기준 | 테스트 | 증거 |
|---|---|---|---|---|---|---|---|
| **P19-01** 공개 API/ABI/SemVer 정책 | 미진행(선행 대기) | 신규 범위 미구현·미검증; 선행 및 환경 조건 충족 후 착수. 미완료 선행: P18-09. | module boundaries, compatibility, deprecation, version/license and SDK pin | P18-09 | document support, exported API inventory; compatibility probes and explicit breaking policy | header/ABI/link compatibility consumer and dependency/license audit | 미확보 |
| **P19-02** CMake install/find_package/SDK 패키지 | 미진행(선행 대기) | 신규 범위 미구현·미검증; 선행 및 환경 조건 충족 후 착수. 미완료 선행: P19-01. | Core-only, optional modules/adapter external SDK, GXML AOT/install, export dependency | P19-01 | clean installed and relocated components, missing dependencies rejected; one SDK, release no dev-only deps | 3 OS package install, clean independent CMake consumer with GXML AOT | 미확보 |
| **P19-03** 독립 외부 consumer 수용 | 미진행(선행 대기) | 신규 범위 미구현·미검증; 선행 및 환경 조건 충족 후 착수. 미완료 선행: P19-02, P11-10, P17-07. | Core/Controls/Text/Designer/GameRuntime/SdkRenderer external examples package | P19-02, P11-10, P17-07 | all promised entrypoints use installed targets, platform+dependency support accurate | build/run clean external per component and backend, no source paths | 미확보 |
| **P19-04** Windows/Linux/macOS CI matrix | 차단 | 확장 설계 커밋 5b623e8의 네 workflow/11 job이 결제 또는 지출 한도 문제로 미시작; 실제 CI 미검증. 미완료 선행: P19-02. 환경/차단: GitHub 계정 결제/지출 한도 해결 및 실제 CI 재실행이 필요하다. 최종 패키지 선행 조건도 별도 충족해야 한다. | build/headless/hosted/actual categories, dependency cache/pin/receipt | P19-02 | CI successful jobs or explicit blocked reason, no workflow existence as pass | actual workflow and logs, release/ASan available, cross platform matrix | [P11_BASELINE_VERIFICATION.md](P11_BASELINE_VERIFICATION.md) |
| **P19-05** 물리 GPU·IME·접근성·다중창 실기 | 미진행(선행 대기) | 신규 범위 미구현·미검증; 선행 및 환경 조건 충족 후 착수. 미완료 선행: P19-04, P11-07, P12-05, P13-06, P15-10. 환경/차단: 실제 3 OS/물리 GPU, 다중 모니터·IME·스크린리더·사용자 세션 필요; P7 실기 증거 재사용 시 실제 범위 검토. | all backend physical display, original P7-03/04/05/06 language/AT/DPI/clipboard/drop | P19-04, P11-07, P12-05, P13-06, P15-10 | actual devices, Korean/Japanese/Chinese IME, real AT, physical multi-monitor; unsupported explicit | physical D3D12/Vulkan/Metal + desktop input/AT receipt, no foreground without authorization | 미확보 |
| **P19-06** API reference/문서/tutorial/migration | 미진행(선행 대기) | 신규 범위 미구현·미검증; 선행 및 환경 조건 충족 후 착수. 미완료 선행: P19-01, P19-03. | support table, API docs, templates, GXML/GCSS migration, known issues | P19-01, P19-03 | clean novice tutorial builds/runs and accurate support/deprecation; offline docs | fresh project tutorials and source-link/command verification | 미확보 |
| **P19-07** IDE 설치 프로그램 및 배포 | 미진행(선행 대기) | 신규 범위 미구현·미검증; 선행 및 환경 조건 충족 후 착수. 미완료 선행: P19-02, P19-06. | native installer/uninstall/upgrade, SDK package, licenses/notice, offline templates | P19-02, P19-06 | supported OS clean install/run/upgrade/removal, artifact integrity and license/versions | clean machine install smoke, uninstall data boundaries, package integrity | 미확보 |
| **P19-08** 제품 release gate | 미진행(선행 대기) | 신규 범위 미구현·미검증; 선행 및 환경 조건 충족 후 착수. 미완료 선행: P19-03, P19-05, P19-07, P18-09. | all regression, physical, performance and policy gates; P10-07/08 and deployment/migration | P19-03, P19-05, P19-07, P18-09 | no unresolved mandatory defects/gates; historical failures retained and explicit release support decision | complete regression and long-run manifests, release checklist, actual artifact checksum | 미확보 |

## 요구사항 및 기존 작업 연결

| 요구사항 | 실행 작업 |
|---|---|
| GUI-UP-01 | P11-01, P11-02, P11-04, P11-05, P11-06, P11-10 |
| GUI-UP-02 | P11-03, P11-04, P11-05, P11-06 |
| GUI-UP-03 | P12-01, P12-02, P12-03 |
| GUI-UP-04 | P13-01, P13-02, P13-03, P13-04, P13-05, P13-06, P13-07, P13-08 |
| GUI-UP-05 | P12-04, P12-05 |
| GUI-UP-06 | P12-09 |
| GUI-UP-07 | P13-06, P19-05 |
| GUI-UP-08 | P11-11, P12-05 |
| GUI-UP-09 | P12-06 |
| GUI-UP-10 | P11-09 |
| GUI-UP-11 | P17-01, P17-02, P17-03, P17-04, P17-05, P17-06, P17-07 |
| GUI-UP-12 | P19-01, P19-02, P19-03, P19-07 |
| GUI-UP-13 | P11-00 |
| GUI-UP-14 | P14-03, P14-04 |

| 기존 ID | 기존 상태 | 신규 실행/검증 작업 |
|---|---|---|
| P9-06 | 진행중 | P11-09, P18-08 |
| P9-07 | 미진행 | P17-01, P17-02, P17-03, P17-04, P17-05, P17-06, P17-07 |
| P10-01 | 진행중 | P18-01, P18-09 |
| P10-02 | 완료 | P18-01, P18-09 |
| P10-03 | 미진행 | P19-04, P19-05 |
| P10-04 | 미진행 | P19-02, P19-03 |
| P10-05 | 미진행 | P19-01 |
| P10-06 | 미진행 | P19-06, P19-07 |
| P10-07 | 미진행 | P19-08 |
| P10-08 | 미진행 | P14-07, P19-02, P19-08 |
| P7-03 | 진행중 | P11-11, P13-06, P19-05 |
| P7-04 | 진행중 | P11-11, P13-06, P19-05 |
| P7-05 | 진행중 | P12-11, P19-05 |
| P7-06 | 진행중 | P12-05, P19-05 |

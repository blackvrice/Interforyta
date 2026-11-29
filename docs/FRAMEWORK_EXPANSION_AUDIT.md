# 프레임워크 확장 — 소스·요구사항 감사

기준: 2026-11-27, GraphicsUI `986fb3ba2cc000cb0f40f0a4ea9a5034f02093a2`, GraphicsSDK `95967d2e` (참고 checkout, 별도 사용자 변경 제외).
제품 어댑터의 실제 고정 SDK는 `9ae01bb7cd7d5dae23f1064b20ee6641e0117848`이다. Sandbox는 GitHub의 참고 브랜치에서 아래 네 파일을 읽었으며 실행·수정하지 않았다.
이 감사는 해당 revision의 소스와 과거 기록을 대조한 것으로, 모든 플랫폼을 이번에 새로 실행한 것이 아니다.

## 1. 현재 공개 제품과 실험 경계

| 영역 | 소스/계약 | 확인된 동작 | 확장 필요 |
|---|---|---|---|
| Core | `CMakeLists.txt`, `include/graphics-ui/core/`, `src/core/`, [CORE_API](CORE_API.md) | C++23 STATIC `GraphicsUI::Core`, UI 스레드 state/transaction, generation identity, input dispatch, layout Flex/Grid·cache, style, immutable display list | 호스트 계약, 포커스/IME/클립보드/접근성, 큰 문서 및 고급 UI |
| GPU | `cmake/GraphicsSDKDependency.cmake`, `include/graphics-ui/sdk/renderer.hpp`, `src/sdk/`, [SDK_RENDERER](SDK_RENDERER.md) | 선택 STATIC `GraphicsUI::SdkRenderer`, Core 공개/SDK 비공개 링크, D3D12+명시 Mock; Backend 열거에 Vulkan/Metal은 있지만 Route에 없음 | 외부 SDK target/장치·queue·fence·texture, native Vulkan/Metal 실제 실행, optional adapter 설치 |
| 렌더 명령 | `core/render.hpp` | FillRect·DrawText·LinearGradient·DropShadow, clip/order/visual effect | Core 독립 Image handle, UV/tint, sample state와 대상 수명 |
| 컨트롤 | `core/controls.hpp`, `scroll.hpp`, `data_views.hpp`, `docking.hpp` | Button, Toggle, Slider, ComboBox, TextInput, stable-key row selection, 10만 행 가시 범위, dock 모델 | 일반 menu hierarchy, range/multi-selection, public graph/property/workspace 및 OS bridge |
| 텍스트 | `core/text.hpp`, `text_input.hpp`, [TEXT_PIPELINE](TEXT_PIPELINE.md), [NATIVE_TEXT_INPUT](NATIVE_TEXT_INPUT.md) | Unicode 17, grapheme editing, DirectWrite glyph/fallback, GTK4/AppKit 격리 예제 | 대용량 multiline 편집, portable shaping/raster, 플랫폼 IME·a11y 실기 |
| 작성 | `tools/gxmlc.py`, `gxml_schema.py`, `gxml_core.py`, `gcss_core.py`, `gxml_ir.py`, `core/document.hpp`, `document_ir.hpp` | 등록된 0.2 공통 문서/GXML+GCSS와 C++ 직접 작성, 0.3 .guir·.guib·.guih·C++ AOT 후보 | 동일 registry 기반 고급 control, template/resource/binding/host mount, 증분 배포 |
| DocumentSession | `core/document.hpp`, `src/core/document.cpp`, [GXML_CORE_DOCUMENT](GXML_CORE_DOCUMENT.md) | 자체 tree/state/input, pointer/key/editText·find·layout/display; Core와 동일 컨트롤 | 호스트 tree mount, focus traversal·IME preedit·caret·scroll·clipboard 계약 |
| 개발 도구 | `tools/gxml_language.py`, `gxml_lsp.py`, `gxml_designer.py`, `editors/vscode/`, [GXML_DESIGNER](GXML_DESIGNER.md), [GXML_LANGUAGE_SERVICE](GXML_LANGUAGE_SERVICE.md) | 공통 컴파일러 기반 LSP, UTF-16→source span, versioned patch·undo·마지막 정상 preview. VS Code webview는 개발 도구 | Native IDE/Designer 소비자, 동일 엔진 재사용, GPU/실제 앱 preview |
| 제품 예제 | `examples/headless/`, `examples/docking/`, `examples/sdk/`, `examples/media-editor/`, `examples/game-editor/` | Windows 일반 UI·미디어·게임 도구, node graph/3D view는 게임 예제에 구현 | 독립 공개 모듈 추출, 실제 Linux/macOS 앱, IDE/Designer 자체 사용 |
| 패키지/CI | `CMakeLists.txt`, `.github/workflows/{core-contracts,gxml-contracts,native-text-input,sdk-adapter-contracts}.yml` | Core/Research 설치 export 및 독립 Core 예제, 워크플로 존재 | SdkRenderer와 신규 모듈 설치/export, 실제 실행 matrix/CI billing 문제 분리; workflow 존재≠통과 |
| 연구 | `GraphicsUI::Research`, `prototypes/`, `benchmarks/results/` | 비교 후보와 고정 snapshot, 실패·격리 사례 포함 | 제품 실행과 분리; Qt/ImGui/Slint/RmlUi 실험을 제품 의존성으로 만들지 않음 |

GraphicsSDK 공개 헤더에는 `gfx::Device`, `CommandQueue::submit`, `Fence`, `Texture`, `SwapChainDesc` 등 계약이 존재한다. 이 사실은 UI가 현재 최신 SDK와 ABI 호환됨을 의미하지 않는다. P11-01에서 실제 pin과 외부 소비자 SDK의 API·target·컴파일 정의 및 링크 단일성을 별도 검증한다. SDK 변경 필요 시 해당 저장소에 독립 upstream 요구사항을 기록하며 이 감사에서 SDK 소스를 변경하지 않는다.

## 2. Sandbox 참고 출처와 범위

브랜치 `refactor/graphics-ui-integration`에서 읽은 파일별 blob SHA (branch 이동과 독립된 관찰 지문):

| 파일 | blob SHA |
|---|---|
| [UPSTREAM_REQUIREMENTS.md](https://github.com/blackvrice/Sandbox/blob/refactor/graphics-ui-integration/docs/graphics-ui-refactor/UPSTREAM_REQUIREMENTS.md) | `8b6a45eedd6be83e5600f9cb888a926c3d1c89ff` |
| [ARCHITECTURE.md](https://github.com/blackvrice/Sandbox/blob/refactor/graphics-ui-integration/docs/graphics-ui-refactor/ARCHITECTURE.md) | `7856e09b5f59ab20e1e0926e51669cf78202fd60` |
| [FEATURE_MATRIX.md](https://github.com/blackvrice/Sandbox/blob/refactor/graphics-ui-integration/docs/graphics-ui-refactor/FEATURE_MATRIX.md) | `d0c18539b2fcaebb8db4b59470c2af0490e4d914` |
| [TASK_REGISTRY.md](https://github.com/blackvrice/Sandbox/blob/refactor/graphics-ui-integration/docs/graphics-ui-refactor/TASK_REGISTRY.md) | `792b2e7cd45ca4d51474609293aac793a36a0e7a` |

2026-11-26 기준 참고 문서에는 GraphicsUI `fa1e371`, SDK `95967d2e`, Sandbox master `0f97fbc` 사례가 기록되어 있다. Sandbox 등록부 81개 중 Done 27, Partial/QA 7, Blocked 21; 나머지는 다른 상태다. Studio 26개 화면 중 Home 하나만 완료로 기록되며 나머지 preview를 제품 전환 완료로 간주하지 않는다. uihost는 중립 Core를 소비하고 ImDrawList bridge는 과도기다. GraphicsUI는 Sandbox를 빌드/런타임 입력으로 삼지 않는다. S-01(호스트 다중 OS 창), S-02(씬 외부 렌더 타깃 제공), S-03(ini 마이그레이션), S-04(IME 이벤트 전달)은 소비자 소유다.

## 3. GUI-UP-01~14 조치

| ID | 현 구현 대비 차이 | 연결 ID (정본 등록부) | 소비자 검증/남은 조건 |
|---|---|---|---|
| GUI-UP-01 | SDK pin 전용, 기본 제품 renderer 자체 Device; Sandbox는 다른 SDK revision 사용 | P11-01,02,04,05,06,10 | single SDK, 동일 Device/queue/surface/target, 세 backend; UI-R1-10/11,R3-04,R4-01,R7-01,R10-02 unblock |
| GUI-UP-02 | DrawCommand에 Image 없음, viewport 전용 경로 | P11-03,04,05,06 | UV/tint/alpha/clip, consumer texture fence, R3-04/R4-01; SDK-05 연계 |
| GUI-UP-03 | ComboBox는 있지만 일반 메뉴/overlay/dialog 계약 없음 | P12-01,02,03 | keyboard/focus/outside click/topmost; UI-R2-04,R3-01,R3-11 |
| GUI-UP-04 | TextInput은 단일 값 편집; LSP는 별도 도구 | P13-01~08 | 대용량·multiline·syntax·fold·multi-caret·진단·breakpoint, consumer language service 독립; R5-01~05 |
| GUI-UP-05 | Win32 OLE 예제와 일부 내부 드롭; 범용 payload+OS bridge 미완 | P12-04,05 | 내부/외부 파일 drop, capture/cancel/DPI, R3-01,R3-10 |
| GUI-UP-06 | Graph는 Game Editor 예제에 국한 | P12-09 | 공개 node graph library, R3 trigger canvas |
| GUI-UP-07 | DirectWrite 제품 경로, portable 후보 연구 단계 | P13-06, P19-05 | shaping/raster·fallback·한국어/다국어; SDK-02, R1-10,R8-02/03 |
| GUI-UP-08 | 입력에 Win32 virtual-key 의존, host마다 메시지 변환 | P11-11, P12-05, P11-12, P11-13, P11-14, P11-15, P11-16, P11-17, P11-18 | canonical key/IME/clipboard/window/DPI, R1-03,R1-08 |
| GUI-UP-09 | List/Tree stable key 단일 선택 | P12-06 | range/add/remove, 정렬/필터/가시 범위, R3-02 |
| GUI-UP-10 | P9-06 실제 표면 resize 실패 | P11-09 | 원래 물리 GPU 300초+20초 수용, 실패 원인 SDK upstream 분리; R2-06,R4-05,R8-05 |
| GUI-UP-11 | P9-05 게임 에디터, P9-07 게임 runtime 미진행 | P17-01~07 | HUD/world/gamepad, 예산·기본 실행 권한 제한, R7 |
| GUI-UP-12 | Core 0.0.1 개발 export, adapter/product ABI 미확정 | P19-01,02,03,07 | stable/version/install/독립 소비자, P10-04/05 조건 |
| GUI-UP-13 | layout 오류 진단에서 nodiscard 반환 무시 | P11-00 | MSVC C4834 제거 및 동일 오류 진단 계약 회귀 |
| GUI-UP-14 | DocumentSession 자체 tree/input, host 계약 부족 | P14-03,04 | focus query/traversal, caret/IME/selection, clipboard/scroll, C++/GXML 혼합 mount; R2-02/R2-04/R6 |

등록부에는 range를 구체 ID 배열로 저장한다. 요구사항 대응은 해결을 약속하는 설계이지 완료 판정이 아니다. GUI-UP-10은 기존 실패를 그대로 추적하고 GUI-UP-13만 실제 빌드/테스트 결과로 판정한다.

## 4. 기존 단계 보존 및 연결

기존 105건의 상태(완료 85/진행중 13/미진행 7)를 그대로 이관한다. P10-02는 Windows 후보 평가로 완료: 6개 후보, 본 68쌍·28,480 Present·1,869,787,840픽셀; Settings composition/upload/geometry와 Game upload opt-in, 나머지 미채택/Media strict gate 실패. Release 120/120, ASan 16/16, 설치 6/6은 당시 실행 결과다. [완료 및 근거](P10_02_COMPLETION.md). P10-01의 Windows 18라운드/4,080 Present는 기준선으로 고정하고 다른 플랫폼 재현은 미완료다.

| 기존 ID | 신규 조건 실행 위치 | 기존 상태 유지 |
|---|---|---|
| P9-06 | P11-09 원래 full-churn gate, P18-08 통합 soak 재검증 | 진행중; 물리 resize 실패 |
| P9-07 | P17-01~07, 실제 플랫폼 보완 P19-05 | 미진행 |
| P10-01 | P18-01, P18-09 | 진행중; Windows 기준선 확보 |
| P10-02 | P18는 통합 후 신규 최적화 판정, P10-02 결과 재사용 | 완료; 범위 제한 |
| P10-03 | P19-04,05 | 미진행; platform CI/실기 |
| P10-04 | P19-02,03 | 미진행; 기존 Core 설치는 부분 충족 |
| P10-05 | P19-01 | 미진행; API/ABI/버전/라이선스 |
| P10-06 | P19-06,07 | 미진행; 실제 사용 문서/패키지 |
| P10-07 | P19-08 | 미진행; 최종 release gate |
| P10-08 | P14-07, P19-02,08 | 미진행; GXML 배포 교차 검증 |

P7-03/04/05/06의 실기 조건은 P11-11, P12-05, P13-06, P19-05에서 추적한다. P1 참여/전경 실험의 미완료 조건은 별도 이력으로 유지한다. 신규 ID의 수용 증거를 원래 ID의 원래 기준과 대조해 충족된 것만 완료하고, 두 번 동일 시험을 요구하지 않는다.

[상태 정본](DEVELOPMENT_TASKS.json) · [확장 작업표](EXTENSION_ROADMAP.md) · [진행 대시보드](DEVELOPMENT_STATUS.md) · [설계 명세](IDE_DESIGNER_ARCHITECTURE.md)

# GraphicsUI

GraphicsSDK를 GPU 기반으로 사용하는 독립 C++23 UI 프레임워크 연구·개발 프로젝트.

**P5-06 프레임 수명·리사이즈·장치 복구를 검증했습니다.** Windows D3D12에서 프레임 티켓을 펜스로 완료하고 숨긴 Win32 swapchain의 크기를 변경할 수 있습니다. 다음 작업은 실제 화면 표시와 외부 Viewport입니다. `GraphicsUI::Core` 0.0.1은 SDK 없이 설치하고 Hello World와 Settings 예제를 실행할 수 있습니다. [SDK 렌더 어댑터](docs/SDK_RENDERER.md) · [Core API와 빌드·설치](docs/CORE_API.md) · [Hello World·Settings 실행](docs/CORE_API.md#headless-examples)

설치된 Core로 버튼 상태와 배치를 검증하는 첫 예제를 만들 수 있습니다. [카운터 스냅샷 실습](docs/SNAPSHOT_LEARNING.md)

- **[개발 진행 대시보드](docs/DEVELOPMENT_STATUS.md)** — 기존/확장 전체 상태, 실제 작업·다음 우선 ID 및 차단 이유.
- **[P11~P19 Native Framework/IDE/Designer 로드맵](docs/EXTENSION_ROADMAP.md)** — 82개 확장 작업의 선행·범위·완료 기준·테스트 및 증거.
- [Native IDE/Designer 아키텍처](docs/IDE_DESIGNER_ARCHITECTURE.md) · [소스·GUI-UP-01~14 감사](docs/FRAMEWORK_EXPANSION_AUDIT.md) · [상태 정본](docs/DEVELOPMENT_TASKS.json).
- [기존 P0~P10 개발 로드맵](docs/ROADMAP.md) — 기존 작업과 품질 gate, 완료·실패 기록 보존.
- [원본 요구사항](docs/PROJECT_BRIEF.ko.md)
- [G2 판정과 재검증](docs/research/G2_REVIEW.md) · [Phase 3 독립 후보 비교·평가](docs/research/PHASE3_ASSESSMENT.md) · [설계 기준선과 G3 승인 조건](docs/PHASE3_DESIGN_BASELINE_DRAFT.md)
- [GXML·GCSS 언어 실험과 빌드](docs/research/GXML_PHASE3_REPORT.md) · [GXML 스키마](docs/GXML_SPEC.md) · [GCSS 규격](docs/GCSS_SPEC.md) · [개발 인수인계](docs/AI_HANDOFF.md)
- [Phase 0 연구 계획](docs/research/00-RESEARCH-PLAN.md), [공식 출처](docs/research/SOURCES.md)
- [Phase 0 준비 gate 완료 보고서](docs/research/PHASE0_REPORT.md) — JSON 기반 acceptance, 22개 도구 회귀 검사, SDK 내용 고정.
- [Phase 1 종합·G1 검토](docs/research/PHASE1_REPORT.md) — 확보한 실행 근거와 결측을 유지하고 독립 후보 실험에 착수.
- [P1-15 비교 결과와 설계 가설](docs/research/PHASE1_SYNTHESIS_REPORT.md) — 작성·진단과 런타임의 비교 범위, 네 가설의 지지 근거와 반례, 최종 종합 재개 조건.
- [P1-07 최초 설치·학습·구현 계측](docs/research/FIRST_IMPLEMENTATION_PROTOCOL.md) — 신규 카운터 과제, 최초 표시·상호작용·기능 완료 기록과 감사 절차.
- [P2-01 독립 후보 공통 계약](docs/research/AUTHORING_PROTOTYPES_REPORT.md) — 17단계 관찰·C++ 기록기와 독립 후보 비교 경계.
- [P2-02 C++ Builder 후보](docs/research/CPP_BUILDER_REPORT.md) — 자체 상태·수명·배치 엔진, 17단계 실제 실행 통과. headless CTest 14개/Python 144개 통과.
- [P2-03 독립 DSL 후보](docs/research/DECLARATIVE_DSL_REPORT.md) — parser·타입 진단·AST interpreter, 두 후보의 17단계 출력 일치. headless CTest 16개/Python 145개 통과.
- [P2-04 DSL AOT와 비용 pilot](docs/research/DSL_AOT_REPORT.md) — native C++ 생성·frontend 0회, AST/AOT 정확성 일치, 준비/과제 수행·메모리·빌드 관찰. CTest 19개/Python 155개 통과.
- [P2-04 증분 빌드·native 진단 연결](docs/research/DSL_INCREMENTAL_REPORT.md) — 원본을 보존한 38개 build·32개 recording, MSVC 오류의 DSL 위치 연결. CTest 20개/Python 164개 통과.
- [P2-12 컴포넌트 재사용·동일 변경 C1](docs/research/AUTHORING_COMPONENT_REPORT.md) — 타입 있는 DSL component, 세 경로의 기준17/변경18단계 일치. CTest 28개/Python 173개 통과.
- [P2-06/12 동적 목록·ID·수명](docs/research/AUTHORING_DYNAMIC_LIST_REPORT.md) — 삽입·삭제·같은 ID 재삽입, 행별 버튼과 상태 경계 검증. CTest 32개/Python 181개 통과.
- [P2-12 목록 규모별 구간 계측](docs/research/AUTHORING_SCALE_REPORT.md) — 8/32/128개·27 process·측정270 cycle, 준비/갱신/기록/JSON 비용 분리. CTest 34개/Python 189개 통과.
- [P2-12 DSL 환경 복사 계수·공유 대안](docs/research/DSL_SCOPE_REPORT.md) — 계수12/시간36 process를 분리하고 공유 수명·출력 동등성을 검증. CTest 46개/Python 197개 통과.
- [P2-06/12 공유 경계·기본 정책 승격](docs/research/DSL_SCOPE_BOUNDARY_REPORT.md) — 중첩 반복·다중 목록·오류 복구와 OFF 복사 되돌림 검증, CMake DSL 기본 shared 적용. CTest 48개/Python 205개 통과.
- [P2-03/06 명시 schema·초기 빈 목록](docs/research/DSL_EXPLICIT_SCHEMA_REPORT.md) — AST/AOT의 초기 빈 목록과 정확한 타입/shape·rollback 검증. CTest 52개/Python 213개 통과.
- [P2-04 AOT 생성 스키마·실행 계약](docs/research/DSL_AOT_BINDING_REPORT.md) — 생성 metadata/renderer 연결, 선언·action 오류의 렌더 선행 거부. CTest 54개/Python 221개 통과.
- [P2-04 AOT 생성 계약 변경·복구](docs/research/DSL_AOT_REGENERATION_REPORT.md) — 격리 빌드14회, 오류 생성물 보존·재시도·복구, 정상33 frame. CTest56개/Python231개 통과.
- [P2-06 컴포넌트 local state pilot](docs/research/AUTHORING_LOCAL_STATE_REPORT.md) — native host 소유 상태, scope/key별 유지·reset·삭제/재삽입·event 수명. 다섯 경로105 frame, CTest63개/Python241개 통과.
- [P2-05 Hybrid 독립 후보](docs/research/HYBRID_CPP_STYLE_REPORT.md) — C++ 구조/외부 style 분리, 세 후보 기준17단계·reload17 frame 대조. CTest67개/Python251개 통과.
- [P2-12 Hybrid C1 component 변경](docs/research/HYBRID_COMPONENT_CHANGE_REPORT.md) — 세 후보 기준17/C1 18단계 대조140 frame, style 회귀17 frame. CTest70개/Python253개 통과.
- [P2-06/12 Hybrid 동적 목록](docs/research/HYBRID_DYNAMIC_LIST_REPORT.md) — 세 후보 기준17/C1 18/동적14단계 대조196 frame·style 회귀17 frame. CTest72개/Python255개 통과.
- [P2-06/12 Hybrid host local state](docs/research/HYBRID_LOCAL_STATE_REPORT.md) — 세 후보6경로126 frame, 기존 과제/회귀 포함339 frame. CTest74개/Python257개 통과.
- [P2-12 네 경로 규모 비교](docs/research/HYBRID_SCALE_REPORT.md) — Hybrid 포함8/32/128,36 process/1,404 frame·구간 통계/실행 정책·미계측 경계 보존. CTest75개/Python264개 통과.
- [P2-12 모델 staging 복사 계수](docs/research/MODEL_TRANSACTION_COPY_REPORT.md) — counts/control24 process/168 frame·copy39·rollback72회·계측 분리. 전체 CTest77개/Python274개 통과.
- [P2-12 Hybrid 입력 사전 검사](docs/research/HYBRID_INPUT_PREFLIGHT_REPORT.md) — 전후12 process/84 frame·잘못된 형식 copy1→0·기본 실행/수명 보존. 전체 CTest81개/Python282개 통과.
- [P2-12 정상 값 변경 행 복사 축소](docs/research/HYBRID_ROW_STAGING_REPORT.md) — 전후12 process/96 frame·staging 행N→1/포인터 목록N 계수·root/Frame 보존. 전체 CTest85개/Python290개 통과.
- [P2-12 공유 행 모델 구조 변경](docs/research/HYBRID_ROW_STRUCTURE_REPORT.md) — 전후12 process/252 trace frame·삽입/삭제/reverse/재삽입/clear·생성/참조·history/rollback/수명. 전체 CTest89개/Python298개 통과.
- [P2-12 counter-free 모델 비용](docs/research/HYBRID_ROW_COST_REPORT.md) — 36 process/2,340 frame·sample360 cycle, 스타일/모델·값/구조·frame/해제 구간 분리. 전체 CTest91개/Python308개 통과.
- [P2-12 과거 모델 보존 비용](docs/research/HYBRID_ROW_HISTORY_REPORT.md) — 0/1/4개 FIFO·108 process/7,020 current frame·정확성 replay540 frame·캡처/제거/최종 해제. 전체 CTest95개/Python318개 통과.
- [P2-12 모델 메모리 규약/합성 수지](docs/research/HYBRID_ROW_MEMORY_REPORT.md) — requested-byte 범위·72조건/216process 계획·14검사. 전체 CTest96개/Python332개 통과. 규약·합성 검증 단계이며 native 연결은 아래 gate에서 검증.
- [P2-12 native 할당 관측자](docs/research/ALLOCATION_OBSERVER_REPORT.md) — 3process/66canary·new/delete/배열/실패/정렬/수지·전용 링크. 전체 CTest98개/Python344개 통과. 저수준 관측 검증이며 모델 연결은 아래 gate로 구분.
- [P2-12 모델 메모리 연결 gate](docs/research/MODEL_MEMORY_GATE_REPORT.md) — 72조건144process·Frame witness900/reference360·실제 요청/최종0 수지·관측/control 분리. 전체 CTest100개/Python356개 통과. 반복 pilot과 구분한 연결 gate.
- [P2-12 메모리3회 pilot](docs/research/MODEL_MEMORY_PILOT_REPORT.md) — 72조건216process·수치/event/profile72조건 일치·최종0 수지·회차별 CSV. 전체 CTest101개/Python368개 통과.
- [P2-12 중첩 state/lifecycle 규약](docs/research/AUTHORING_NESTED_STATE_REPORT.md) — 40checkpoint/76action·reference Frame76·도메인 C++ 입력·14검사. 전체 CTest103개/Python382개 통과. 새 native 중첩 후보는 후속.
- [P2-12 Builder 중첩 native](docs/research/BUILDER_NESTED_STATE_REPORT.md) — 40checkpoint/76action·native76Frame·logical47/47/live0·실제 owner3 해제. 전체 CTest106개/Python390개 통과. 다음 DSL AST copy/shared.
- [P2-12 중첩6경로 비교](docs/research/NESTED_STATE_COMPARISON_REPORT.md) — 독립 Builder/DSL/Hybrid6경로·456Frame·실제 callback/AST/AOT/copy/shared/수명. CTest117개/Python404개 통과. [완료된 진행 계획](docs/research/P2_12_COMPLETION_PLAN.md).
- [P2-12 순수 layout/전체·캐시 대안](docs/research/PURE_LAYOUT_REPORT.md) — 독립 tree/box·12process gate·비계측18process/2,520 sample event·수명/무효화/CSV. CTest123개/Python418개 통과. 후속 [C2 통제 결과](docs/research/CONTROLLED_CHANGE_REPORT.md).
- [P2-12 후보 비교 완료](docs/research/P2_12_COMPARISON_REPORT.md) — 중첩6경로·순수 layout·C2 12snapshot/60build/864Frame·124CTest/430Python·감사10개/2,418hash 항목. [C2 결과](docs/research/CONTROLLED_CHANGE_REPORT.md). G2/제품·사람군은 후속.
- [P2-08 Flex 레이아웃 연구 완료](docs/research/FLEX_LAYOUT_REPORT.md) · 양축 제약, DirectWrite, 캐시 무효화와 1,836개 측정 event.
- [P2-09 렌더링 구조 연구 완료](docs/research/RENDERING_STRUCTURE_REPORT.md) · 독립 픽셀, 정렬 배치, 부분 복구와 CPU 비용 3,024건.
- [P2-10 플랫폼 입력·접근성 의미 구조 연구 완료](docs/research/PLATFORM_INPUT_REPORT.md) · 독립 실행 3회, 공통 입력·IME 수명과 Windows 포커스·캡처·UI Automation 검증.
- [P2-11 GraphicsSDK 렌더러 어댑터 연구 완료](docs/research/SDK_RENDERER_REPORT.md) · D3D12 UI geometry·한글·이미지 출력, 25프레임 전체 픽셀과 WARP 장치 복구 검증.
- [P2-07 상태 모델 비교 연구 완료](docs/research/STATE_MODEL_REPORT.md) · 4개 상태 모델·3개 규모의 의존성, 알림, 구독 해제, 작업자 FIFO 및 비용 표본 2,700개.
- [P2-06 컴포넌트 상태·수명 연구 완료](docs/research/LIFECYCLE_STUDY_REPORT.md) · retained/immediate와 자동 수명·구독·효과, 17개 구조 이벤트와 CPU 구간 표본 4,500개.
- [초기 실행 결과와 한계](benchmarks/results/README.md)
- [Settings 입력·포커스 검증 결과](docs/research/09-COMPETITOR-IMPLEMENTATIONS.md) — 네 대상 76개 검사, dark/light 8장, native skin 차이.
- [Dashboard 검증 결과](docs/research/DASHBOARD_REPORT.md) — 네 대상 76개 검사, 100k bounded list, 두 크기·테마·오류 복구, 캡처 24장.
- [Editor 검증 결과](docs/research/EDITOR_REPORT.md) — 네 대상 76개 검사, 고정 3-pane·Inspector 편집·Ctrl+S·내부 drag/drop, 캡처 16장.
- [M1 변경 실험 결과](docs/research/M1_REPORT.md) — 네 대상 76개 검사, MetricCard·Latency binding·4열/2열, 사전 등록 경과/실패 기록.
- [D1 binding 오류 검출·복구](docs/research/DEBUG_BINDING_REPORT.md) — 네 대상의 stale card 검출과 원본 복구; blind 진단 시간은 미측정.
- [P1-14 통합 반복 통계](docs/research/RUNTIME_COVERAGE_REPORT.md) · 격리 GDI·입력 자료를 포함해 10개 보관본·320개 프로세스 기록 재검증. R3·실제 표시 반복 대기.
- [P1-13 화면 밖 계측 설정 비교](docs/research/RUNTIME_OBSERVER_REPORT.md) · 24개 묶음·120개 프로세스 검증. 실제 입력→표시 관찰 대기.
- [P1-12 연속 스크롤·애니메이션](docs/research/RUNTIME_ANIMATION_REPORT.md) · 새 프로세스 24개·17,280프레임 검증. R3 유휴 본 재측정은 전경 환경 대기.
- [P1-11 화면 밖 단계별 계측](docs/research/RUNTIME_COMPONENT_PHASES_REPORT.md) · 36개 새 프로세스와 432개 요청 검증. 실제 창 표시 검증 대기.
- [P1-10 참여군 운영 파일럿](docs/research/COHORT_TRIAL_PILOT_REPORT.md) · 96슬롯 배정과 8슬롯 운영 검증. 본 실험 참여자 등록 대기.
- [P1-08 반복 변경·자동 진단 완료](docs/research/REPEATED_CHANGE_REPORT.md) · 네 대상에서 같은 카드 라벨 변경·주입 오류 진단·복구를 16회 검증.
- [P1-09 코드 복잡도·진단 품질 비교 완료](docs/research/COMPLEXITY_DIAGNOSTICS_REPORT.md) · 공통 카드의 수동 작성량·M1 diff, 네 도구의 오류 8건과 D1 런타임 기록 4건.
- [R1 시작 과정 측정](docs/research/RUNTIME_STARTUP_REPORT.md) — 새 프로세스 10회씩, 버튼 갱신 관찰까지의 구간; 표시/TTFI/GPU 시간과 구분.
- [R2 목록 계측](docs/research/RUNTIME_LIST_REPORT.md) — 10k/100k, 다섯 요청, 24개 process·측정 36,000개; queue/timer 관찰 비용과 구분.
- [R3 유휴 계측과 보류 상태](docs/research/RUNTIME_IDLE_REPORT.md) — 계측 구현·pilot 통과, 본 실행 실패 보존; PC 사용 중 전경 재측정 보류.
- [R4 구성 요소 검증과 성능 예비 측정](docs/research/RUNTIME_COMPONENTS_REPORT.md) — 새 프로세스 36개의 반복 계측과 RmlUi 뷰포트 geometry 검사 검증.
- [GraphicsSDK 계약](docs/GRAPHICSSDK_CONTRACT.md), [호환성](docs/GRAPHICSSDK_COMPATIBILITY.md), [추가 요구](docs/GRAPHICSSDK_REQUIREMENTS.md)

## 빠른 검증

Windows: Visual Studio 2022 C++, CMake 3.25 이상, 테스트 데이터 생성용 Python 3.11 이상.
설치된 Research header/consumer의 실행에는 Python과 GraphicsSDK가 필요하지 않습니다.

```powershell
cmake --preset windows
cmake --build --preset windows-release
ctest --preset windows-release
cmake --install out/windows --config Release --prefix out/install
cmake -S tests/consumer -B out/consumer -DCMAKE_PREFIX_PATH="$PWD/out/install"
cmake --build out/consumer --config Release
```

Linux/macOS: C++23 compiler와 Ninja가 있으면 `portable` configure/build/test preset을 사용합니다.
현재 이 저장소의 로컬 실행 검증은 Windows이며 다른 플랫폼 실행은 미검증입니다.

## GraphicsSDK 선행 기술실험

SDK 원본은 수정하지 않습니다. 고정 commit의 build에 필요한 파일 30개를 GraphicsUI 안으로 export하고,
실제 파일 SHA-256을 lock의 manifest와 검증합니다. Python 3.11 이상이 필요합니다.
이미 존재하는 snapshot을 덮어쓰지 않습니다. 예제의 destination은 새 경로여야 합니다.

```powershell
python tools/prepare_sdk.py D:/source/GraphicsSDK --destination .deps/sdk-stable-v2
python tools/verify_sdk_snapshot.py .deps/sdk-stable-v2
cmake -S . -B out/sdk-probe-v2 -DGUI_BUILD_SDK_PROBE=ON -DGUI_SDK_SOURCE="$PWD/.deps/sdk-stable-v2"
cmake --build out/sdk-probe-v2 --config Release
ctest --test-dir out/sdk-probe-v2 -C Release --output-on-failure
```

Quad/scissor/readback와 자원 해제 검증이며 완성된 UI renderer는 아닙니다.
이전 schema 1 snapshot은 검증에서 거부합니다. 기존 snapshot을 보존하고 새 경로로 export하십시오.
SDK 파일을 바꾼 복사본이 CMake configure에서 거부되는 negative control도 CTest에 포함합니다.

## 실행 결과 기록

```powershell
python tools/run_experiment.py --id local-core-01 --framework graphics-ui --workload core-contracts --configuration Release --output benchmarks/results/local/core-01.json -- ctest --test-dir out/windows -C Release --output-on-failure
```

기존 결과 파일은 덮어쓰지 않습니다. schema 2는 실행 전 source/fixture/실행 파일 해시와 commit/dirty
상태를 남기며, 실행 중 source/실행 파일이 바뀌면 invalid 처리합니다. compiler/configuration/backend
옵션은 선언 정보이며 실제 backend 관찰과 다릅니다. process wall time은 UI/GPU 시간이나 TTFI가 아닙니다.

## 경쟁 프레임워크 프로젝트

`benchmarks/competitors/{qt-quick,slint,dear-imgui,rmlui}`는 각각 독립된 작성/상태/렌더링 실험입니다.
현재 Windows host이며 Qt 6.8.3, Slint C++ 1.13.1, ImGui 1.92.1, RmlUi 6.1을 고정합니다.
ImGui/RmlUi/FreeType checkout은 `.deps/`에 준비하고 lock의 commit과 일치해야 합니다.
Qt/Slint 공식 배포본은 `CMAKE_PREFIX_PATH`로 지정합니다. 외부 설치물은 Git에 포함하지 않습니다.

```powershell
git clone --depth 1 --branch v1.92.1 https://github.com/ocornut/imgui.git .deps/dear-imgui
git clone --depth 1 --branch 6.1 https://github.com/mikke89/RmlUi.git .deps/rmlui
git clone --depth 1 --branch VER-2-13-3 https://github.com/freetype/freetype.git .deps/freetype
cmake -S . -B out/competitors -DGUI_BUILD_IMGUI=ON -DGUI_BUILD_RMLUI=ON -DGUI_BUILD_QT=ON -DGUI_BUILD_SLINT=ON "-DCMAKE_PREFIX_PATH=<Qt-6.8.3-prefix>;<Slint-1.13.1-prefix>"
cmake --build out/competitors --config Release --parallel 2
```

Qt 실행 시 Qt `bin`을 PATH, `plugins`를 QT_PLUGIN_PATH, `qml`을 QML2_IMPORT_PATH에 설정합니다.
Slint DLL은 target 옆으로 복사됩니다. 시스템 글꼴 `C:/Windows/Fonts/malgun.ttf`를 사용하며 재배포하지 않습니다.
각 target은 일반 실행 시 상호작용 창, `--smoke <output-image> [screen-index]` 실행 시 제한된 자동 검사와
캡처를 제공합니다. Qt는 PNG, 나머지는 PPM을 사용합니다. 네 대상의 `--dashboard`는 조작 가능한 Dashboard를 엽니다.
네 대상의 `--editor`는 고정 3-pane Editor를 엽니다. RmlUi도 세 공통 화면을 구현했습니다.

네 competitor와 BUILD_TESTING을 켜면 CTest에 실제 framework 입력·binding·validation·focus 통합 검사가
등록됩니다. interactive Windows desktop이 필요하며, 반복 실행마다 `out/<build>/settings-results` 아래에
고유 결과를 보존합니다. `python tools/verify_settings.py --help`로 별도 결과 디렉터리 지정도 가능합니다.
Dashboard 통합 검사도 함께 등록되며 `dashboard-results`에 결과를 보존합니다.
`python tools/verify_dashboard.py --help`로 독립 실행 옵션을 확인할 수 있습니다.
Editor 검사도 `editor-results`에 보존하며 `python tools/verify_editor.py --help`로 독립 실행할 수 있습니다.
M1은 `--m1-dashboard`로 열며 원래 Dashboard와 별도 모드입니다. M1 통합 검사는 `m1-results`에 보존합니다.
`python tools/verify_m1_matrix.py --help`로 독립 실행할 수 있습니다.
source `5a1cc73`의 통합 검증은 기존 UI 228개 + M1 76개 = **304개**, CTest **12개**(Python **89개** 포함)를 통과했습니다.
후속 R4 source `4814506`은 전경 없이 실행한 CTest **13개**를 통과했습니다. 네 프레임워크의 구조 관찰 **144개**, 화면 밖 캡처 **16개**, 숨긴 미리보기 창의 출력 **16개**를 검증했습니다.
실제 창을 사용하는 UI 통합 검증의 최신 기록은 `5a1cc73`입니다.
M1 경과 시간은 한 AI 에이전트의 고정 순서 탐색 기록이며 생산성/성능 순위를 뜻하지 않습니다.
프레임워크 입력 검사이며 OS 한글 조합/접근성 시험은 별도입니다.

아직 동등한 전체 과제·생산성·성능 비교가 완료되지 않았으므로 프레임워크 순위를 제시하지 않습니다.
작업 상태와 다음 우선순위는 [로드맵](docs/ROADMAP.md)을 기준으로 관리합니다.

자체 코드는 MIT. 경쟁 프레임워크/도구/폰트는 원본 라이선스를 유지합니다. [외부 의존성 고지](THIRD_PARTY_NOTICES.md).

시작 과정 계측은 `python tools/runtime_startup.py --help`를 참고합니다. 각 실행 파일의
`--runtime-startup <새 prefix>`는 공통 관찰 endpoint를 검증하고 marker 후에 캡처합니다.
정상 UI 검사와 별도 측정이며, 통합 CTest는 40-process 성능 실험을 자동 실행하지 않습니다.

목록 요청→관찰 계측은 `python tools/runtime_list.py --help`를 참고합니다. `--pilot`은 별도 점검이며
본 실행은 두 크기·세 fresh process에서 warmup 30 cycle과 sample 300 cycle을 수행합니다.

유휴 계측은 `python tools/runtime_idle.py --help`를 참고합니다. 실제 전경·배경·최소화 상태를 확인하며
약 20분 동안 전경을 유지해야 합니다. 본 비교는 아직 미완료이고 OS thread wakeups/GPU는 null입니다.

구성 요소 본 실험의 계획은 `python tools/runtime_components.py --plan --output <새 JSON>`으로
생성합니다. 네 프레임워크를 활성화한 빌드에서 `ctest -R runtime_components_native_contracts`로
창 없는 구성 요소 검증을 실행합니다. `ctest -R runtime_components_frame_contracts`는 화면 밖 픽셀
검증을 실행합니다. `ctest -R runtime_components_preview_contracts`는 숨긴 Windows 창의 그리기를
검증합니다. 실제 미리보기를 여는 명령은 [R4 보고서](docs/research/RUNTIME_COMPONENTS_REPORT.md#2026-11-10-windows-단계별-미리보기)에 있습니다.
미리보기 명령에 `--output <새 JSON>`을 주면 단계별 그리기 완료와 입력을 저장합니다.
[미리보기 입력 검증과 실행 기록](docs/research/RUNTIME_COMPONENTS_REPORT.md#2026-11-11-미리보기-입력-검증과-실행-기록)
창을 띄우지 않는 `--offscreen-pilot` 실행 방법과 원시 자료는 [R4 예비 측정](docs/research/RUNTIME_COMPONENTS_REPORT.md#2026-11-10-화면-밖-rgb-성능-예비-측정)에서 확인할 수 있습니다.
보관한 세 회차 반복 실행은 `python tools/compare_runtime_components.py --help`로 안내하는
오프라인 도구에서 다시 검증하고 비교할 수 있습니다. [재현 명령과 결과](docs/research/RUNTIME_COMPONENTS_REPORT.md#2026-11-11-보관-반복-실행-오프라인-대조)

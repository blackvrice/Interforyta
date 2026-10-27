# 기능 분류의 근거와 검증 수준

검토 기준은 `dependencies.lock.json`의 고정 버전이다. 아래의 API/source 확인은 제품 동작 검증과 다르다.
원본 코드나 문서를 GraphicsUI에 복사하지 않고 경로/참조 및 관찰만 기록한다.
여기서 Unknown으로 남긴 항목은 미지원이나 0점으로 환산하지 않는다.

## Q — Qt Quick 6.8.3

| ID | 조사 범위 | 근거 | 판정의 범위 |
|---|---|---|---|
| Q1 | property binding, 명령형 대입과 binding 수명 | [고정 propertybinding.qdoc](https://github.com/qt/qtdeclarative/blob/2ec235a2235a119887683e55787b93f99dc5f12f/src/qml/doc/src/qmllanguageref/syntax/propertybinding.qdoc) | Native binding; 현재 프로젝트의 전체 C++ 양방향 연결 검증은 별도 |
| Q2 | Item/QSG, GPU batch와 rendering thread | [scene graph 공식 문서](https://doc.qt.io/qt-6/qtquick-visualcanvas-scenegraph.html) | 구조 근거; 온라인 문서 버전은 실행 pin과 다를 수 있음 |
| Q3 | layouts, controls, ListView, SplitView | [Qt 6.8 문서](https://doc.qt.io/qt-6.8/qtquick-index.html), 현재 competitor 소스/실행 | Native API 경로 확인; 큰 list/반응형/Editor 기능 합격은 아직 미완료 |
| Q4 | 입력·focus·IME API | [TextInput](https://doc.qt.io/qt-6.8/qml-qtquick-textinput.html), [선택 동작 수정](https://github.com/qt/qtdeclarative/commit/e87e786111dfc8f5d880f34f0bdf32188852cb6f) | 텍스트와 selection API 근거, OS IME 성공은 주장하지 않음 |
| Q5 | OS semantics 및 도구 | [Qt Quick accessibility](https://doc.qt.io/qt-6.8/accessible-qtquick.html), 6.8 overview의 tooling | Accessible/QML tooling 경로 존재; screen reader·preview/profiler 실측 미검증 |

6.8 웹 문서가 표시하는 patch 버전과 실제 6.8.3 배포본을 혼동하지 않는다.
본 연구의 QML Settings 실행은 properties/clicked/validation 검사이며 모든 C++ business-model 연결의 증거가 아니다.

## S — Slint 1.13.1

| ID | 조사 범위 | 근거 | 판정의 범위 |
|---|---|---|---|
| S1 | DSL→C++ generated properties/callback | [고정 source](https://github.com/slint-ui/slint/tree/70ad5e38344ed600c2fc763da9787f2e7ef3db7f), 실제 C++ target | 빌드와 property/callback 실행 확인; 독립 GraphicsUI DSL 채택 근거 아님 |
| S2 | ListView, semantics role | [고정 listview.slint](https://github.com/slint-ui/slint/blob/70ad5e38344ed600c2fc763da9787f2e7ef3db7f/internal/compiler/widgets/common/listview.slint) | ListView가 ScrollView를 기반으로 role을 제공; 100k 실측은 아직 없음 |
| S3 | backend/renderer·접근성 | [고정 winit Cargo features](https://github.com/slint-ui/slint/blob/70ad5e38344ed600c2fc763da9787f2e7ef3db7f/internal/backends/winit/Cargo.toml) | accessibility는 AccessKit 의존의 공식 선택 기능; 배포본 활성 여부·OS 성공은 Unknown |
| S4 | clipboard abstraction·window·scale·snapshot | 공식 C++ 배포본 `include/slint/slint-platform.h`, `slint_window.h` | 플랫폼 hook과 window API 확인; custom backend의 기본 clipboard hook은 no-op이므로 전체 backend 지원으로 일반화 금지 |
| S5 | C++ live preview | [고정 changelog](https://github.com/slint-ui/slint/blob/70ad5e38344ed600c2fc763da9787f2e7ef3db7f/CHANGELOG.md), [#9335](https://github.com/slint-ui/slint/issues/9335) | 공식 선택 기능과 과거 수정 근거; 현재 preview 시험 미실행 |

Shaping/IME/OS drag-and-drop의 이 고정 backend에 대한 제품 시험은 미완료다.
현재 source 증거만으로 불명확한 세부 기능을 최신 Slint 문서에서 소급해 지원 완료로 채우지 않는다.

## I — Dear ImGui 1.92.1 master release

| ID | 조사 범위 | 고정 source 근거 | 판정의 범위 |
|---|---|---|---|
| I1 | immediate 작성, application state, limitations | [docs/README.md](https://github.com/ocornut/imgui/blob/5d4126876bc10396d4c6511853ff10964414c776/docs/README.md) | core 접근성·복잡 shaping 미지원 명시; immediate가 내부 상태 부재를 뜻하지 않음 |
| I2 | list clipping, drag/drop, metrics/debugger | [imgui.h](https://github.com/ocornut/imgui/blob/5d4126876bc10396d4c6511853ff10964414c776/imgui.h) | API 존재, clipper 적용/가시 항목만 작성하는 책임은 caller |
| I3 | Win32/IME/clipboard/renderer | [FAQ](https://github.com/ocornut/imgui/blob/5d4126876bc10396d4c6511853ff10964414c776/docs/FAQ.md), [backends](https://github.com/ocornut/imgui/tree/5d4126876bc10396d4c6511853ff10964414c776/backends) | 공식 backend 선택, 실제 한글 composition 시험과 구분 |
| I4 | docking과 font/texture 갱신 | [1.92.1 release](https://github.com/ocornut/imgui/releases/tag/v1.92.1) | docking branch와 현재 master pin 분리; Vulkan 수정은 현재 GL2 측정과 분리 |

Inspector API가 있는 것과 통일된 CPU/GPU 단계별 profiler가 완성된 것은 별개다.
기본 style API를 외부 선언형 style 파일이나 hot reload 기능으로 분류하지 않는다.

## R — RmlUi 6.1

| ID | 조사 범위 | 고정 source 근거 | 판정의 범위 |
|---|---|---|---|
| R1 | RML/RCSS, data model/dirty update | [data_binding sample](https://github.com/mikke89/RmlUi/tree/58c751531f4c1a1eb2dc56f409b8e8a323a0c9ad/Samples/basic/data_binding), [Core include](https://github.com/mikke89/RmlUi/tree/58c751531f4c1a1eb2dc56f409b8e8a323a0c9ad/Include/RmlUi/Core) | Native API와 호스트의 DirtyVariable 책임; 현재 Settings callback 실행 확인 |
| R2 | layout display mode | [StyleTypes.h](https://github.com/mikke89/RmlUi/blob/58c751531f4c1a1eb2dc56f409b8e8a323a0c9ad/Include/RmlUi/Core/StyleTypes.h), Source/Core/Layout | Flex/table 존재. 이 pin의 Display enum과 formatting engine에는 CSS Grid 경로가 없음 |
| R3 | geometry/texture/scissor/lifetime | [RenderInterface.h](https://github.com/mikke89/RmlUi/blob/58c751531f4c1a1eb2dc56f409b8e8a323a0c9ad/Include/RmlUi/Core/RenderInterface.h) | renderer host 계약; recording count를 실제 GPU draw count로 일반화하지 않음 |
| R4 | IME·composition·clipboard | [Win32 platform](https://github.com/mikke89/RmlUi/blob/58c751531f4c1a1eb2dc56f409b8e8a323a0c9ad/Backends/RmlUi_Platform_Win32.h), [고정 changelog](https://github.com/mikke89/RmlUi/blob/58c751531f4c1a1eb2dc56f409b8e8a323a0c9ad/changelog.md) | Win32 선택 backend의 구현 경로 확인; 다른 backend나 OS IME 성공으로 확대하지 않음 |
| R5 | shaping 및 debugger | 고정 changelog의 HarfBuzz sample, Source/Debugger | 공식 선택 경로; 기본 FreeType 구성에 복잡 shaping이 자동 포함된다고 주장하지 않음 |

CSS Grid 미지원은 Custom grid component의 구현 가능성을 부정하지 않는다.
OS 접근성 bridge는 충분한 고정 source/실행 근거가 없어 Unknown을 유지한다.

## 후속 시험

위 출처 검토는 Phase 0 준비 gate를 위한 자료다. Phase 1에서는 API 지원 등급과 별도 열로
실제 fixture pass/fail/not-run/blocked를 기록한다. 여러 기능을 묶은 행은 세부 지원 수준을 문구로 구분한다.
전체 OS/IME/접근성 검증과 최종 점수 산정은 현재 완료하지 않았다.

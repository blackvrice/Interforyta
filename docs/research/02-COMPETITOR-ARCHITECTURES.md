# 작성·상태·렌더링 구조 비교

아래는 문서/소스 분석이다. 속도와 생산성의 실측 순위가 아니다.

| 프레임워크 | 작성 및 소유권 | 상태 전달 | 렌더링 경계 | 개발 도구와 비용 |
|---|---|---|---|---|
| Qt Quick | QML Item 객체 트리, QObject parent ownership, C++ 등록 타입 | property binding, signals, C++ properties | Item과 별도 QSG 노드, backend/RHI | QML tooling/Profiler; Qt 배포/메타 객체 개념 필요 |
| Slint | 별도 `.slint`, generated C++ component handle | reactive properties, callbacks, models | backend/renderer 선택과 component 구분 | compiler/LSP/preview; 언어·C++ 연결 관리 |
| Dear ImGui | 매 frame C++ 함수 호출, application state, stable ID | 반환값으로 명시적 변경, binding 직접 작성 | draw lists/vertices를 backend가 소비 | metrics/debugger; idle에서도 호출 루프 비용 검토 |
| RmlUi | RML DOM, RCSS, document/context lifetime | data model 주소 바인딩, C++ 변경은 DirtyVariable | RenderInterface가 geometry/texture를 호스트에 위임 | markup/style 분리; 플랫폼/렌더러 통합 책임 |

Qt의 retained scene은 배칭 기회를 제공하지만 특정 draw-call 수나 GraphicsUI의 설계를
보장하지 않는다. [공식 scene graph 설명](https://doc.qt.io/qt-6/qtquick-visualcanvas-scenegraph.html).
property dependency가 바뀌면 binding을 재평가한다. 명령형 대입에 의한 binding 해제는
변경 과제의 디버깅 항목이다. [Qt binding](https://doc.qt.io/qt-6/qtqml-syntax-propertybinding.html).

Slint는 computed expression/two-way property 연결을 제공한다. AOT 문법 진단과 C++
callback 타입 진단을 따로 측정한다. 자동 바인딩의 존재가 전체 모델 갱신 비용을 보장하지 않는다.
[Reactivity](https://docs.slint.dev/latest/docs/slint/guide/language/concepts/reactivity/).

ImGui의 immediate API가 내부 상태가 없다는 뜻은 아니다. ID, focus, text-edit 상태와
application state를 구분해야 한다. 모델의 lifetime은 애플리케이션에 남는다.
[설계 및 한계](https://github.com/ocornut/imgui/tree/v1.92.1).

RmlUi는 브라우저 전체가 아니다. DOM/RCSS 표현력과 브라우저 CSS 호환성을 동치로 두지 않는다.
compiled geometry lifetime은 ReleaseGeometry까지이고, backend의 리소스 해제가 필요하다.
[고정 RenderInterface](https://github.com/mikke89/RmlUi/blob/58c751531f4c1a1eb2dc56f409b8e8a323a0c9ad/Include/RmlUi/Core/RenderInterface.h).

검증 질문: mount/unmount 때 subscription 해제, stable identity의 재정렬 보존, async UI thread
dispatch, style 변경의 invalidation 범위, layout와 render cache의 독립성. 이는 Phase 2에서
작성 문법과 별개 축으로 측정한다. Flutter의 세 트리 분리도 비교 가설이지 채택 근거는 아니다.

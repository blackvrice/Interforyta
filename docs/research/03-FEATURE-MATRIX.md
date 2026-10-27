# 기능 분류

Native = 기본 제공; Built-in Optional = 공식 선택 기능; Third-party = 외부 의존;
Custom = 호스트/사용자가 구현; Unsupported = 고정 버전에서 근거 있는 미지원;
Unknown = 아직 충분한 근거 없음. API 존재와 해당 OS에서 실제 검증 여부는 다르다.

| 기능 | Qt Quick 6.8.3 | Slint 1.13.1 | ImGui 1.92.1 master | RmlUi 6.1 |
|---|---|---|---|---|
| 선언형 UI 언어 | Native QML | Native Slint | Custom | Native RML |
| C++ imperative 작성 | Native API | Custom component 동적 구조 제한 검토 | Native | Native DOM API |
| property/data binding | Native | Native | Custom | Native |
| 외부 스타일/토큰 | Native | Native properties | Custom | Native RCSS |
| Row/Column 및 grid 배치 | Native layouts, CSS Flex와 동일하다는 뜻 아님 | Native layouts | Native rows/tables, flex는 Custom | Native flex/table; CSS Grid는 Unsupported 해당 pin |
| 대규모 list 가상화 | Native ListView | Native ListView | Native ImGuiListClipper 사용 필요 | Custom |
| split panel | Native SplitView | Custom | Custom | Custom |
| Docking | Custom | Custom | Unsupported 해당 master pin | Custom |
| GPU viewport 연결 | Built-in Optional QQuick integration | Built-in Optional backend/native rendering | Native texture/draw backend | Native RenderInterface/texture |
| 글꼴 렌더링 | Native | Native | Native atlas | Built-in Optional FreeType |
| 복잡 문자 shaping | Native | Unknown 고정 backend 검증 필요 | Unsupported core | Built-in Optional custom engine/HarfBuzz sample |
| 한글 IME | Native 플랫폼 경로, 실제 시험 미완료 | Unknown 고정 backend 실제 시험 필요 | Built-in Optional platform backend, 실제 시험 미완료 | Built-in Optional Win32 text input, 실제 시험 미완료 |
| OS 접근성 | Native Accessible, 실제 시험 미완료 | Built-in Optional winit accessibility/AccessKit; 배포본/OS 검증 Unknown | Unsupported core | Unknown |
| DPI | Native | Native | Custom host/style/font 조정 | Native context dp + platform host |
| 다중 창 | Native | Native | Custom platform host | Custom multiple contexts |
| clipboard | Native | Built-in Optional platform hook; backend별 검증 필요 | Built-in Optional platform backend | Built-in Optional SystemInterface |
| drag/drop | Native | Unknown pin 검증 필요 | Native in-app payload | Native in-document drag |
| live preview | Built-in Optional tooling | Built-in Optional viewer | Custom recompile | Custom document reload |
| inspector/profiler | Built-in Optional QML tools | Unknown full profiler 범위 | Native Metrics/Debugger; 단계별 CPU/GPU profiler는 Custom | Built-in Optional debugger; 단계별 profiler는 Custom |

근거: [Qt 6.8 overview](https://doc.qt.io/qt-6.8/qtquick-index.html),
[Qt accessibility](https://doc.qt.io/qt-6.8/accessible-qtquick.html),
[Slint source](https://github.com/slint-ui/slint/tree/v1.13.1),
[ImGui source/FAQ](https://github.com/ocornut/imgui/tree/v1.92.1),
[RmlUi docs](https://mikke89.github.io/RmlUiDoc/),
[RmlUi 6.1 backends](https://github.com/mikke89/RmlUi/tree/6.1/Backends).
세부 근거와 버전/실행 경계는 [FEATURE-EVIDENCE.md](FEATURE-EVIDENCE.md),
선정 이슈·변경 이력은 [UPSTREAM-REVIEW.md](UPSTREAM-REVIEW.md)에 기록했다.
모든 Native/Built-in Optional 항목의 제품 합격 상태는 별도 미검증이다. Unknown은 0점으로 변환하지 않는다.

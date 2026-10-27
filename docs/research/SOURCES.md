# 공식 근거 — 2026-10-27 열람

온라인 문서는 이동할 수 있다. 고정 tag의 API는 local checkout에서 확인하며 commit은 lock에 기록한다.

- [Qt scene graph](https://doc.qt.io/qt-6/qtquick-visualcanvas-scenegraph.html) — Item/QSG 분리, rendering.
- [Qt binding](https://doc.qt.io/qt-6/qtqml-syntax-propertybinding.html) — dependency tracking/binding overwrite.
- [Qt 6.8 overview](https://doc.qt.io/qt-6.8/qtquick-index.html) — controls/layout/tooling 목차; 문서는 6.8.9 표기, 실행 pin 6.8.3과 다름.
- [Qt accessibility](https://doc.qt.io/qt-6.8/accessible-qtquick.html) — Accessible API, 제품 검증과 별개.
- [Slint docs](https://docs.slint.dev/latest/docs/slint/) — language/tooling/backends; latest와 pin 차이 주의.
- [Slint reactivity](https://docs.slint.dev/latest/docs/slint/guide/language/concepts/reactivity/) — property 연결.
- [Slint pin](https://github.com/slint-ui/slint/tree/v1.13.1) — release/source/C++ integration/license 확인 기준.
- [ImGui pin](https://github.com/ocornut/imgui/tree/v1.92.1) — README, imgui.h, FAQ, examples, changelog.
- [ImGui releases](https://github.com/ocornut/imgui/releases/tag/v1.92.1) — 버전 기준.
- [RmlUi documentation](https://mikke89.github.io/RmlUiDoc/) — RML/RCSS/data model.
- [RmlUi pin](https://github.com/mikke89/RmlUi/tree/6.1) — CMake/options, RenderInterface, Win32 backend, data_binding sample.
- [RmlUi changelog](https://github.com/mikke89/RmlUi/blob/6.1/changelog.md) — API 변경 연구 기준.
- [Flutter architecture](https://docs.flutter.dev/resources/architectural-overview) — composition/reactive/rendering 분리.
- [Avalonia binding](https://docs.avaloniaui.net/docs/data-binding/introduction-to-data-binding) — XAML/model 연결.
- [wxWidgets](https://github.com/wxWidgets/wxWidgets) — native widget 접근 방식.
- [GraphicsSDK pin](https://github.com/blackvrice/GraphicsSDK/tree/9ae01bb7cd7d5dae23f1064b20ee6641e0117848) — 공개 include/graphics, CMake target 및 backend 범위.

고정 버전의 source/선정 이슈/변경 이력 검토는 [UPSTREAM-REVIEW.md](UPSTREAM-REVIEW.md),
기능별 범위는 [FEATURE-EVIDENCE.md](FEATURE-EVIDENCE.md)에 추가했다.
공개 이슈 전수 버그 비교 연구는 아니다. 알려진 이슈의 부재를 안정성 근거로 쓰지 않는다.

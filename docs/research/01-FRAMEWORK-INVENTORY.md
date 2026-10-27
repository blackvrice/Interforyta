# 조사 대상 및 버전

2026-10-27 조사. 기계 판독 가능한 원본은 [dependencies.lock.json](../../dependencies.lock.json).
최신 버전을 의미하지 않으며 재현 가능한 release 표본을 선택했다. 태그 객체와 실제 commit을 구분한다.

| 대상 | 실험 버전 | 고정 소스 commit | 역할 |
|---|---|---|---|
| Qt Quick/QML | 6.8.3 | `2ec235a2235a119887683e55787b93f99dc5f12f` | QML, property binding, scene graph |
| Slint | 1.13.1 | `70ad5e38344ed600c2fc763da9787f2e7ef3db7f` | DSL, AOT C++, reactive properties |
| Dear ImGui | 1.92.1 | `5d4126876bc10396d4c6511853ff10964414c776` | immediate API, tools, draw data |
| RmlUi | 6.1 | `58c751531f4c1a1eb2dc56f409b8e8a323a0c9ad` | RML/RCSS, retained DOM, data model |
| GraphicsSDK | 0.0.1 | `9ae01bb7cd7d5dae23f1064b20ee6641e0117848` | GPU API feasibility, competitor 아님 |

Qt 바이너리는 동일 6.8.3 배포를 사용한다. 배포 바이너리를 소스로 직접 재현 빌드한 것으로
간주하지 않는다. ImGui는 master release이며 docking branch 기능을 기본 기능으로 세지 않는다.
RmlUi 글꼴 엔진 의존성은 FreeType 2.13.3 별도 고정. 모든 실행은 실제 설치/빌드 실패도 기록한다.

보조 조사: [Flutter architecture](https://docs.flutter.dev/resources/architectural-overview)의
Widget/Element/RenderObject 분리, [Avalonia binding](https://docs.avaloniaui.net/docs/data-binding/introduction-to-data-binding)의
XAML/MVVM, [wxWidgets](https://github.com/wxWidgets/wxWidgets)의 네이티브 컨트롤 경계를 참고한다.
세 대상은 현재 런타임 비교군이 아니므로 버전/커밋과 측정값은 미확보다.

## 출처 관리

각 프레임워크 `README`, `LICENSE`, changelog와 examples를 고정 checkout에서 확인한다.
현재 공식 온라인 문서는 이후 버전의 기능을 포함할 수 있으므로 source pin에서 API를 재확인한다.
출처 목록은 [SOURCES.md](SOURCES.md), 기능별 근거는 [03-FEATURE-MATRIX.md](03-FEATURE-MATRIX.md).

# 제품 요구사항과 우선순위

| ID | 우선순위 | 요구 | 합격 근거 |
|---|---|---|---|
| CORE-01 | P0 | 명시적 소유권/해제, GPU 없는 테스트 | mount/unmount 및 lifetime 검사 |
| CORE-02 | P0 | C++23, independent CMake | 외부 find_package 소비자 빌드 |
| UI-01 | P0 | Text/Button/Toggle/Slider/Input/Focus | Settings fixture 실제 상호작용 |
| UI-02 | P0 | Row/Column, resize, theme | 두 크기/두 theme snapshot |
| STATE-01 | P0 | 단일 변경 및 callback, 해제 안전 | model→view/view→model, unsubscribe |
| GPU-01 | P0 | SDK 독립 adapter, scissor, lifetime | 고정 SDK 빌드+이미지 readback |
| TEXT-01 | P0 | Unicode 경계와 IME 수용 구조 | UTF-8 검증 + composition 설계 |
| TEXT-02 | P1 | 한글 composition/caret/selection | 실제 Windows IME end-to-end |
| A11Y-01 | P1 | role/name/value/focus OS bridge | screen reader/keyboard 시험 |
| DATA-01 | P1 | 100k 가상화, table/tree | bounded realized rows, selection 유지 |
| EDIT-01 | P1 | Split, viewport, shortcuts, drag/drop | Editor fixture |
| EDIT-02 | P2 | Docking, node graph, timeline | 전문 앱 데모 |
| DX-01 | P1 | 진단/컴포넌트 재사용/inspector | 오류 주입 및 수정 과제 |
| STYLE-01 | P2 | gradient/shadow/animation | 이미지와 CPU/GPU 계측 |
| PLAT-01 | P1 | multi-DPI/multi-window/clipboard | OS별 matrix |
| DIST-01 | P1 | Windows/Linux/macOS 상태 명시 | 플랫폼별 build/runtime receipt |
| TOOL-01 | P3 | designer/editor 고급 도구 | Phase 1 병목에 따른 우선순위 |

일반 desktop: UI-01/02, input, navigation, table, theme가 필수. 복잡한 motion은 선택.
Media editor: video placeholder, split, effects/inspector, timeline과 audio state가 필수;
도킹 저장/복원은 후속. Game editor: scene placeholder/tree/property/asset/console 필수;
node graph는 후속. 개발 도구: 높은 빈도의 로그·동적 inspection·profiling 필수.

모든 제품 공통 P0가 특정 문법을 요구하지 않도록 한다. 입력/접근성은 설계 수용 가능성과
실제 제품 검증을 구분하며, UTF-8 unit test만으로 TEXT-02를 통과시키지 않는다.

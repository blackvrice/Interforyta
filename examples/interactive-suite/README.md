# GraphicsUI Interactive GUI 예제 스위트 (`P32`)

이 디렉터리는 실제 사용자 입력(마우스·키보드·텍스트), `UiControlHost` 레이아웃/상태 전환, `DisplayList`/GPU 렌더링 및 Native Window 연결을 검증하는 **대화형 GUI 예제 스위트**다.

## Core API Smoke 스위트와의 경계 (`P32-00`)

| 스위트 | 경로 | 목적 | 보존 정책 |
|---|---|---|---|
| **Core API Smoke** | `examples/official-suite/` | `P26-02` 19종 공개 Core API 계약 빠른 회귀(19/19 PASS) | 기존 19종 소스 및 `CMakeLists.txt` 무손상 보존 |
| **Interactive GUI** | `examples/interactive-suite/` | 실제 UI 트리·입력·상태 전환·테마 반영·렌더링 및 Native Window/GPU 앱 | 내부/OS/GPU 헤더 0건, 오직 공개 API 사용 |

## 독립 프로젝트 빌드 방법 (`find_package`)

```sh
cmake -S examples/interactive-suite -B out/interactive-suite-build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=out/p19-10-install
cmake --build out/interactive-suite-build
ctest --test-dir out/interactive-suite-build --output-on-failure
```

## 단계별 확장 계획

- **`P32-00`**: `examples/official-suite/` 19종 보존 및 `examples/interactive-suite/` 공통 셸(`interactive_app_shell.hpp`), `manifest.json`, 부트스트랩 앱(`00_interactive_shell_bootstrap.cpp`) 구조 분리.
- **`P32-01`**: 19종 + C ABI 예제를 실제 Native Window/GPU Surface + 사용자 입력이 동작하는 대화형 앱으로 구축.
- **`P32-02`**: 실제 대화형 Control Gallery 완성.
- **`P32-03`**: 실제 대화형 Theme Gallery 완성.
- **`P32-04`**: 전 공식 테마 × 컨트롤 상태별 Screenshot Regression 및 입력 테스트 매트릭스.

# P19-10 GraphicsUI 공개 API / ABI / SemVer 정책 및 경계 감사

- **작업 ID:** `P19-10` (상위 `P19-01` 공개 API/ABI/SemVer 정책·인벤토리·프로브 범위)
- **정본 버전:** `0.0.1` (`CMakeLists.txt` `project(GraphicsUI VERSION 0.0.1)` 및 `graphics_ui::core::version`)
- **공개 API 인벤토리:** [PUBLIC_API_INVENTORY.json](PUBLIC_API_INVENTORY.json) (41개 공개 헤더, 428개 공개 심볼)
- **자동 감사기:** [audit_public_api.py](../tools/audit_public_api.py) · [test_p19_public_api_audit.py](../tests/test_p19_public_api_audit.py)
- **C++ 호환성 프로브:** [core_api_compat_probe.cpp](../tests/core_api_compat_probe.cpp)

## 1. 모듈 경계 계약

| 계층 | CMake 타깃 / 경로 | 허용 의존성 | 금지 사항 |
|---|---|---|---|
| **Core** | `GraphicsUI::Core` (`include/graphics-ui/core/*.hpp`) | C++23 표준 라이브러리, 내부 Unicode 테이블 | Win32, X11, Wayland, AppKit, D3D12, Vulkan, Metal, 외부 UI 프레임워크 헤더·네이티브 타입 노출 금지 |
| **SDK Renderer** | `GraphicsUI::SdkRenderer` (`include/graphics-ui/sdk/*.hpp`) | `GraphicsUI::Core`, 고정/선택 `GraphicsSDK` | 외부 장치/큐/서피스 불법 소유·재생성 금지 |
| **OS Host / 제품 앱** | `examples/ide`, `examples/designer`, `examples/game-hud` | OS native API + `GraphicsUI::SdkRenderer` | Core 공개 헤더로 OS 타입 역노출 금지 |

- **MSVC 비-`/utf-8` (CP949) 헤더 안전성:** 모든 공개 Core 헤더의 `//` 주석 줄은 ASCII 문자로 종료해야 하며(`audit_public_api.py --check`로 강제), 본 작업에서 기존 10개 헤더의 25건 잠재 CP949 주석 끝을 일괄 보완했다.

## 2. SemVer · ABI · Deprecation 정책

1. **개발 스냅샷 (`0.x.y`, 현재 `0.0.1`):**
   - `CMakeLists.txt`가 버전의 유일한 정본이다.
   - `0.x` 구간에서는 공개 API 추가·조정이 가능하나, 변경 시 반드시 `py tools/audit_public_api.py --write`로 `PUBLIC_API_INVENTORY.json`을 갱신하고 `core_api_compat_probe` 및 설치 `find_package(GraphicsUI)` 소비자 검증을 통과해야 한다.
2. **안정 릴리스 이후 (`1.0.0+`):**
   - **MAJOR (`X.0.0`):** 공개 타입/시그니처 제거·변경, `trivially_copyable`/레이아웃 ABI 변경, 오류 계약 변경. 최소 1개 MINOR 사이클의 `[[deprecated("...")]]` 예고 및 마이그레이션 가이드 필수.
   - **MINOR (`x.Y.0`):** 하위 호환 신규 API·모듈 추가. 기존 ABI 및 링크 심볼 보존.
   - **PATCH (`x.y.Z`):** 버그 수정·성능 최적화. 공개 API/ABI 무변경.

## 3. SDK Pin 및 의존성·라이선스 감사

- **SDK 기본 Provider:** `GUI_SDK_MODE="SNAPSHOT"` 기본값을 유지한다(`dependencies.lock.json` 고정 리비전). 선택형 `GUI_SDK_MODE="EXTERNAL"`은 별도 옵트인 계약으로만 동작한다.
- **라이선스 고지:** [THIRD_PARTY_NOTICES.md](../THIRD_PARTY_NOTICES.md) 및 [dependencies.lock.json](../dependencies.lock.json)은 모든 배포 번들 및 저장소 감사에서 필수 검증 대상이다.

## 4. 검증 결과

- `py tools/audit_public_api.py --check`: **PASS** (`version=0.0.1`, 41 headers, 428 symbols, violations=0)
- `py tests/test_p19_public_api_audit.py`: **3/3 PASS** (저장소 통과 + 금지 OS/HWND 거부 + CP949 위험 주석 거부)
- `ctest -R core_api_compat_probe`: **1/1 PASS** (41개 전체 공개 헤더 동시 include, `version == 0.0.1`, 핵심 ABI `static_assert`, 매크로 비오염, 런타임 링크 확인)
- 설치 `find_package(GraphicsUI)` 소비자: **1/1 PASS**
- **상위 `P19-01` 잔여:** 상위 선행 `P18-09` 최종 후보 채택 판정 완료 및 크로스 플랫폼(Linux/macOS) ABI/링크 검증 후 최종 수용(`P19-01`은 `planned` 유지).

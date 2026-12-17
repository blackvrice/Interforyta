# Interforyta ABI & Compatibility Policy

## 버전 분리 관리

| 항목 | 현재 값 (v1.3.0) | 비고 |
|---|---|---|
| Interforyta SDK Version | `1.3.0` | CMake `PROJECT_VERSION` 정본 |
| Interforyta C++ ABI Version | `1` (`INTERFORYTA_ABI_VERSION`) | v1.x 동안 Core ABI 보존 |
| Interforyta C ABI Version | `1` (`INTERFORYTA_C_ABI_VERSION` == `GUI_C_ABI_VERSION`) | 기존 `gui_*` 심볼·구조체 레이아웃·호출 규약 유지 |
| Graphoryta Package Version | `0.3.1` (`>= 0.3.0`) | `PACKAGE` / `EXTERNAL` 권장 |
| Graphoryta ABI Version | `3` (`GRAPHORYTA_ABI_VERSION`) | CMake + C++ `static_assert` 이중 검증 |
| Axiontela Version | `0.3.0` (선택적, 기본 `OFF`) | `INTERFORYTA_USE_AXIONTELA=ON` 시에만 링크 |

## v1.x Namespace 및 바이너리 호환성

- **Core (`Interforyta::Core`)**: v1.x 호환 기간에는 실제 구현 네임스페이스 `graphics_ui`를 보존하고 `namespace interforyta = ::graphics_ui;` 별칭을 제공한다. 따라서 기존 `graphics_ui::core::*` C++ 심볼과 레이아웃이 변경되지 않는다.
- **C ABI (`Interforyta::CApiShared`)**: 모든 `gui_*` 익스포트 심볼, calling convention(`__cdecl` on Win32), 불투명 핸들, 구조체 레이아웃 및 오류 코드를 v1.x 동안 변경하지 않는다.
- **Renderer (`Interforyta::Renderer`)**:
  - `GraphicsSDK 0.0.1` (`namespace gfx`) 기반 Renderer 바이너리와 `Graphoryta 0.3.1` (`namespace graphoryta`, ABI 3) 기반 Renderer 바이너리는 **서로 다른 GPU SDK ABI를 사용하므로 바이너리 상호 호환되지 않는다**.
  - CMake `InterforytaRendererDependencies.cmake`가 정확한 GPU SDK 패키지(`find_dependency(Graphoryta 0.3.1 EXACT CONFIG)`)를 강제하여 혼용 링크를 차단한다.

## v2.0.0 전환 정책

실제 구현 네임스페이스를 `namespace interforyta`로 이전하거나 C++ Core/C ABI 레이아웃을 변경해야 하는 경우 `INTERFORYTA_ABI_VERSION`을 올리고 메이저 버전 `v2.0.0`으로 명시적 전환한다.

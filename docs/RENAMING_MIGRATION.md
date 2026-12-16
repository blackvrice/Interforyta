# GraphicsUI → Interforyta Renaming & Migration Guide

## 개요

**GraphicsUI**가 **Interforyta — Cross-Platform High-Performance UI Framework**로 이름을 변경했다.
기존 기능, Git 이력, 연구 결과, 벤치마크 증거, 로드맵(`docs/DEVELOPMENT_TASKS.json`) 및 GXML/GCSS 문법은 모두 보존된다.

## 식별자 매핑

| 구분 | 기존 (GraphicsUI) | 신규 (Interforyta) | 호환성 (v1.x) |
|---|---|---|---|
| Repository | `blackvrice/GraphicsUI` | `blackvrice/Interforyta` | GitHub 자동 리다이렉트 + 이력 보존 |
| CMake Project | `GraphicsUI` | `Interforyta` | `find_package(GraphicsUI)` 호환 위임 |
| Core Target | `GraphicsUI::Core` | `Interforyta::Core` | 동일 단일 `InterforytaCore` 라이브러리 공유 |
| Renderer Target | `GraphicsUI::SdkRenderer` | `Interforyta::Renderer` | 동일 단일 `InterforytaRenderer` 라이브러리 공유 |
| Research Target | `GraphicsUI::Research` | `Interforyta::Research` | 동일 `InterforytaResearch` 공유 |
| C ABI Shared | `GraphicsUI::CApiShared` | `Interforyta::CApiShared` | C ABI v1 심볼·레이아웃 100% 보존 |
| Public Namespace | `graphics_ui` | `interforyta` | `namespace interforyta = ::graphics_ui;` (v1.x ABI 무변경) |
| Include Dir | `include/graphics-ui/` | `include/interforyta/` | Forwarding 헤더로 동일 번역 단위 공존 가능 |
| Umbrella Header | — | `<interforyta/interforyta.hpp>` | 신규 권장 |
| C ABI Header | `<graphics-ui/c_api/graphics_ui_c.h>` | `<interforyta/c_api/interforyta_c.h>` | 완전 호환 |

## CMake 옵션 매핑

| 기존 옵션 | 신규 옵션 | 충돌 정책 |
|---|---|---|
| `GUI_BUILD_CORE_EXAMPLES` | `INTERFORYTA_BUILD_CORE_EXAMPLES` | 불일치 시 `FATAL_ERROR` |
| `GUI_BUILD_SDK_ADAPTER` | `INTERFORYTA_BUILD_RENDERER` | 불일치 시 `FATAL_ERROR` |
| `GUI_SDK_MODE` | `INTERFORYTA_GRAPHORYTA_MODE` | 불일치 시 `FATAL_ERROR` |
| `GUI_BUILD_X11_HOST` | `INTERFORYTA_BUILD_X11_HOST` | 불일치 시 `FATAL_ERROR` |
| `GUI_BUILD_WAYLAND_HOST` | `INTERFORYTA_BUILD_WAYLAND_HOST` | 불일치 시 `FATAL_ERROR` |
| `GUI_BUILD_LINUX_SERVICES` | `INTERFORYTA_BUILD_LINUX_SERVICES` | 불일치 시 `FATAL_ERROR` |
| `GUI_BUILD_MACOS_SERVICES` | `INTERFORYTA_BUILD_MACOS_SERVICES` | 불일치 시 `FATAL_ERROR` |
| `GUI_BUILD_APPKIT_HOST` | `INTERFORYTA_BUILD_APPKIT_HOST` | 불일치 시 `FATAL_ERROR` |
| `GUI_BUILD_MACOS_METAL_RENDERER` | `INTERFORYTA_BUILD_MACOS_METAL_RENDERER` | 불일치 시 `FATAL_ERROR` |
| `GUI_ENABLE_LINUX_GLYPHS` | `INTERFORYTA_ENABLE_LINUX_GLYPHS` | 불일치 시 `FATAL_ERROR` |
| `GUI_BUILD_C_API_SHARED` | `INTERFORYTA_BUILD_C_API_SHARED` | 불일치 시 `FATAL_ERROR` |

## CMake 소비자 마이그레이션

### 신규 권장 방식 (Renderer 포함)

```cmake
find_package(Interforyta CONFIG REQUIRED COMPONENTS Renderer)

target_link_libraries(MyApplication PRIVATE
    Interforyta::Renderer
    Graphoryta::Core
)
```

### 신규 권장 방식 (Core-only, GPU 무의존)

```cmake
find_package(Interforyta CONFIG REQUIRED)

target_link_libraries(MyApplication PRIVATE
    Interforyta::Core
)
```

### 기존 호환 방식 (v1.x 유지)

```cmake
find_package(GraphicsUI CONFIG REQUIRED COMPONENTS SdkRenderer)

target_link_libraries(MyApplication PRIVATE
    GraphicsUI::SdkRenderer
)
```

`GraphicsUIConfig.cmake`는 내부적으로 `find_dependency(Interforyta ...)`에 위임하며 `GraphicsUI::Core` → `Interforyta::Core`, `GraphicsUI::SdkRenderer` → `Interforyta::Renderer`를 가리키므로, 동일 프로세스에 두 개의 UI Runtime이 중복 링크되지 않는다.

## GXML 및 GCSS 호환성

- `GXML`, `GCSS`, `gxmlc.py`, `gxml_lsp.py`, `.guir` IR 포맷 및 기존 문법은 **변경되지 않는다**.
- 기존 GXML/GCSS 프로젝트를 수정하지 않아도 Interforyta v1.x에서 그대로 빌드·실행된다.

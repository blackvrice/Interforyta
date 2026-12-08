# Linux / macOS 크로스 플랫폼 통합 및 실기 검증 가이드

GraphicsUI는 **단일 공개 API(`GraphicsUI::Core` + `GraphicsUI::SdkRenderer` + `platform_services.hpp`)** 아래 Windows(D3D12/Vulkan/Win32), Linux(Vulkan/X11/Wayland/Portal), macOS(Metal/AppKit/CoreText) 3대 운영체제를 지원하도록 통합되었다.

## 1. 공통 렌더링 및 플랫폼 아키텍처

```text
GraphicsUI::Core (OS·GPU 독립)
    ├── GraphicsUI::SdkRenderer -> GraphicsSDK::Core (D3D12 / Vulkan / Metal)
    │     ├── D3D12: HLSL + DirectWrite GlyphAtlas + Win32Surface
    │     ├── Vulkan: SPIR-V + PangoFT2 GlyphAtlas + XcbSurface
    │     └── Metal: MSL (src/sdk/metal_shaders.hpp) + CoreText GlyphAtlas (src/sdk/glyph_atlas_macos.mm) + MetalLayerSurface
    └── Platform Layer (include/graphics-ui/platform/platform_services.hpp 단일 팩토리)
          ├── Windows: Win32Services + Win32 HWND Host
          ├── Linux: LinuxServices + X11Host + WaylandHost
          └── macOS: MacOsServices + AppKitHost (NSWindow/CAMetalLayer/NSTextInputClient/NSAccessibility)
```

## 2. Linux 원스톱 검증 (`P33-02` / `P35-07`)

- **소스**: `linux_native_services.hpp`/`.cpp` (`fork`/`execvp` + `FD_CLOEXEC` + `SIGPIPE` 보호 + `poll()` 타임아웃, Zenity/KDialog 폴백), `wayland_host.hpp`/`.cpp` (실제 `libwayland-client` 프로토콜 바인딩), `x11_host.hpp`/`.cpp`, `platform_services.hpp`/`.cpp`
- **CMake Export**: `GraphicsUI::LinuxServices` (`GraphicsUIPlatformLinuxTargets.cmake`), `GraphicsUI::WaylandHost`, `GraphicsUI::Core` (`POSITION_INDEPENDENT_CODE ON`으로 `.so` 링크 지원)
- **Docker Ubuntu 24.04 실측 이력**:
  - `gcc-14`/`g++-14` (GNU 14.2.0) + `wayland-client 1.22.0`으로 `libGraphicsUICore.a`, `libGraphicsUILinuxServices.a`, `libGraphicsUIWaylandHost.a`, `gui_linux_native_services_tests`, `gui_wayland_host_tests`, `gui_core_theme_state_matrix_tests`, `gui_core_c_abi_general_gui_tests` 컴파일·링크 성공(84/85) 확인 및 `libGraphicsUICApiShared.so` `-fPIC` 누락 버그 발견·수정 완료.
- **실행 명령**:
  ```bash
  bash tools/verify_linux_full.sh
  ```

## 3. macOS 원스톱 검증 (`P11-06` / `P33-03` / `P35-07`)

- **소스**:
  - Metal 통합 렌더러: `src/sdk/renderer.cpp` (`Route::metal`, `MetalLayerSurface`) + `src/sdk/metal_shaders.hpp` (MSL 11종 셰이더) + `src/sdk/glyph_atlas_macos.mm` (CoreText/CoreGraphics 실제 글리프 래스터라이저)
  - AppKit Host: `appkit_host.hpp`/`.mm` (`NSApplication`/`NSWindow`/`CAMetalLayer`/`NSTextInputClient` IME/`NSDraggingDestination`/`NSAccessibility` ↔ `SemanticTree`, 메인 스레드 계약)
  - Native Services: `macos_native_services.hpp`/`.mm` (`NSOpenPanel`/`NSSavePanel`, `NSPasteboard`, `NSWorkspace`, `UNUserNotificationCenter` 실제 알림 요청 전송, `CoreText`)
- **CI Workflow**: `.github/workflows/macos-cross-platform-verify.yml` (`macos-14` runner)
- **실행 명령**:
  ```bash
  bash tools/verify_macos_full.sh
  ```

## 4. 물리 장비 검증 대기 범위 (투명 분리)

- **Linux**: 물리 Vulkan GPU Present/성능, 실제 Wayland/X11 데스크톱 IBus/Fcitx5 IME·XDG Portal 대화형 다이얼로그·AT-SPI2 스크린리더 실기 수용
- **macOS**: macOS 실기(AppleClang + Xcode/Metal SDK) 컴파일, 물리 Metal GPU 픽셀 오라클/외부 텍스처/성능/30분 Soak, 실제 한글 `NSTextInputClient` 및 `UNUserNotificationCenter` 실기 수용

# Linux / macOS 원스톱 실기 검증 가이드

Linux 및 macOS 네이티브 플랫폼 서비스(`P33-02`, `P33-03`)와 macOS Metal 제품 렌더러(`P11-06`)의 소스·헤더·테스트·CMake 선택 타깃이 모두 작성되어 있으며, 각 OS 실기 머신에서 아래 **단일 명령**으로 빌드·CTest·클린 SDK 설치·동적 C ABI 로드·외부 소비자 통합까지 한 번에 검증할 수 있다.

> [!NOTE]
> 현재 Windows 호스트 단독 환경에서는 Linux/macOS 실기 컴파일 및 런타임 검증이 미실행 상태이므로 `P11-06`, `P33-02`, `P33-03`은 완료(`done`) 처리하지 않고 실기 검증 대기 상태를 보존한다.

## 1. Linux 실기 원스톱 검증 (`P33-02` / `P35-07`)

### 준비된 소스
- 헤더: `include/graphics-ui/platform/linux_native_services.hpp`
- 구현: `src/platform/linux_native_services.cpp` (X11/Wayland, XDG Base Directory, XDG Desktop Portal/Zenity/KDialog, IBus/Fcitx5 IME, AT-SPI2, Fontconfig, `wl-copy`/`xclip`, 안전한 `fork`/`execvp`)
- 테스트: `tests/linux_native_services_tests.cpp` (`linux_native_services_contracts`)
- CMake 옵션: `-DGUI_BUILD_LINUX_SERVICES=ON` (기본 OFF, `GraphicsUI::LinuxServices`, `COMPONENT PlatformLinux`), `-DGUI_BUILD_X11_HOST=ON`

### 원스톱 실행 명령
```bash
bash tools/verify_linux_full.sh
```

### 자동 검증 항목
1. `GraphicsUI::Core` + `GraphicsUI::LinuxServices` + `GraphicsUICApiShared` (`libGraphicsUICApiShared.so`) + (X11/Xvfb 감지 시) `GraphicsUI::X11Host` Release 빌드
2. CTest: `linux_native_services_contracts`, `core_c_abi_*`, `core_theme_state_matrix_contracts`, `core_p35_large_ui_benchmark_contracts`, (`x11_host_contracts`)
3. 클린 선택 설치: `Core`, `CAbiShared`, `PlatformLinux`, `Themes`
4. 설치된 `libGraphicsUICApiShared.so` Python `ctypes.CDLL` 런타임 호출 검증 (`gui_c_abi_version() >= 1`)
5. 클린 외부 소비자 빌드·실행: `examples/c11-consumer` (순수 C11) + `examples/interactive-suite` (20종 앱)

---

## 2. macOS 실기 원스톱 검증 (`P11-06` / `P33-03` / `P35-07`)

### 준비된 소스
- Native 플랫폼 헤더/구현:
  - `include/graphics-ui/platform/macos_native_services.hpp`
  - `src/platform/macos_native_services.mm` (AppKit `NSOpenPanel`/`NSSavePanel`, `NSWorkspace`, `NSPasteboard`, `NSUserDefaults` 다크모드/Accent, Retina `backingScaleFactor`, CoreText 폰트 열거·컬러 이모지, `NSMenu`, `NSTextInputContext`, `NSAccessibility`)
  - `tests/macos_native_services_tests.mm` (`macos_native_services_contracts`)
- Metal 제품 렌더러 (`P11-06`):
  - `include/graphics-ui/sdk/metal_renderer.hpp`
  - `src/sdk/metal_shaders.hpp` (MSL 2D UI 셰이더)
  - `src/sdk/metal_renderer.mm` (Offscreen RGBA8 Readback, External Borrowed `MTLDevice`/`MTLCommandQueue`/`MTLTexture` 제로카피 합성, `CAMetalLayer` Attach/Resize/Present/Detach, 완료 Fence, Live Surface 추적)
  - `tests/sdk_macos_metal_renderer_tests.mm` (`sdk_macos_metal_renderer_contracts`)
- CMake 옵션: `-DGUI_BUILD_MACOS_SERVICES=ON`, `-DGUI_BUILD_MACOS_METAL_RENDERER=ON` (모두 기본 OFF, `APPLE` 전용, `COMPONENT PlatformMacOS` / `MetalRenderer`)

### 원스톱 실행 명령
```bash
bash tools/verify_macos_full.sh
```

### 자동 검증 항목
1. `GraphicsUI::Core` + `GraphicsUI::MacOsServices` + `GraphicsUI::MetalRenderer` + `GraphicsUICApiShared` (`libGraphicsUICApiShared.dylib`) Release 빌드
2. CTest: `macos_native_services_contracts`, `sdk_macos_metal_renderer_contracts`, `core_c_abi_*`, `core_theme_state_matrix_contracts`, `core_p35_large_ui_benchmark_contracts`
3. 클린 선택 설치: `Core`, `CAbiShared`, `PlatformMacOS`, `MetalRenderer`, `Themes`
4. 설치된 `libGraphicsUICApiShared.dylib` Python `ctypes.CDLL` 런타임 호출 검증 (`gui_c_abi_version() >= 1`)
5. 클린 외부 소비자 빌드·실행: `examples/c11-consumer` (순수 C11) + `examples/interactive-suite` (20종 앱)

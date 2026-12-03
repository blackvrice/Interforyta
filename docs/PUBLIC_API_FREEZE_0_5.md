# GraphicsUI `0.5.0` — `1.0` API/ABI Freeze 초안 및 크로스 플랫폼 확장 경계 명세

- **버전**: `0.5.0` (`GUI_API_FREEZE_STAGE = "0.5.0-freeze-draft"`)
- **대상 패키지**: `GraphicsUI 0.5.0 EXACT` (`GraphicsUI::Core`, `GraphicsUI::SdkRenderer`)
- **기준 SDK**: `GraphicsSDK 0.5.0` (`681f0b33`, `GFX_API_FREEZE_STAGE = "0.5.0-freeze-draft"`)
- **공개 API 인벤토리**: [PUBLIC_API_INVENTORY.json](PUBLIC_API_INVENTORY.json) (`41`개 Core 공개 헤더, `428`개 심볼)

## 1. 동결 대상 공개 계약 (`1.0.0` 이후 하위 호환 보증)

1. **버전 및 Freeze 식별자 (`<graphics-ui/core/version.hpp>`)**:
   - `GUI_VERSION_MAJOR`, `GUI_VERSION_MINOR`, `GUI_VERSION_PATCH`, `GUI_API_FREEZE_STAGE`
   - `graphics_ui::core::version`, `graphics_ui::core::api_freeze_stage`
2. **오류 및 소유 스레드 계약 (`<graphics-ui/core/core.hpp>`)**:
   - 모든 실패 가능 연산은 `graphics_ui::core::Result<T>` (`std::expected<T, ErrorCode>`)를 반환하며 예외로 실패를 숨기지 않는다.
   - `ComponentTree`, `StateStore`, `ApplicationHost`, `TextDocument`, `DesignerEngine`, `GameRuntimeHost`, `SdkRenderer`는 creating-thread(owner thread) 검증과 세대/리비전 토큰(`stale_handle`, `stale_frame`, `stale_viewport`, `stale_surface`) 검증을 보장한다.
   - 거부·부분 실패·예산 초과 시 직전 유효 상태와 수명을 원자적으로 보존한다.
3. **모듈 경계 (`GraphicsUI::Core` 순수성)**:
   - `GraphicsUI::Core`는 `INTERFACE_LINK_LIBRARIES`가 비어 있으며 Win32, X11, Wayland, AppKit, D3D12, Vulkan, Metal 헤더·타입을 일체 노출하지 않는다.
   - 모든 Core 공개 헤더는 비-`/utf-8` (MSVC CP949) 소비자 환경에서도 주석 줄 끝 깨짐 없이 컴파일된다(`audit_public_api.py --check` 강제).

## 2. `v1.1.0+` 크로스 플랫폼 확장을 위한 동결 확장 포인트

`1.0.0`은 Windows x64 (`Win32` + `D3D12`)를 공식 GA 플랫폼으로 출시하며, `1.1.0` (Linux) 및 `1.2.0` (macOS)은 아래 경계를 통해 **Core ABI 변경 없이(SemVer MINOR)** 플러그인처럼 연동한다.

| 확장 포인트 | Core/SDK 추상 계층 | `v1.0.0` (Windows) | `v1.1.0+` (Linux / macOS) |
| --- | --- | --- | --- |
| **OS 창·입력·DPI·IME** | `graphics_ui::core::ApplicationHost` | Win32 `HWND` + IMM32 + DirectWrite | X11/Wayland + XIM/PangoFT2 (`v1.1.0`), AppKit (`v1.2.0`) |
| **GPU 렌더러 RHI** | `graphics_ui::sdk::Renderer` (`GraphicsSDK` RHI) | `Backend::d3d12` (Push Constants, Dynamic Offsets, Stencil, Concurrent Creation) | `Backend::vulkan` (`v1.1.0`), `Backend::metal` (`v1.2.0`) |
| **미지원 기능 계약** | `ErrorCode::unsupported_backend` / `unsupported_capability` | Linux/macOS 백엔드 명시 거부 | 미지원 하드웨어 기능 명시 거부 |
| **패키지 소비** | `find_package(GraphicsUI 1.0.0 EXACT)` | `GraphicsUI::Core` (0 OS/GPU 의존성) | 동일 타깃·헤더 100% 유지 |

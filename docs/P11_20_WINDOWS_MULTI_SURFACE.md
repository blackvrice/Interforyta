# P11-20 Windows D3D12 다중 Surface / Swapchain 독립 세션·세대·Zero-Extent·Multi-In-Flight 보고서

## 1. 작업 범위 및 `P11-07`과의 경계
- **`P11-20` (완료 — Windows D3D12 범위):** `P11-07`("다중 Surface/Swapchain")의 Windows Win32 + D3D12 계층 구현 및 WARP/물리 GPU 실측 검증을 독립 ID로 분리 완료했다.
- **`P11-07` (미진행 유지):** Vulkan(Linux 물리 GPU)·Metal(macOS)·3 OS 공통 Host(`P11-05`/`P11-06`/`P11-11`) 선행 및 다중 OS 실제 화면 수용 요건은 완화하거나 우회하지 않고 `planned` 상태로 보존한다.

## 2. 구현 내용
- [include/graphics-ui/sdk/renderer.hpp](../include/graphics-ui/sdk/renderer.hpp):
  - `ErrorCode::stale_surface` 추가 (기존 오류 코드 순서·값 불변).
  - 소유자/ID 검증형 `SurfaceHandle` 및 창별 상태 조회용 `SurfaceState`(`width`, `height`, `dpi_scale`, `session_generation`, `suspended`, `pending_frames`) 추가.
  - `Renderer` 다중 Surface 공개 API 추가: `createSurface`, `surfaceState`, `resizeSurface(SurfaceHandle, ...)`, `setSurfaceDpi`, `retireSurfaceFrames(SurfaceHandle)`, `destroySurface`, `submitSurfaceFrame(SurfaceHandle, ...)`, `presentSurface(SurfaceHandle, ...)`, `presentProfiledSurface(SurfaceHandle, ...)`.
  - `RendererResourceStatistics::active_surfaces` 추가.
  - 기존 단일-surface API(`attachSurface` / `resizeSurface(w, h)` / `retireSurfaceFrames()` / `detachSurface()` / `submitSurfaceFrame` / `presentSurface` / `presentProfiledSurface`)는 내부 통합 테이블의 `legacy_surface_id`를 통해 **100% 하위 호환 유지**.
- [src/sdk/renderer.cpp](../src/sdk/renderer.cpp):
  - `PendingFrame::surface_id` 도입으로 창별 독립 in-flight 드레인·취소(`waitSurfaceFrames(AttachedSurface&)`, `cancelSurfaceFrames(surface_id)`) 및 `resize()` 직전 해당 surface 전용 `surface_timing` 해제 구현.
  - Zero-extent / minimize(`width == 0 || height == 0`) 시 swapchain 안전 해제 및 `suspended=true` 전환, `submitSurfaceFrame`/`presentSurface` 거부(`invalid_state`), 이후 non-zero `resizeSurface`로 swapchain 복구 및 `session_generation` 증가.
  - 중복 HWND 등록 거부(`invalid_state`), 빈 핸들(`invalid_argument`), 타 렌더러 핸들(`wrong_device`), 파괴된 핸들(`stale_surface`) 검증.
  - `rebuildLostDevice()`가 모든 등록된 non-suspended surface의 swapchain을 원자적으로 재생성하고 `session_generation`을 증가시키도록 확장.
- [tests/sdk_multi_surface_tests.cpp](../tests/sdk_multi_surface_tests.cpp) 및 [CMakeLists.txt](../CMakeLists.txt):
  - 숨김 Win32 창 3개(A/B/C)를 이용한 부정 입력·타 렌더러 거부·중복 HWND 거부·Zero-extent 생성/거부/복원/재최소화/파괴·4프레임 교차 multi in-flight 중 A만 독립 resize 시 A 티켓만 `stale_frame` 거부 및 B 티켓 정상 완료·12회 교차 resize + 서로 다른 DPI(`1.0x`/`1.25x`/`1.5x`/`2.0x`) + 동시 `presentSurface`/`submitSurfaceFrame` 픽셀 오라클·종료 후 `active_surfaces == 0` 및 `native_resources == 0` 검증 추가.

## 3. 실제 검증 결과

| 검증 항목 | 환경 / 조건 | 결과 | 핵심 수치 |
|---|---|---|---|
| `sdk_adapter_warp_multi_surface` (CTest) | Windows D3D12 WARP (`Microsoft Basic Render Driver`), `validation=true` | **PASS** | `compared_pixels=1,695,600`, `active_surfaces=0`, `native_resources=0 (baseline=0)` |
| `gui_sdk_multi_surface_tests.exe --hardware --validation` | Windows 물리 GPU (`NVIDIA GeForce GTX 1660 SUPER`), `validation=true` | **PASS** | `compared_pixels=1,695,600`, `active_surfaces=0`, `native_resources=0 (baseline=0)` |
| `ctest -R "^sdk_adapter_warp_"` (전체 SDK 회귀) | `out/p15-18-sdk-win`, D3D12 WARP `validation=true` | **11/11 PASS** | 기존 단일-surface/lifetime/command reuse/external surface 회귀 0 |
| `py tools/audit_public_api.py --check` | 공개 Core API 경계 감사 | **PASS** | `41 headers, 428 symbols, violations=0` |

## 4. 남은 범위
- Vulkan(Linux 물리 GPU) 및 Metal(macOS) 백엔드 다중 Surface/Swapchain과 실제 다중 모니터 화면 수용은 상위 `P11-07`에서 `P11-05`/`P11-06`/`P11-11` 충족 후 진행한다.

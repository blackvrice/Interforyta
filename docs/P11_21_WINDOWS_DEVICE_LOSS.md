# P11-21 Windows D3D12 Device Lost / 재연결 · 외부 Host Context 교체 · Asset 재등록 보고서

## 1. 작업 범위 및 `P11-08`과의 경계
- **`P11-21` (완료 — Windows D3D12 fault injection 범위):** `P11-08`("Device lost/재연결")의 Windows D3D12 계층 구현 및 WARP fault-injection(`enableDeviceLossTesting` / `removeForTesting`) 검증을 독립 ID로 분리 완료했다.
- **`P11-08` (미진행 유지):** Vulkan(Linux 물리 GPU)·Metal(macOS) 선행(`P11-05`/`P11-06`) 및 실제 물리 GPU TDR/loss·ASan 정리 요건은 우회하지 않고 `planned` 상태로 보존한다.

## 2. 구현 내용
- [include/graphics-ui/sdk/renderer.hpp](../include/graphics-ui/sdk/renderer.hpp) 및 [src/sdk/renderer.cpp](../src/sdk/renderer.cpp):
  - **`Renderer::replaceExternalContext(ExternalDeviceContext context)` 추가:**
    - `DeviceOwnership::host` 전용 (owned renderer 호출 시 `ErrorCode::invalid_state` 거부).
    - 새 `device`/`queue`/`submit`/`user_data`/백엔드/어댑터/validation/`checkStatus()` 및 파이프라인 생성을 사전 검증한 뒤 원자적으로 교체(실패 시 기존 상태 및 `device_generation` 롤백 보존).
    - 성공 시 UI가 보유하던 이전 `external_device` `shared_ptr` 참조만 깔끔히 해제(호스트 장치를 UI가 임의로 파괴하지 않음), `pending`/`surface_timing`/`image_registry`/캐시 정리, 등록된 폰트 ID 매핑 보존, `++device_generation`으로 이전 세대의 모든 `FrameTicket`·`ViewportImage`·`core::ImageHandle`을 자동 무효화.
  - **`rebuildLostDevice()` 보강:** 다중 Surface swapchain 원자적 재생성 + `image_registry.clear()` + `session_generation`/`device_generation` 증가.
- [tests/sdk_device_loss_tests.cpp](../tests/sdk_device_loss_tests.cpp) 및 [CMakeLists.txt](../CMakeLists.txt):
  - **시나리오 1 (Owned 다중 Surface + Asset 재등록 복구):** D3D12 WARP `validation=true` + `enable_device_loss_testing=true`, 숨김 2창(A `240x160 @ 1.0x`, B `300x200 @ 1.25x`) + `ViewportImage` + `registerFont` 텍스트 + in-flight 티켓 2개 → `removeDeviceForTesting()` → `device_lost` 감지 → `recoverDevice()` → 이전 세대 `FrameTicket`(`stale_frame`)·`ViewportImage`(`stale_viewport`) 거부 → `ViewportImage` 재등록 후 양 창 `98,400` 픽셀 100% exact 일치(max delta 0) → 종료 후 `active_surfaces=0`, `native_resources == baseline(0)`.
  - **시나리오 2 (External Host Fault Injection + Context 교체):** 호스트 `gfx::createDevice(enableDeviceLossTesting=true)` + `Renderer::createExternal` + `registerExternalImage` + `uploadViewport` → `host_dev1->removeForTesting()` → UI `device_lost` 감지 및 `recoverDevice()` `unsupported_capability` 거부 → lost context 교체 거부(롤백) → 호스트 `recover()` 후 `replaceExternalContext(ctx2)` → **`host_dev1.use_count() == 1`**(비파괴 확인) · `device_generation == 2` → 이전 `ImageHandle`(`stale_image`)·`ViewportImage`(`stale_viewport`) 거부 → 새 장치 Asset 재등록 후 `4,096` 픽셀 100% exact 일치(max delta 0) → `Renderer` 파괴 후 `host_dev2.use_count() == 1`.

## 3. 실제 검증 결과 (Platform-Supported Fault Injection, WARP `validation=true`)

| 검증 항목 | 환경 / 조건 | 결과 | 핵심 수치 |
|---|---|---|---|
| `sdk_adapter_warp_device_loss` (CTest) | Windows D3D12 WARP, `validation=true`, fault injection | **PASS** | `owned_recovered_pixels=98,400`, `external_recovered_pixels=4,096`, 합계 **`102,496` exact pixels (max delta 0)** |
| `ctest -R "^sdk_adapter_warp_"` (전체 SDK 회귀) | `out/p15-18-sdk-win`, D3D12 WARP `validation=true` | **12/12 PASS** | 기존 11종 + 신규 `sdk_adapter_warp_device_loss` 모두 통과 |
| `py tools/audit_public_api.py --check` | 공개 Core API 경계 감사 | **PASS** | `41 headers, 428 symbols, violations=0` |

## 4. 구분 및 남은 범위
- 본 검증은 D3D12 WARP의 **platform-supported fault injection (`enableDeviceLossTesting`)** 기반이며, 실제 물리 GPU TDR/장치 제거 및 Vulkan/Metal 복구는 상위 `P11-08`에서 다중 OS 선행 충족 후 별도 수용한다.

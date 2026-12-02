# P19-13: Windows 독립 외부 consumer 수용 검증 (`P19-03` Windows 범위)

- **작성일**: 2026-12-02
- **작업 ID**: `P19-13` (상위 멀티 OS 작업 `P19-03`의 Windows x64 MSVC Release + 설치 패키지 + D3D12 `SdkRenderer` 범위 분리 완료; 상위 `P19-03`은 Linux Vulkan / macOS Metal 3-OS 매트릭스 및 `P19-02`/`P11-10`/`P17-07` 선행 보존으로 `planned` 유지)
- **산출물**:
  - 5종 컴포넌트 독립 외부 소비자 스위트: [tests/external-entrypoints-consumer/CMakeLists.txt](../tests/external-entrypoints-consumer/CMakeLists.txt) (`consumer_core`, `consumer_controls`, `consumer_text`, `consumer_designer`, `consumer_game_runtime`)
  - 격리 검증·감사·매니페스트 도구: [tools/verify_p19_external_consumers.py](../tools/verify_p19_external_consumers.py), [tests/test_p19_external_consumers.py](../tests/test_p19_external_consumers.py)
  - 봉인 매니페스트: [external_consumers_manifest.json](../benchmarks/results/phase19/2026-12-02/win-external-consumers-01/external_consumers_manifest.json) (`manifest_sha256`: `98a7ebe99a09...`)

## 1. 격리 설치 및 소스 경로 누출 감사

- `cmake --install out/p15-18-sdk-win --component Core --prefix <temp>/install`로 리포지토리 밖 임시 디렉터리에 설치.
- 설치된 CMake 패키지(`GraphicsUIConfig.cmake`, `GraphicsUITargets.cmake`) 감사:
  - 리포지토리 소스 경로 누출: **`0`건**
  - 비-Core 타깃(`GraphicsSDK::Core`, `GraphicsUI::Research`, `GraphicsUI::SdkRenderer`) 누출: **`0`건**
  - `GraphicsUI::Core` `INTERFACE_LINK_LIBRARIES`: **비어 있음 (`[]`)**

## 2. 5종 설치 진입점 독립 Clean Build & CTest 결과

`tests/external-entrypoints-consumer/`를 리포지토리 밖 임시 디렉터리로 복사해 `find_package(GraphicsUI 0.0.1 EXACT CONFIG REQUIRED)`만으로 Ninja Release 빌드(`/utf-8 /W4`, 0 warnings) 및 `ctest` 실행:

| 진입점 | 테스트 결과 |
| --- | --- |
| `Core` (`consumer_core`) | `entrypoint_core PASS (tree_rev=1, draws=1)` |
| `Controls` (`consumer_controls`) | `entrypoint_controls PASS (controls=6, virtual_visible=22)` |
| `Text` (`consumer_text`) | `entrypoint_text PASS (lines=4, syntax_spans=4)` |
| `Designer` (`consumer_designer`) | `entrypoint_designer PASS (nodes=2, final_rev=4)` |
| `GameRuntime` (`consumer_game_runtime`) | `entrypoint_game_runtime PASS (ir_draws=4, owner_restored=true)` |

## 3. Windows D3D12 `SdkRenderer` 외부 계약 회귀 (WARP validation-on)

- `ctest --test-dir out/p15-18-sdk-win -R "^sdk_adapter_warp_(external_context|external_surface|multi_surface|device_loss)$"` **4/4 PASS**:
  - `sdk_adapter_warp_external_surface` (1.00 sec)
  - `sdk_adapter_warp_external_context` (1.81 sec)
  - `sdk_adapter_warp_multi_surface` (1.04 sec)
  - `sdk_adapter_warp_device_loss` (3.58 sec)

## 4. 플랫폼·의존성 지원 현황 및 검증 요약

- **지원(검증됨)**: `windows_x64_core_installed`, `windows_x64_d3d12_sdk_renderer`
- **미지원(명시)**: `linux_vulkan_external_consumer` (`unverified_explicit`), `macos_metal_external_consumer` (`unverified_explicit`)
- **실행 검증**:
  - `py tools/verify_p19_external_consumers.py --write --check`: **PASS** (`sha256=98a7ebe99a09`, `entrypoints=5/5`, `sdk_external=4/4`, `source_leaks=0`)
  - `py tests/test_p19_external_consumers.py`: **3/3 PASS** (`0.009s`)
  - `py tools/audit_public_api.py --check`: **PASS** (`version=0.0.1`, `headers=41`, `symbols=428`, `violations=0`)

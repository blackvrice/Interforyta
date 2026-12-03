# `v0.5.0` 마일스톤 보고서 (`P19-14`): `1.0` API/ABI Freeze 초안 및 안정성·크로스 플랫폼 경계 게이트

- **작성일**: 2026-12-03
- **작업 ID**: `P19-14` ([버전 개발 로드맵](VERSION_ROADMAP.md) `v0.5.0`)
- **버전 및 Freeze 식별자**: `GraphicsUI` `0.4.0` → **`0.5.0`** (`GUI_API_FREEZE_STAGE = "0.5.0-freeze-draft"`, `GraphicsSDK 0.5.0` `681f0b33` 기반)
- **산출물**:
  - API Freeze 명세: [PUBLIC_API_FREEZE_0_5.md](PUBLIC_API_FREEZE_0_5.md)
  - 게이트 검증기 및 단위 테스트: [verify_v050_api_freeze_gate.py](../tools/verify_v050_api_freeze_gate.py), [test_v050_api_freeze_gate.py](../tests/test_v050_api_freeze_gate.py)
  - 봉인 매니페스트: [v050_freeze_manifest.json](../benchmarks/results/phase19/2026-12-03/v050-api-freeze-gate-01/v050_freeze_manifest.json) (`manifest_sha256`: `f983f5fcac18...`)

## 1. 주요 구현 사항

1. **공개 버전 및 Freeze 식별자 동결 ([GraphicsUIVersion.hpp.in](../cmake/GraphicsUIVersion.hpp.in))**:
   - `GUI_API_FREEZE_STAGE "0.5.0-freeze-draft"` 및 `graphics_ui::core::api_freeze_stage` 추가.
   - [core_api_compat_probe.cpp](../tests/core_api_compat_probe.cpp)에서 `0.5.0` 버전·매크로·Freeze 단계 정적 검증.
2. **크로스 플랫폼 확장 경계 명세 ([PUBLIC_API_FREEZE_0_5.md](PUBLIC_API_FREEZE_0_5.md))**:
   - `v1.0.0` Windows x64 GA 출시 이후 `v1.1.0` (Linux Vulkan/X11/Wayland) 및 `v1.2.0` (macOS Metal/AppKit)을 **Core ABI 변경 없이** 연동하기 위한 4대 확장 포인트(`ApplicationHost`, `SdkRenderer`, `ErrorCode::unsupported_*`, `GraphicsUI::Core` 0 OS/GPU 의존성) 고정.
3. **`GraphicsSDK 0.5.0` 기반 Windows 안정성 게이트 검증**:
   - `gui_sdk_game_hud.exe --soak-sec 10` (물리 GPU NVIDIA GeForce GTX 1660 SUPER + 10초 유휴) 실측: `frames=247`, `frame_p50_ms=11.380`, `ws_drift_mib=3.254`, **`gdi_delta=0`**, **`user_delta=0`**, `idle_wakeups=1`. (기존 300+20초 봉인 증거 `P11-09`는 불변 보존)

## 2. 실제 검증 결과 (Windows x64 · MSVC 19.44 · Release)

| 검증 항목 | 결과 | 세부 지표 |
| --- | --- | --- |
| Freeze & 안정성 게이트 (`verify_v050_api_freeze_gate.py --write --check`) | **PASS** | `sha256=f983f5fcac18`, `os_gpu_boundary_violations=0`, `ctests=15/15`, `ws_drift_mib=3.254`, `gdi_delta=0`, `user_delta=0` |
| Core ABI 프로브 + `sdk_adapter_warp_*` CTest | **15/15 PASS** | `v0.2.0` modern RHI + `v0.3.0` stencil/concurrent 포함 전체 통과 |
| `0.5.0` 설치 Core 튜토리얼 (`test_p19_docs_and_tutorial.py`) | **4/4 PASS** | `GraphicsUI 0.5.0 quickstart OK (root=264x64)` |
| 공개 API 경계 감사 (`test_p19_public_api_audit.py`) | **3/3 PASS** | `version=0.5.0`, `headers=41`, `symbols=428`, `violations=0` |
| Freeze 게이트 단위 테스트 (`test_v050_api_freeze_gate.py`) | **2/2 PASS** | SHA-256 무결성 + 경계 위반 변조 거부 |

## 3. 다음 마일스톤
- **`v1.0.0` (Windows GA)**: `SemVer 1.0.0` 정식 버전 확정, `GraphicsUI-1.0.0-win64.zip` 포터블 배포 번들 + `find_package(GraphicsUI 1.0.0 EXACT)` 최종 검증 및 Windows 1.0 GA 릴리스 게이트 100% PASS.

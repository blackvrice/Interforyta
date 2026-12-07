# P17-11 ~ P17-15: GameRuntime Core 확장 계약 및 Windows D3D12 외부 타깃·XInput 검증

- **작성일**: 2026-12-08
- **대상 ID**: `P17-11`(Data-Only GXML/IR Restricted Registry), `P17-12`(메모리/CPU 예산 상한·계측·롤백), `P17-13`(반응형 다중 해상도/종횡비 HUD), `P17-14`(외부 게임 타깃 Zero-Copy World-Space UI D3D12 합성), `P17-15`(2D Focus Graph·Keyboard 독립성·Stuck Input 0·Windows XInput 브리지)
- **상위 항목 보존**: `P17-01`~`P17-07`은 멀티 OS 실기(Linux 물리 Vulkan, macOS Metal), 물리 게임패드 하드웨어 입력(`connected_pads=[]`) 및 미완료 선행(`P11-10`, `P11-11`, `P12-11`, `P13-06`, `P14-05`, `P14-07`) 보존 원칙에 따라 `planned` 유지.

## 1. 구현 요약

| ID | 대응 상위 | 구현 파일 | 핵심 계약 |
| --- | --- | --- | --- |
| `P17-11` | `P17-01` | [game_runtime.hpp](../include/graphics-ui/core/game_runtime.hpp), [game_runtime.cpp](../src/core/game_runtime.cpp) | `mountCoreDocument()`, `mountDocumentIr()` 추가. `allowed_document_kinds`·`allowed_commands`·`forbid_external_uri_schemes`(`http://`, `https://`, `ftp://`, `file://`, `ws://`, `wss://`, `..`, 드라이브 절대경로) 강제 및 위반 시 직전 마운트 상태 100% 보존. |
| `P17-12` | `P17-02` | [game_runtime.hpp](../include/graphics-ui/core/game_runtime.hpp), [game_runtime.cpp](../src/core/game_runtime.cpp) | `GameUiBudget::max_memory_bytes`, `GameRuntimeBudgetMetrics`, `checkCpuBudget()`, `steady_clock` 기반 마운트/레이아웃 CPU 시간 계측 및 예산 초과 시 `ErrorCode::limit_exceeded` 원자적 롤백. |
| `P17-13` | `P17-03` | [game_runtime.hpp](../include/graphics-ui/core/game_runtime.hpp), [game_runtime.cpp](../src/core/game_runtime.cpp), [examples/game-hud/main.cpp](../examples/game-hud/main.cpp) | `HudScaleMode`(`fit_min`/`fit_width`/`fit_height`/`pixel_exact`) 및 `HudResponsiveRule`(폭·종횡비 브레이크포인트별 가시성·앵커·크기 오버라이드) 지원. 6종 해상도(`1280x720`, `1920x1080`, `3840x2160`, `1024x768`, `2560x1080`, `720x1280`) 검증. |
| `P17-14` | `P17-04` | [tests/sdk_external_image_tests.cpp](../tests/sdk_external_image_tests.cpp) | 호스트 게임 엔진 소유 D3D12 Device/Queue/RGBA8 64×64 백버퍼에 `Renderer::createExternal` + `submitExternalFrame`으로 World-Space 3D UI 투영·오클루전·피킹 결과를 Zero-Copy(`readback_bytes=0`, `texture_upload_bytes=0`) 직접 합성 검증. |
| `P17-15` | `P17-05` | [game_runtime.hpp](../include/graphics-ui/core/game_runtime.hpp), [game_runtime.cpp](../src/core/game_runtime.cpp), [examples/game-hud/main.cpp](../examples/game-hud/main.cpp) | `HudFocusLinks` 명시적 링크 + 2D 좌표 공간 탐색(`handleGamepadKey`), 키보드 독립 탐색(`handleKeyboardNavigation`), `pressGamepadKey`/`releaseGamepadKey`/`setPointerCapture` 및 `closeOverlay()` 시 `hasStuckInput()==false` 보장, Windows `XInputGetState` 동적 로드 브리지(`Win32XInputGamepad`). |

## 2. 실제 검증 결과 (2026-12-08, Windows x64 MSVC 19.44 Release)

| 검증 대상 | 명령 | 결과 |
| --- | --- | --- |
| D3D12 WARP (validation-on) Game HUD | `out\p15-18-sdk-win\gui_sdk_game_hud.exe --verify --warp` | **PASS** (`16:9 changed_pixels=108490`, `4:3 pixels=786432`, `21:9 pixels=2764800`, `xinput_api=ok`, `physical_pad=none`, `minimap_stencil_px=5408`, `concurrent_icons=4`) |
| D3D12 물리 GPU (GTX 1660 SUPER) Game HUD | `out\p15-18-sdk-win\gui_sdk_game_hud.exe --verify` | **PASS** (`16:9 changed_pixels=108486`, `4:3 pixels=786432`, `21:9 pixels=2764800`, `xinput_api=ok`, `physical_pad=none`, `minimap_stencil_px=5408`, `concurrent_icons=4`) |
| D3D12 WARP 외부 게임 타깃 Zero-Copy World-Space UI | `out\p15-18-sdk-win\gui_sdk_external_image_tests.exe --warp` | **PASS** (`checks=1141`, `exact_pixels=944`, `blend_pixels=256`, `max_delta=0`, `zero_copy=pass`, `lifetime=pass`, `validation=pass`) |
| D3D12 물리 GPU (GTX 1660 SUPER) 외부 게임 타깃 Zero-Copy World-Space UI | `out\p15-18-sdk-win\gui_sdk_external_image_tests.exe --hardware` | **PASS** (`checks=1141`, `exact_pixels=944`, `blend_pixels=256`, `max_delta=0`, `zero_copy=pass`, `lifetime=pass`, `validation=pass`) |
| CTest 직렬 검증 | `ctest --test-dir out/p15-18-sdk-win --output-on-failure -R "^(sdk_game_hud_warp\|sdk_adapter_warp_external_images)$"` | **2/2 PASS** (`1.22s`) |
| 경량 Core 설치·외부 소비자·매니페스트 봉인 | `py tools/verify_p17_game_runtime_distribution.py --write --check ... --manifest benchmarks/results/phase17/2026-12-08/win-game-runtime-dist-02/game_runtime_manifest.json` | **PASS** (`sha256=e797413a205b`, `ir_bytes=529`, `ide_deps=0`, `sandbox_apis=0`, `viewports=6`, `stuck_input=0`, `layout_p95_us=0.3`) |
| 배포 매니페스트 단위 테스트 | `py tests/test_p17_game_runtime_distribution.py` | **3/3 PASS** (`0.033s`) |
| 공개 API/ABI 경계 감사 | `py tools/audit_public_api.py --check` | **PASS** (`version=1.0.0`, `headers=67`, `symbols=661`, `violations=0`) |

## 3. 환경 한계 및 미실행 범위 (투명 분리)

- **Linux 물리 Vulkan / X11 / Wayland** 및 **macOS Metal / AppKit**: 현재 Windows 단독 호스트 환경으로 미실행(`P17-04`/`P17-06`/`P17-07` 상위 수용 조건 보존).
- **실제 물리 게임패드 하드웨어 입력**: 현재 호스트에 연결된 XInput 장치 없음(`xinput1_4.dll connected_pads=[]`). XInput API 로드 및 fake pad 시퀀스·2D Focus Graph·Stuck Input 0 검증 완료, 물리 패드 실기 확인은 `P17-05`/`P17-07`에 보존.
- **신규 봉인 증거**: [game_runtime_manifest.json](../benchmarks/results/phase17/2026-12-08/win-game-runtime-dist-02/game_runtime_manifest.json) (기존 `2026-12-02` 증거 불변 보존).

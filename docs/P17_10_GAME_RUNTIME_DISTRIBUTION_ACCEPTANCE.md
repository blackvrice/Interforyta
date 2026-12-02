# P17-10: 경량 GameRuntime 배포 경로 및 Windows 게임 수용 검증 (`P17-06` / `P17-07` Windows 범위)

- **작성일**: 2026-12-02
- **작업 ID**: `P17-10` (상위 멀티 OS 작업 `P17-06`, `P17-07`의 Windows Win32+D3D12 및 설치 패키지 독립 소비자 범위 분리 완료; 상위 항목은 Linux Vulkan / macOS Metal / 물리 게임패드 장치 수용 및 `P12-11`/`P13-06` 선행 보존을 위해 `planned` 유지)
- **산출물**:
  - 독립 외부 게임 소비자 프로젝트: [tests/game-runtime-consumer/CMakeLists.txt](../tests/game-runtime-consumer/CMakeLists.txt), [main.cpp](../tests/game-runtime-consumer/main.cpp), [hud.gxml](../tests/game-runtime-consumer/hud.gxml), [hud.gcss](../tests/game-runtime-consumer/hud.gcss)
  - 검증·감사·매니페스트 도구: [tools/verify_p17_game_runtime_distribution.py](../tools/verify_p17_game_runtime_distribution.py), [tests/test_p17_game_runtime_distribution.py](../tests/test_p17_game_runtime_distribution.py)
  - 봉인 매니페스트: [game_runtime_manifest.json](../benchmarks/results/phase17/2026-12-02/win-game-runtime-dist-01/game_runtime_manifest.json) (`manifest_sha256`: `f4bd7ebf4f7c...`)

## 1. 경량 배포 패키지 감사 (`P17-06` Windows 범위)

- `cmake --install out/p15-18-sdk-win --component Core --prefix out/p17-10-core-install`로 경량 `GraphicsUI::Core` 0.0.1 패키지만 독립 설치.
- **패키지 의존성 감사 결과**:
  - 설치 라이브러리: `GraphicsUICore.lib` 단독 (IDE·Designer·SDK·Research 타깃 누출 `0`건, `INTERFACE_LINK_LIBRARIES` 비어 있음).
  - 공개 Core 헤더(`42`개, 생성 `version.hpp` 포함) 전체 스캔 결과 **Sandbox 전용 API `0`건**.
- **범용 게임 HUD Data IR 컴파일**:
  - `tools/gxmlc.py --validate` 및 `--compile-ir`로 `hud.gxml` + `hud.gcss` → `generic_game_hud.guir` (`529 bytes`, SHA-256 `03dacb115809...`) 생성.
- **완전 독립 Clean Build & CTest**:
  - 외부 빌드 디렉터리(`out/p17-10-game-consumer-build`)에서 `find_package(GraphicsUI 0.0.1 EXACT CONFIG REQUIRED)`만으로 Ninja Release 빌드(`/utf-8 /W4`, 0 warnings) 및 `ctest` 통과:
    - `game_runtime_consumer PASS (ir_draws=4, viewports=3, world_picked=enemy-front, gamepad_owner_restored=true, sandbox_api=0)`

## 2. 게임 수용 계약 및 GCSS 정책 (`P17-07` Windows 범위)

1. **Data-Only 권한 화이트리스트**: `requests_native_code`, `requests_filesystem`, `requests_network` 및 미등록 에셋(`unauthorized_tex`)·미등록 이벤트(`hud.unauthorized`) 명시 거부 및 직전 마운트 상태(`revision=1`, `nodes=4`) 보존.
2. **예산 상한 및 롤백**: `max_nodes=8`, `max_texture_bytes=2 MiB`, `max_event_queue=4`, `max_events_per_frame=2` 초과 시 거부 및 기존 상태 보존.
3. **다중 해상도 Safe Area & `no-hidden-capture`**: `16:9 (1280x720)`, `4:3 (1024x768)`, `21:9 (2560x1080)` 3종 뷰포트 배치 및 빈 공간 클릭 관통(`game_world` 소유권 유지).
4. **World-Space 3D UI**: 4x4 투영, 씬 깊이(`0.50`) 오클루전(`enemy-occluded`), 카메라 후방 컬링(`enemy-behind`), 최전경 피킹(`enemy-front`) 검증.
5. **Gamepad 소유권 전환**: `gui_overlay` 진입 → `dpad_down` → `confirm` → `cancel` 즉시 `game_world` 복귀.
6. **Windows D3D12 3D+HUD+World-Space 레퍼런스 실행**:
   - WARP (`gui_sdk_game_hud.exe --verify --warp`): **PASS** (`16:9 changed_pixels=108490, 4:3 pixels=786432`)
   - 물리 GPU NVIDIA GeForce GTX 1660 SUPER (`gui_sdk_game_hud.exe --verify`): **PASS** (`16:9 changed_pixels=108486, 4:3 pixels=786432`)
7. **백엔드·GCSS 지원 및 미지원 명시**:
   - 지원(검증됨): Windows Win32 + D3D12 (WARP + GTX 1660 SUPER), GCSS Game/Native/Graphics Core 프로파일.
   - 미지원(명시): Linux Vulkan/X11/Wayland(`unverified_explicit`), macOS Metal/AppKit(`unverified_explicit`), 네이티브 스크립트·파일/네트워크 페치·OS 창 크롬 임의 조작·Sandbox 전용 훅(`0`건).

## 3. 검증 명령 요약

| 항목 | 명령 | 결과 |
| --- | --- | --- |
| 설치·감사·외부 빌드·D3D12·매니페스트 | `py tools/verify_p17_game_runtime_distribution.py --write --check` | **PASS** (`sha256=f4bd7ebf4f7c`, `ir_bytes=529`, `ide_deps=0`, `sandbox_apis=0`) |
| 매니페스트·변조·Sandbox 감사 단위 테스트 | `py tests/test_p17_game_runtime_distribution.py` | **3/3 PASS** (`0.025s`) |
| 공개 API 경계 감사 | `py tools/audit_public_api.py --check` | **PASS** (`version=0.0.1`, `headers=41`, `symbols=428`, `violations=0`) |

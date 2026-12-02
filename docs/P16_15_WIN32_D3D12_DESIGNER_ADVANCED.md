# P16-15: Windows Win32+D3D12 Designer 고급 편집 기능 통합 (`P16-03`~`P16-08` Windows 범위)

- **작성일**: 2026-12-02
- **작업 ID**: `P16-15` (상위 멀티 OS 작업 `P16-03`, `P16-04`, `P16-05`, `P16-06`, `P16-07`, `P16-08`의 Windows Win32+D3D12 범위 분리 완료; 상위 항목은 macOS/Linux 실기 및 멀티 OS 수용 기준을 보존하기 위해 `planned` 유지)
- **대상 파일**: [examples/designer/main.cpp](../examples/designer/main.cpp)

## 1. 구현 범위

`gui_sdk_designer.exe` (`examples/designer/main.cpp`)에 `P16-03`~`P16-08`의 핵심 편집·검증·미리보기·상태 저장 기능을 `graphics_ui::core::DesignerEngine` 기반으로 통합했다.

1. **`P16-03` 다중 선택 및 스냅 일괄 이동**
   - `toggleMultiSelect(node_id)` / `multiSelectedIds()`로 다중 노드 선택 목록 관리(미존재 노드 거부).
   - `moveMultiSelected(dx, dy)`로 선택된 모든 노드에 그리드 스냅 이동을 일괄 적용.
2. **`P16-04` 고유 ID 보장 안전 복제(Clone)**
   - `cloneSelectedNode()`가 현재 선택 노드의 태그와 `text` 속성을 추출하고, 기존 문서 노드와 충돌하지 않는 `<id>-copy-<seq>` 고유 ID를 생성해 최소 범위 패치(`DesignerEngine::applyPatches`)로 안전하게 삽입 후 신규 노드를 선택.
3. **`P16-05` 타입/값 검증 포함 속성 편집 및 롤백**
   - `applyValidatedColorProperty(node_id, prop, value)`가 엄격한 `#RRGGBB` 16진수 색상 형식을 검증하며, 잘못된 입력(예: `not-a-color`) 거부 시 `DesignerEngine` 리비전 및 기존 문서 상태를 무변경 보존.
4. **`P16-06` Design/Source 동기화 `stale_handle` 거부**
   - 외부/이전 리비전(`rev - 1`)으로 `setAttribute` 시도 시 `ErrorCode::stale_handle` 반환 및 최신 문서·리비전 보존 검증.
5. **`P16-07` Light/Dark 테마 및 DPI 프리뷰 + 잘못된 DPI 방어**
   - `ThemeMode::dark` / `ThemeMode::light` 전환 시 `buildFrame()` 전체 캔버스·패널·텍스트 팔레트 실시간 반영.
   - `setPreviewDpi(dpi)`가 비유한 값 및 범위 이탈(`< 0.5` 또는 `> 4.0`, 예: `0.0`, `9.0`)을 거부하고 직전 정상 DPI(`1.5x`)를 보존.
6. **`P16-08` 버전형(`GDES1`) Designer 상태 저장/복원 및 손상 파일 거부**
   - `saveDesignerState(path)` / `restoreDesignerState(path)`가 `GDES1` 버전 헤더, 프리셋(`desktop`/`tablet`/`mobile`), 테마(`dark`/`light`), DPI 백분율(`50..400`), 선택 노드를 직렬화/복원.
   - 잘못된 헤더(`CORRUPT`) 또는 비정상 값(`dpi=9999`)이 포함된 손상 파일 로드를 거부하고 직전 정상 상태를 보존.

## 2. 검증 결과

### 환경
- OS: Windows x64, MSVC 19.44 (`Visual Studio 2022`), Ninja Release (`out/p15-18-sdk-win`)
- GPU: Microsoft Basic Render Driver (WARP) 및 NVIDIA GeForce GTX 1660 SUPER (물리 GPU)

### 실행 명령 및 결과

| 검증 항목 | 실행 명령 | 결과 |
| --- | --- | --- |
| 빌드 | `cmake --build out/p15-18-sdk-win --target gui_sdk_designer -j 8` | **PASS** (0 errors, 0 warnings) |
| CTest 회귀 (`sdk_designer_*`) | `ctest --test-dir out/p15-18-sdk-win -R "^sdk_designer_(mvp\|ide_start_screen)_warp$" --output-on-failure` | **2/2 PASS** (`2.31 sec`) |
| 오프스크린 D3D12 (WARP) | `.\out\p15-18-sdk-win\gui_sdk_designer.exe --verify --warp` | **PASS** (`changed_pixels=215084`, `theme_dpi_changed_pixels=905039`, `nodes=5`, `multi_sel=2`, `state_restored=true`) |
| 오프스크린 D3D12 (물리 GPU GTX 1660 SUPER) | `.\out\p15-18-sdk-win\gui_sdk_designer.exe --verify` | **PASS** (`changed_pixels=215210`, `theme_dpi_changed_pixels=905039`, `nodes=5`, `multi_sel=2`, `state_restored=true`) |
| 공개 API 경계 감사 | `py tools/audit_public_api.py --check` | **PASS** (`version=0.0.1`, `headers=41`, `symbols=428`, `violations=0`) |

## 3. 한계 및 보존된 상위 요건

- 본 `P16-15`는 Windows Win32+D3D12(`WARP` + `GTX 1660 SUPER`) 오프스크린 검증 및 `DesignerEngine` 계약 범위만 완료한다.
- 상위 `P16-03`~`P16-08`의 macOS/Linux 네이티브 실행·수용 및 IDE 멀티 창 통합 수용 기준은 그대로 `planned` 상태로 보존한다.

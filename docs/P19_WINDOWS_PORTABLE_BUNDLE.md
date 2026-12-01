# P19-09 Windows 3종 제품 앱 + 오프라인 AOT + 재배치 가능 SDK 포터블 배포 번들 검증

- **작업 ID:** `P19-09` (상위 `P19-02` / `P19-07` Windows 포터블 배포 범위)
- **기준일:** 2026-12-01
- **패키저·검증기:** [package_windows_bundle.py](../tools/package_windows_bundle.py)
- **단위 테스트:** [test_p19_windows_bundle.py](../tests/test_p19_windows_bundle.py)
- **검증 리시트:** [bundle_verification_receipt.json](../benchmarks/results/phase19/2026-12-01/win-portable-bundle-01/bundle_verification_receipt.json)

## 1. 번들 구성 (`GraphicsUI-0.0.1-win64`)

- **파일 수 / 크기:** 77개 파일 · 비압축 `44,777,230` bytes (42.70 MiB) · 압축 `.zip` `6,211,897` bytes (5.92 MiB)
- **Zip SHA-256:** `6768b6698b21cb96...` (전체 해시는 리시트 JSON 참조)
- **포함 내역:**
  - `bin/`: `gui_sdk_ide.exe`, `gui_sdk_designer.exe`, `gui_sdk_game_hud.exe` (MSVC Release, D3D12)
  - `tools/`: 오프라인 GXML 0.2 AOT 컴파일러 6종 (`gxmlc.py`, `gxml_schema.py`, `gxml_core.py`, `gcss_syntax.py`, `gcss_core.py`, `gxml_ir.py`, `__pycache__` 배제)
  - `templates/ide-start-screen/`: `start_screen.{gxml,gcss,model.json}` + 결정적 AOT `.guir` & `.sourcemap.json`
  - `sdk/`: `cmake --install`로 배치된 재배치 가능(relocatable) `GraphicsUI::Core` CMake 패키지 및 라이선스
  - `licenses/`: `THIRD_PARTY_NOTICES.md`, `dependencies.lock.json`
  - `MANIFEST.sha256.json`, `README.txt`

## 2. 클린 격리 디렉터리 9종 검증 결과 (9/9 PASS)

압축 아카이브(`out/p19-09-dist/GraphicsUI-0.0.1-win64.zip`)를 소스 저장소와 완전히 분리된 임시 디렉터리로 해제해 실행했다:

| 검증 항목 | 결과 | 비고 |
|---|---|---|
| `manifest_integrity` | **PASS** | 77개 파일 크기·SHA-256·미등록 파일·경로 탈출 0건 |
| `ide_warp` | **PASS** | 격리 CWD에서 D3D12 WARP `gui_sdk_ide.exe --verify --warp` 통과 |
| `designer_start_screen_warp` | **PASS** | 동봉 템플릿 `start_screen.{gxml,gcss}` D3D12 WARP 검증 통과 |
| `game_hud_warp` | **PASS** | `gui_sdk_game_hud.exe --verify --warp` 16:9 + 4:3 검증 통과 |
| `ide_hardware_swapchain_smoke` | **PASS** | 물리 GPU + 숨김 HWND D3D12 SwapChain 기동/250ms 유휴 통과 |
| `offline_gxml_aot_parity` | **PASS** | 번들 내 `tools/gxmlc.py` 재컴파일 `.guir` SHA-256 100% 일치 |
| `relocated_sdk_consumer` | **PASS** | 재배치된 `sdk/` 대상 독립 `find_package(GraphicsUI)` 빌드·CTest 1/1 PASS |
| `tamper_detection_negative` | **PASS** | `README.txt` 변조 시 매니페스트 무결성 검증 정상 거부 |
| `uninstall_data_boundary` | **PASS** | 번들 디렉터리 삭제 시 외부 사용자 데이터 파일 100% 보존 |

## 3. 단위 테스트 및 한계

- **단위 테스트:** `py tests/test_p19_windows_bundle.py` **4/4 PASS** (정상 통과, 변조 거부, 누락/미등록 파일 거부, `../` 경로 탈출 거부)
- **상위 `P19-02`/`P19-07` 잔여:** Linux/macOS 패키지 설치·검증, MSI/NSIS 네이티브 OS 설치/업그레이드 마법사, 상위 `P19-01`/`P19-06`은 별도 범위로 남아 `P19-02`와 `P19-07`은 `planned` 상태를 유지한다.

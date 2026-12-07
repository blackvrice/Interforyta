# P35-07: 정식 SDK 컴포넌트별 선택 패키징 및 3-OS 배포 매트릭스 보고서

- **작업 ID**: `P35-07`
- **검증 일자**: `2026-12-08`
- **SDK 버전**: `GraphicsUI 1.0.0`
- **검증 스위트**: `tests/test_p35_sdk_packaging_matrix.py` (`2/2 OK`, `30.094s`)
- **원시 매니페스트**: `benchmarks/results/phase35/2026-12-08/p35-07-sdk-packaging-matrix/matrix_manifest.json`

## 1. CMake 선택 설치 컴포넌트 구성 (`cmake --install --component <NAME>`)

| 컴포넌트 | 빌드/링크 유형 | 설치 파일 수 | 설치 크기 (Bytes) | 핵심 포함 내용 및 격리 검증 |
| --- | --- | ---: | ---: | --- |
| **`Core` (Release)** | Static (`.lib`) | `75` | `80,986,854` | `GraphicsUI::Core`, 67개 공개 헤더, `c_api/graphics_ui_c.h`, `GraphicsUIConfig.cmake`, `UNICODE-LICENSE.txt` (Themes/Compilers/Examples/Docs 0건 격리) |
| **`Core` (Debug)** | Static (`.lib`) | `75` | `175,391,316` | Debug 심볼 포함 정적 라이브러리 + 외부 Debug 소비자 클린 빌드·실행 PASS |
| **`CAbiShared`** | Dynamic (`.dll`/`.lib`) | `2` | `481,482` | `bin/GraphicsUICApiShared.dll` (SHA-256 `22bcb6fa...`), 독립 프로세스 `ctypes.CDLL` 호출 `gui_c_abi_version() == 1` PASS |
| **`Themes` (`ALL`)** | Data | `292` | `267,027` | `themes/common` + 전체 공식 50+ 테마 |
| **`Themes` (`DEFAULT`)** | Data | `27` | `24,031` | 기본 4종 테마 (`ALL` 대비 **91.0% 절감**) |
| **`Compilers`** | Scripts | `3` | `34,147` | `gxmlc.py`, `gxml_lsp.py`, `package_themes.py` |
| **`Tools`** | Scripts | `3` | `28,414` | `audit_public_api.py`, `benchmark_regression_compare.py`, `development_roadmap.py` |
| **`Examples`** | Source | `48` | `88,402` | `interactive-suite`, `c11-consumer`, `official-suite` |
| **`Docs`** | Docs | `5` | `115,593` | `README.md`, `THIRD_PARTY_NOTICES.md`, `GXML_SPEC.md`, `GCSS_SPEC.md`, `PUBLIC_API_INVENTORY.json` |
| **`PlatformWin32`** | Static (Win32) | `2` | `964,271` | `win32_native_services.hpp`, `GraphicsUIWin32Services.lib` |
| **`SdkRenderer`** | Static (SDK) | `3` | `5,379,620` | `include/graphics-ui/sdk/*`, `GraphicsUISdkRenderer.lib` |

## 2. 3-OS 배포 매트릭스 상태

| OS / 아키텍처 | 상태 | 검증된 구성 | 비고 및 한계 |
| --- | --- | --- | --- |
| **Windows x64** (`Windows-11-10.0.26300-SP0`, MSVC 19.44) | **`VERIFIED_LOCAL`** | `Release` + `Debug`, `Static(Core)` + `Dynamic(CAbiShared.dll)`, 9종 선택 컴포넌트, 클린 외부 소비자 빌드·실행 PASS | 로컬 실기 완전 검증 완료 |
| **Linux x64** (GCC/Clang, Ninja/CMake) | **`DOCKER_AVAILABLE` (미실행 분리 기록)** | OS 독립 CMake `install(COMPONENT ...)` 규칙 공통 적용 | 실제 Linux `.a`/`.so` 패키징 검증은 Linux runner 또는 Docker Linux 컨테이너 별도 실행 필요 |
| **macOS arm64/x64** (AppleClang, Metal/AppKit) | **`HARDWARE_UNAVAILABLE_MACOS_RUNNER_REQUIRED`** | OS 독립 CMake `install(COMPONENT ...)` 규칙 공통 적용 | macOS 실기 장비 미보유로 `.dylib`·Metal/AppKit 패키징은 macOS runner 확보 시 별도 봉인 |

## 3. 재현 명령

```powershell
py -m unittest tests/test_p35_sdk_packaging_matrix.py -v
```

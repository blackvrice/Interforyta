# GraphicsUI 독립 SDK 패키징 및 C ABI 경계 정책

- **기준일:** `2026-12-07`
- **기준 버전:** `GraphicsUI 1.0.0` (`GUI_C_ABI_VERSION = 1`)
- **로드맵 ID:** `P26-01`

---

## 1. 독립 배포 및 Sandbox 0-의존성 원칙

1. `GraphicsUI`는 독립 크로스 플랫폼 GPU 가속 GUI 프레임워크이며, `Sandbox` 등 특정 소비 애플리케이션의 소스·헤더·빌드 경로·타입에 일절 의존하지 않는다.
2. 공개 설치 패키지(`find_package(GraphicsUI CONFIG REQUIRED)`)는 다음 컴포넌트 경계를 유지한다:
   - **`Core` (`GraphicsUI::Core`):** OS·GPU·외부 UI 프레임워크 의존성 **0**. 모든 C++23 공개 헤더(`include/graphics-ui/core/*.hpp`)와 C11 호환 C ABI 헤더(`include/graphics-ui/c_api/graphics_ui_c.h`), Unicode 17.0.0 라이선스 고지를 포함.
   - **`SdkRenderer` (`GraphicsUI::SdkRenderer`):** `GraphicsSDK 0.5.0` 공개 API 기반 GPU 렌더러 (Windows D3D12 / Linux Vulkan / macOS Metal 예정). `GUI_SDK_MODE=SNAPSHOT`(기본 고정 pin) 및 `EXTERNAL`(외부 설치 `GraphicsSDK::Core` 공유) 지원.
   - **`Platform` (`GraphicsUI::Win32Services` 등):** 플랫폼 네이티브 다이얼로그·DirectWrite COLR/CPAL·OS 테마/경로/폰트 통합. 공개 Core 헤더에 OS 타입 노출 금지.
   - **`Optional Theme Packs` (`.guit` AOT 바이너리 / Theme Package 번들):** `theme_package.hpp`의 보안 로더(경로 탈출·비신뢰 셰이더·라이선스 검증) 및 FNV-1a 체크섬 보호 `.guit` 바이너리 포맷으로 코어 바이너리 크기 증가 없이 선택 배포 가능.

---

## 2. Debug/Release 및 Static/Dynamic 패키징 매트릭스

| 항목 | 현재 기본 정책 | 비고 |
| --- | --- | --- |
| **Build Config** | `Release` / `Debug` 모두 `GraphicsUITargets-*.cmake`로 다중 구성 설치 지원 | MSVC `/MD` / `/MDd`, GCC/Clang `-O2`/`-O0 -g` |
| **Linkage** | `GraphicsUI::Core` 정적 라이브러리(`STATIC`) 기본 | C++23 STL ABI 차이를 피하기 위해 동적 배포(`.dll`/`.so`/`.dylib`) 경계는 **C ABI (`graphics_ui_c.h`)** 를 정본으로 사용 |
| **Windows x64** | `GraphicsUI-1.0.0-win64.zip` 포터블 번들 + CMake `find_package` 설치 | Verified (`P19-15`, `P26-01`) |
| **Linux x64** | CMake `find_package(GraphicsUI)` + `Core` 설치 (`libGraphicsUICore.a`) | Core/Vulkan software 검증 완료 (`v1.1.0` 패키지 확장) |
| **macOS arm64/x64** | CMake `find_package(GraphicsUI)` + `Core` 설치 (Metal 백엔드 `v1.2.0` 예정) | Core ABI 변경 없음 |

---

## 3. C ABI 경계 정책 (`include/graphics-ui/c_api/graphics_ui_c.h`)

추후 C#, Rust, Python, Go 등 타 언어 바인딩 및 동적 라이브러리 경계를 위해 다음 불변식을 강제한다:

1. **ABI 버전 관리:** `gui_c_abi_version()`은 호환 불가 변경 시에만 증가하며 현재 정본은 `1`이다.
2. **Opaque Handle 소유권:** 모든 객체는 불투명 포인터(`gui_theme_manager_t*`)로 노출되며, `*_create()`로 생성된 핸들은 반드시 짝이 되는 `*_destroy()`로 해제한다. `destroy(NULL)`은 안전한 no-op이다.
3. **크로스-CRT 메모리 안전성:**
   - 문자열 조회 API는 호출자 제공 버퍼(`out_buf`, `buf_cap`, `out_len`) 패턴을 사용한다. 버퍼가 부족하면 `GUI_STATUS_BUFFER_TOO_SMALL`과 필요 길이를 반환한다.
   - 라이브러리가 할당한 바이트 버퍼(`gui_theme_manager_export_active_aot`)는 반드시 동일 라이브러리의 `gui_c_bytes_free()`로 해제한다.
4. **예외 차단(No-Throw Boundary):** C++ 예외는 C ABI 경계를 절대 넘지 못하며 모든 함수는 명시적 `gui_status_t` 오류 코드를 반환한다.
5. **스레드 안전성:** 핸들은 생성 스레드(owner thread)에 바인딩되며 타 스레드 변경 시 `GUI_STATUS_WRONG_THREAD`를 반환한다. `gui_c_abi_version()`과 `gui_c_version_string()`은 스레드 안전·불변이다.

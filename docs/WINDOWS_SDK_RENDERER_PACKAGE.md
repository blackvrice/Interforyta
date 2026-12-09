# Windows x64 SdkRenderer 바이너리 패키지 (GraphicsUI + GraphicsSDK 한 prefix)

엔진이 `GraphicsSDK::Core` 를 직접 링크하면서 UI 를 `GraphicsUI::SdkRenderer` 로 그리려면 두 라이브러리가 **같은 SDK** 로 빌드돼야 한다
(한 프로세스 한 SDK — `GUI_SDK_MODE=EXTERNAL`, [P11-01](P11_EXTERNAL_SDK_TARGET.md)). 이 패키지는 GraphicsSDK 의 Windows 결합 패키지
(D3D12 + Vulkan · Debug + Release — GraphicsSDK `tools/windows_combined_package.py`) 위에 GraphicsUI 를 EXTERNAL 모드로 빌드해 같은 prefix 에
설치한다. 소비자는 `CMAKE_PREFIX_PATH` 하나로 둘 다 찾는다:

```cmake
find_package(GraphicsUI 1.0.0 EXACT CONFIG REQUIRED COMPONENTS SdkRenderer)   # GraphicsSDK 0.0.1 EXACT 도 찾는다
target_link_libraries(app PRIVATE GraphicsUI::SdkRenderer GraphicsSDK::Core)
```

| 항목 | 내용 |
| --- | --- |
| 라이브러리 | `GraphicsUICore` · `GraphicsUISdkRenderer` · `GraphicsSDKCore` — Release (`/MD`) 와 Debug (`d` 접미사, `/MDd`, `/Z7` — PDB 없음) |
| CMake | `lib/cmake/GraphicsUI` (Core 는 늘, `GraphicsUISdkRendererTargets.cmake` + `find_dependency(GraphicsSDK 0.0.1 EXACT CONFIG)`) · `lib/cmake/GraphicsSDK` |
| 컴파일러 | `share/GraphicsUI/compilers` — `gxmlc.py` 와 그것이 import 하는 모듈 (`gxml_schema` · `gxml_core` · `gxml_ir` · `gcss_syntax` · `gcss_core`) · `gxml_lsp.py` · `package_themes.py` |
| 고지 | `share/GraphicsUI/LICENSE` · `THIRD_PARTY_NOTICES.md`, `share/licenses/GraphicsUI/UNICODE-LICENSE.txt`, SDK 쪽 `share/GraphicsSDK/LICENSE` · Vulkan-Headers |
| 출처 | `share/GraphicsUI/package.json` — 버전 · 소스 커밋 · MSVC · Windows SDK · SDK 패키지 (버전 · 커밋 · 백엔드 · ZIP 이름 · SHA-256) |
| 외부 실행 전제 | D3D12 · DXGI · DirectWrite, Vulkan loader (`vulkan-1.dll`, SDK 가 동적으로 연다), MSVC 런타임 |

## 빌드 정의 쪽 변경

- `cmake/GraphicsSDKDependency.cmake` — EXTERNAL 모드에서 부모 프로젝트가 `GraphicsSDK::Core` 를 주지 않으면 설치된
  `GraphicsSDK <요구 판> EXACT` 패키지를 찾는다 (단독 빌드 = 패키징). 이미 있으면 전과 같다.
- `GraphicsUISdkRenderer` 는 EXTERNAL 일 때만 export 한다 (`EXPORT_NAME SdkRenderer` → `GraphicsUI::SdkRenderer`). SNAPSHOT 은 SDK 스냅숏을
  내보낼 수 없어 전처럼 설치만 한다.
- `GraphicsUIConfig.cmake` — `GraphicsUISdkRendererTargets.cmake` 가 있으면 SDK 의존을 찾은 뒤 읽고 `SdkRenderer` 구성 요소를 찾은 것으로 한다.
- Compilers 구성 요소가 `gxmlc.py` 의 import 모듈을 함께 설치한다 (전에는 설치본 gxmlc 가 혼자 돌지 못했다).

## 만들기 · 확인

```powershell
python tools/package_windows_sdk_renderer.py build --sdk-zip <GraphicsSDK-…zip> --sdk-sha256 <값> --output out/sdk-renderer-package
python tools/package_windows_sdk_renderer.py check --zip out/sdk-renderer-package/<이름>.zip --sha256 <값>
```

`build` 는 소스 (include · src · cmake · CMakeLists.txt · tools · third_party · LICENSE · THIRD_PARTY_NOTICES.md) 가 커밋된 상태에서만 돈다.
SDK ZIP 의 SHA-256 과 `package.json` (windows-x64 · d3d12 + vulkan) 을 확인하고, Visual Studio 2022 x64 로 `GraphicsUICore` ·
`GraphicsUISdkRenderer` 를 Debug · Release 로 빌드해 Core · SdkRenderer · Compilers 구성 요소를 설치한다. ZIP 을 공백이 든 다른 경로에 풀어
소비자가 설치된 `gxmlc.py --compile-core` 로 헤더를 만들고, 렌더러 · SDK 를 링크해 Debug · Release 로 돈다 (UI · SDK 버전, D3D12 · Vulkan).
결과: `GraphicsUI-<판>-windows-x64-<UI 12자>-sdk-<SDK 판>-<SDK 12자>.zip` · `.zip.sha256` · `.manifest.json` (파일별 크기 · 해시, 소비자 출력).
GPU 실행은 하지 않는다 — 렌더링 검증은 렌더러 시험과 소비자 쪽 시험이 한다.

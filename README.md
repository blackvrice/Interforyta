# GraphicsUI

GraphicsSDK를 GPU 기반으로 사용하는 독립 C++23 UI 프레임워크 연구·개발 프로젝트.

**현재는 연구 단계입니다.** 작성 문법과 최종 UI 아키텍처는 아직 선정하지 않았습니다.
현재 public target `GraphicsUI::Research`는 공통 실험 fixture이며 제품용 UI Core가 아닙니다.

- **[상세 단계별 개발 로드맵](docs/ROADMAP.md)** — Phase 0~10, 작업 ID, 선행 조건, 산출물, 품질 gate, 다음 실행 순서.
- [원본 요구사항](docs/PROJECT_BRIEF.ko.md)
- [Phase 0 연구 계획](docs/research/00-RESEARCH-PLAN.md), [공식 출처](docs/research/SOURCES.md)
- [초기 실행 결과와 한계](benchmarks/results/README.md)
- [GraphicsSDK 계약](docs/GRAPHICSSDK_CONTRACT.md), [호환성](docs/GRAPHICSSDK_COMPATIBILITY.md), [추가 요구](docs/GRAPHICSSDK_REQUIREMENTS.md)

## 빠른 검증

Windows: Visual Studio 2022 C++ 및 CMake 3.25 이상.

```powershell
cmake --preset windows
cmake --build --preset windows-release
ctest --preset windows-release
cmake --install out/windows --config Release --prefix out/install
cmake -S tests/consumer -B out/consumer -DCMAKE_PREFIX_PATH="$PWD/out/install"
cmake --build out/consumer --config Release
```

Linux/macOS: C++23 compiler와 Ninja가 있으면 `portable` configure/build/test preset을 사용합니다.
현재 이 저장소의 로컬 실행 검증은 Windows이며 다른 플랫폼 실행은 미검증입니다.

## GraphicsSDK 선행 기술실험

SDK 원본은 수정하지 않습니다. 고정 commit의 build에 필요한 파일만 GraphicsUI 안으로 export합니다.
Python 3.11 이상이 필요합니다. `.deps/sdk-stable`은 새 디렉터리여야 합니다.

```powershell
python tools/prepare_sdk.py D:/source/GraphicsSDK --destination .deps/sdk-stable
cmake -S . -B out/sdk-probe -DGUI_BUILD_SDK_PROBE=ON
cmake --build out/sdk-probe --config Release --target gui_sdk_probe
ctest --test-dir out/sdk-probe -C Release --output-on-failure
```

Quad/scissor/readback와 자원 해제 검증이며 완성된 UI renderer는 아닙니다.

## 경쟁 프레임워크 프로젝트

`benchmarks/competitors/{qt-quick,slint,dear-imgui,rmlui}`는 각각 독립된 작성/상태/렌더링 실험입니다.
현재 Windows host이며 Qt 6.8.3, Slint C++ 1.13.1, ImGui 1.92.1, RmlUi 6.1을 고정합니다.
ImGui/RmlUi/FreeType checkout은 `.deps/`에 준비하고 lock의 commit과 일치해야 합니다.
Qt/Slint 공식 배포본은 `CMAKE_PREFIX_PATH`로 지정합니다. 외부 설치물은 Git에 포함하지 않습니다.

```powershell
git clone --depth 1 --branch v1.92.1 https://github.com/ocornut/imgui.git .deps/dear-imgui
git clone --depth 1 --branch 6.1 https://github.com/mikke89/RmlUi.git .deps/rmlui
git clone --depth 1 --branch VER-2-13-3 https://github.com/freetype/freetype.git .deps/freetype
cmake -S . -B out/competitors -DGUI_BUILD_IMGUI=ON -DGUI_BUILD_RMLUI=ON -DGUI_BUILD_QT=ON -DGUI_BUILD_SLINT=ON "-DCMAKE_PREFIX_PATH=<Qt-6.8.3-prefix>;<Slint-1.13.1-prefix>"
cmake --build out/competitors --config Release --parallel 2
```

Qt 실행 시 Qt `bin`을 PATH, `plugins`를 QT_PLUGIN_PATH, `qml`을 QML2_IMPORT_PATH에 설정합니다.
Slint DLL은 target 옆으로 복사됩니다. 시스템 글꼴 `C:/Windows/Fonts/malgun.ttf`를 사용하며 재배포하지 않습니다.
각 target은 일반 실행 시 상호작용 창, `--smoke <output-image> [screen-index]` 실행 시 제한된 자동 검사와
캡처를 제공합니다. Qt는 PNG, 나머지는 PPM을 사용합니다. RmlUi는 현재 Settings만 구현했습니다.

아직 동등한 전체 과제·생산성·성능 비교가 완료되지 않았으므로 프레임워크 순위를 제시하지 않습니다.
작업 상태와 다음 우선순위는 [로드맵](docs/ROADMAP.md)을 기준으로 관리합니다.

자체 코드는 MIT. 경쟁 프레임워크/도구/폰트는 원본 라이선스를 유지합니다. [외부 의존성 고지](THIRD_PARTY_NOTICES.md).

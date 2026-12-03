# GraphicsUI 빠른 시작 튜토리얼 (오프라인)

이 문서는 **GraphicsUI `0.2.0`**을 처음 사용하는 개발자가 외부 네트워크 없이 `GraphicsUI::Core`를 독립 CMake 프로젝트에 연결하고, GXML 0.2/GCSS를 AOT 컴파일하며, Windows D3D12 신규 제품 3종을 실행하는 절차를 안내합니다.

- **전체 API 색인:** [API_REFERENCE.md](API_REFERENCE.md)
- **지원 매트릭스 및 마이그레이션:** [MIGRATION_AND_SUPPORT.md](MIGRATION_AND_SUPPORT.md)
- **API/ABI/SemVer 정책:** [P19_API_ABI_SEMVER_POLICY.md](P19_API_ABI_SEMVER_POLICY.md)

---

## 1. 독립 CMake 소비자 프로젝트 (`GraphicsUI::Core`)

GraphicsUI를 설치(`cmake --install <build_dir> --prefix <prefix>`)한 뒤, 새 프로젝트 디렉터리에 아래 두 파일을 만듭니다.

### `CMakeLists.txt`

```cmake
cmake_minimum_required(VERSION 3.24)
project(graphicsui_quickstart LANGUAGES CXX)

find_package(GraphicsUI CONFIG REQUIRED)

add_executable(quickstart_app main.cpp)
target_compile_features(quickstart_app PRIVATE cxx_std_23)
target_link_libraries(quickstart_app PRIVATE GraphicsUI::Core)
```

### `main.cpp`

```cpp
#include <graphics-ui/core/component_tree.hpp>
#include <graphics-ui/core/layout.hpp>
#include <graphics-ui/core/version.hpp>

#include <iostream>

int main() {
    using namespace graphics_ui::core;
    auto tree = ComponentTree::create();
    if (!tree) return 1;

    const ComponentSpec specs[] = {
        {std::nullopt, 1, 1, true},
        {0, 2, 2, true},
    };
    if (!(*tree)->commit(specs)) return 1;
    const auto snap = (*tree)->snapshot();
    if (!snap) return 1;

    LayoutNode nodes[2];
    nodes[0].component = snap->components[0].handle;
    nodes[0].style.kind = LayoutKind::column;
    nodes[0].style.padding = {12, 12, 12, 12};

    nodes[1].component = snap->components[1].handle;
    nodes[1].style.kind = LayoutKind::leaf;
    nodes[1].style.preferred_width = 240.0;
    nodes[1].style.preferred_height = 40.0;

    LayoutCache cache;
    LayoutIncrementalStats stats{};
    const auto measured = cache.measureIncremental(
        *snap, nodes, LayoutConstraints{{0, 640.0}, {0, 480.0}}, {}, &stats);
    if (!measured) return 1;

    const auto frame = arrangeLayout(*measured);
    if (!frame || frame->boxes().size() != 2) return 1;

    std::cout << "GraphicsUI " << version.major << "." << version.minor << "." << version.patch
              << " quickstart OK (root=" << frame->boxes()[0].bounds.width << "x"
              << frame->boxes()[0].bounds.height << ")\n";
    return 0;
}
```

### 빌드 및 실행

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="<installed_prefix>"
cmake --build build
./build/quickstart_app
```

---

## 2. GXML 0.2 / GCSS 오프라인 AOT 컴파일

저장소의 자체 제작 IDE 시작 화면 템플릿([start_screen.gxml](../examples/ide/screens/start_screen.gxml), [start_screen.gcss](../examples/ide/screens/start_screen.gcss), [start_screen.model.json](../examples/ide/screens/start_screen.model.json))을 [gxmlc.py](../tools/gxmlc.py)로 검증 및 AOT IR(`.guir`)로 컴파일할 수 있습니다.

```sh
# 1) 스키마 검증
py tools/gxmlc.py --validate --markup examples/ide/screens/start_screen.gxml --model examples/ide/screens/start_screen.model.json

# 2) 결정적 AOT 바이너리 IR(.guir) + 소스맵 생성
py tools/gxmlc.py --compile-ir \
  --markup examples/ide/screens/start_screen.gxml \
  --style examples/ide/screens/start_screen.gcss \
  --model examples/ide/screens/start_screen.model.json \
  --output out/start_screen.guir \
  --source-map out/start_screen.sourcemap.json
```

반복 편집(Hot Reload) 시에는 상주 증분 워커 모드 `py tools/gxmlc.py --serve-jsonl`을 사용하면 Clean CLI 대비 5.59x~38.74x 빠르게 재컴파일되며, 잘못된 소스 입력 시 직전 정상 출력(`last good`)이 보존됩니다([P18-12 보고서](P18_WINDOWS_AOT_HOT_RELOAD_COST.md)).

---

## 3. Windows D3D12 네이티브 제품 3종 및 포터블 번들

Windows D3D12(`GUI_BUILD_SDK_ADAPTER=ON`, `GUI_BUILD_CORE_EXAMPLES=ON`) 빌드 후 아래 3종 네이티브 앱을 실행할 수 있습니다.

- **Native IDE:** `gui_sdk_ide.exe <project_dir>` (오프스크린 검증: `--verify --warp`)
- **Visual Designer:** `gui_sdk_designer.exe examples/ide/screens/start_screen.gxml examples/ide/screens/start_screen.gcss`
- **Game Runtime HUD (3D Viewport + Safe Area):** `gui_sdk_game_hud.exe`
- **포터블 배포 번들 생성 및 클린 검증:** `py tools/package_windows_bundle.py --verify-clean` ([P19-09 보고서](P19_WINDOWS_PORTABLE_BUNDLE.md))

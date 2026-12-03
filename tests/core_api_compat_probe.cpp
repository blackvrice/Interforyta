// P19-10: GraphicsUI::Core 전체 공개 헤더 동시 include·버전·ABI·링크 호환성 프로브.

#include <graphics-ui/core/animation.hpp>
#include <graphics-ui/core/application_host.hpp>
#include <graphics-ui/core/build_pipeline.hpp>
#include <graphics-ui/core/code_editor.hpp>
#include <graphics-ui/core/command_bars.hpp>
#include <graphics-ui/core/component_tree.hpp>
#include <graphics-ui/core/controls.hpp>
#include <graphics-ui/core/core.hpp>
#include <graphics-ui/core/data_views.hpp>
#include <graphics-ui/core/debugger_dap.hpp>
#include <graphics-ui/core/designer_engine.hpp>
#include <graphics-ui/core/dialog_tooltip.hpp>
#include <graphics-ui/core/docking.hpp>
#include <graphics-ui/core/document.hpp>
#include <graphics-ui/core/document_ir.hpp>
#include <graphics-ui/core/drag_drop.hpp>
#include <graphics-ui/core/game_runtime.hpp>
#include <graphics-ui/core/ide_workspace.hpp>
#include <graphics-ui/core/input_dispatcher.hpp>
#include <graphics-ui/core/inspection.hpp>
#include <graphics-ui/core/language_service.hpp>
#include <graphics-ui/core/layout.hpp>
#include <graphics-ui/core/multi_selection.hpp>
#include <graphics-ui/core/node_graph.hpp>
#include <graphics-ui/core/overlay.hpp>
#include <graphics-ui/core/package_catalog.hpp>
#include <graphics-ui/core/profiler.hpp>
#include <graphics-ui/core/property_grid.hpp>
#include <graphics-ui/core/render.hpp>
#include <graphics-ui/core/resources.hpp>
#include <graphics-ui/core/scroll.hpp>
#include <graphics-ui/core/semantic_tree.hpp>
#include <graphics-ui/core/splitter_tabs.hpp>
#include <graphics-ui/core/state_store.hpp>
#include <graphics-ui/core/style.hpp>
#include <graphics-ui/core/syntax.hpp>
#include <graphics-ui/core/terminal_git.hpp>
#include <graphics-ui/core/text.hpp>
#include <graphics-ui/core/text_document.hpp>
#include <graphics-ui/core/version.hpp>
#include <graphics-ui/core/virtual_canvas.hpp>
#include <graphics-ui/core/workspace_index.hpp>

#include <iostream>
#include <type_traits>

namespace {

using namespace graphics_ui::core;

// 1) 정본 CMake 버전(0.5.0) 및 API Freeze 초안 매크로 정적 검증
static_assert(version.major == 0 && version.minor == 5 && version.patch == 0,
              "GraphicsUI::Core version mismatch with CMake 0.5.0");
static_assert(GUI_VERSION_MAJOR == 0 && GUI_VERSION_MINOR == 5 && GUI_VERSION_PATCH == 0,
              "GraphicsUI::Core version macro mismatch with CMake 0.5.0");
static_assert(api_freeze_stage == std::string_view{"0.5.0-freeze-draft"},
              "GraphicsUI::Core API freeze stage mismatch");

// 2) 핵심 값 타입 ABI 불변식 검증
static_assert(std::is_trivially_copyable_v<LayoutSize>);
static_assert(std::is_trivially_copyable_v<LayoutPoint>);
static_assert(std::is_trivially_copyable_v<LayoutRect>);
static_assert(std::is_trivially_copyable_v<LayoutInsets>);
static_assert(std::is_trivially_copyable_v<ComponentHandle>);
static_assert(std::is_trivially_copyable_v<RenderColor>);
static_assert(sizeof(RenderColor) == 4);
static_assert(sizeof(LayoutSize) == sizeof(double) * 2);
static_assert(sizeof(LayoutRect) == sizeof(double) * 4);

// 3) OS/GPU 헤더 매크로 오염 부재 확인
#if defined(_WINDOWS_) || defined(HWND) || defined(VK_VERSION_1_0) || defined(__d3d12_h__)
#error "Core public headers must not pull OS or GPU platform headers"
#endif

} // namespace

int main() {
    // 4) 핵심 심볼 런타임 링크 호환성 검증
    auto tree_res = ComponentTree::create();
    if (!tree_res) return 1;
    const ComponentSpec specs[] = {{std::nullopt, 1, 1, true}};
    if (!(*tree_res)->commit(specs)) return 1;
    const auto snap = (*tree_res)->snapshot();
    if (!snap || snap->components.size() != 1) return 1;

    const LayoutNode nodes[] = {{snap->components[0].handle, LayoutStyle{LayoutKind::leaf}, {}, {}}};
    LayoutCache cache;
    LayoutIncrementalStats stats{};
    const auto measured = cache.measureIncremental(*snap, nodes, LayoutConstraints{{0, 640.0}, {0, 480.0}}, {}, &stats);
    if (!measured) return 1;

    auto game_host = GameRuntimeHost::create({});
    if (!game_host || (*game_host)->inputOwner() != GameInputOwner::game_world) return 1;

    std::cout << "core_api_compat_probe PASS (version="
              << version.major << "." << version.minor << "." << version.patch
              << ", headers=41)\n";
    return 0;
}

// 08. Docking (교차 창 드래그·Auto-Hide·저장/복원)
#include <graphics-ui/core/docking.hpp>
#include <array>
#include <iostream>

using namespace graphics_ui::core;

int main() {
    auto dock = DockLayout::create(std::array<DockPaneId, 3>{10, 20, 30});
    if (!dock) return 1;
    if (!(*dock)->setAutoHide(30, DockAutoHideEdge::bottom) || !(*dock)->expandAutoHide(30)) return 2;
    if (!(*dock)->beginDrag(20) || !(*dock)->completeDragToFloating({40, 40, 300, 200})) return 3;
    if (!(*dock)->beginDrag(20) || !(*dock)->completeDragToDock(10, DockSide::right)) return 4;
    auto saved = (*dock)->save();
    if (!saved || !(*dock)->restore(*saved)) return 5;
    std::cout << "EX08_DOCKING_PASS saved_bytes=" << saved->size() << "\n";
    return 0;
}

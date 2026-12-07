// 01. Hello World (공개 GraphicsUI::Core API 전용)
#include <graphics-ui/core/component_tree.hpp>
#include <graphics-ui/core/layout.hpp>
#include <graphics-ui/core/render.hpp>
#include <iostream>
#include <span>

using namespace graphics_ui::core;

int main() {
    auto tree = ComponentTree::create();
    if (!tree) return 1;
    ComponentSpec root_spec{};
    root_spec.type = 1;
    root_spec.key = 1;
    if (!(*tree)->commit(std::span<const ComponentSpec>(&root_spec, 1))) return 2;
    auto snap = (*tree)->snapshot();
    if (!snap || snap->components.empty()) return 3;

    LayoutNode lnode{};
    lnode.component = snap->components[0].handle;
    lnode.style.preferred_width = 320;
    lnode.style.preferred_height = 180;
    auto measured = measureLayout(*snap, std::span<const LayoutNode>(&lnode, 1));
    if (!measured) return 4;
    auto frame = arrangeLayout(*measured);
    if (!frame) return 5;

    std::vector<DrawCommand> draws = {
        FillRect{LayoutRect{0, 0, 320, 180}, RenderColor{24, 28, 36, 255}},
    };
    RenderNode rnode{snap->components[0].handle, false, draws, {}};
    auto dl = buildDisplayList(*frame, std::span<const RenderNode>(&rnode, 1));
    if (!dl || dl->commands().empty()) return 6;
    std::cout << "EX01_HELLO_WORLD_PASS commands=" << dl->commands().size() << "\n";
    return 0;
}

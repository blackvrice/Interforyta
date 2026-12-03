#include <graphics-ui/core/component_tree.hpp>
#include <graphics-ui/core/document.hpp>
#include <graphics-ui/core/render.hpp>
#include <graphics-ui/core/state_store.hpp>

#include <array>
#include <iostream>

using namespace graphics_ui::core;

static_assert(version.major == 0 && version.minor == 2 && version.patch == 0);

int main() {
    auto tree = ComponentTree::create();
    if (!tree) return 1;
    const auto rev = (*tree)->commit(std::array<ComponentSpec, 2>{{
        {std::nullopt, 10, 1},
        {0u, 20, 1},
    }});
    if (!rev || *rev != 1) return 2;

    Document doc;
    auto& root = doc.nodes.emplace_back();
    root.id = "root";
    root.type = DocumentKind::window;
    auto& lbl = doc.nodes.emplace_back();
    lbl.id = "hello";
    lbl.parent = 0;
    lbl.type = DocumentKind::text_block;
    lbl.text = "External Core Entrypoint";

    auto session = DocumentSession::create(std::move(doc));
    MockRenderer mock;
    if (!session || !(*session)->render() || !mock.replay((*session)->display())) return 3;
    if (mock.recording()->draws().size() != 1) return 4;

    std::cout << "entrypoint_core PASS (tree_rev=1, draws=1)\n";
    return 0;
}

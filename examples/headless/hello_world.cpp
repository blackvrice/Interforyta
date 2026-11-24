#include "example.hpp"

#include <array>
#include <cstdlib>
#include <iostream>
#include <locale>

int main() {
    using namespace graphics_ui::example;
    try {
        std::cout.imbue(std::locale::classic());
        const auto tree = checked(ComponentTree::create(), "create tree");
        const std::array<ComponentSpec, 2> components{{{std::nullopt, 1, 0}, {0, 2, 1}}};
        checked(tree->commit(components), "mount Hello World");
        const auto mounted = checked(tree->snapshot(), "read tree");
        const auto root = mounted.components[0].handle;
        const auto label = mounted.components[1].handle;

        auto panel = box(root, LayoutKind::column, 184);
        panel.style.padding = {12, 8, 12, 8};
        constexpr LayoutSize label_size{120, 24};
        const std::array layout{panel, LayoutNode{label, {}, [label_size](const LayoutConstraints&) -> Result<LayoutSize> {
            return label_size;
        }}};
        const auto measured = checked(measureLayout(mounted, layout), "measure Hello World");
        require(measured.size() == LayoutSize{184, 40}, "Unexpected Hello World measured size");
        const auto frame = checked(arrangeLayout(measured), "arrange Hello World");

        const std::array<DrawCommand, 1> background{FillRect{{0, 0, 184, 40}, {24, 32, 48}}};
        const std::array<DrawCommand, 1> text{DrawText{{0, 0, 120, 24}, 1, 16, "Hello World", {244, 248, 255}}};
        const std::array paint{RenderNode{root, false, background}, RenderNode{label, true, text}};
        const auto list = checked(buildDisplayList(frame, paint), "record Hello World");
        MockRenderer renderer;
        checked(renderer.replay(list), "replay Hello World");
        require(renderer.recording()->draws().size() == 2 && frame.hitTest({13, 9}) == label,
                "Hello World should draw a panel and a hittable label");
        snapshot(std::cout, "hello-world", frame, *renderer.recording());
        checked(tree->close(), "close Hello World");
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}

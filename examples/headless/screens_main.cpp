#include "example.hpp"
#include "screens.hpp"

#include <iostream>

int main(int argc, char* argv[]) {
    using namespace graphics_ui::example;
    try {
        require(argc == 2 || (argc == 3 && std::string_view(argv[2]) == "--snapshot"),
                "Usage: gui_core_screens {settings|dashboard|editor|m1} [--snapshot]");
        runScreen(argv[1], [print = argc == 3](std::string_view name, const LayoutFrame& frame, const DisplayList& display) {
            if (!print) return;
            MockRenderer renderer;
            checked(renderer.replay(display), "replay fixture snapshot");
            snapshot(std::cout, name, frame, *renderer.recording());
        });
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}

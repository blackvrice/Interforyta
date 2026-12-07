// 10. CodeEditor (TextDocument + Minimap + LSP Completion Popup)
#include <graphics-ui/core/specialized_controls.hpp>
#include <graphics-ui/core/text_document.hpp>
#include <iostream>
#include <vector>

using namespace graphics_ui::core;

int main() {
    auto doc = TextDocument::create("int main() {\n    return 0;\n}\n");
    if (!doc) return 1;
    CodeEditorMinimapModel minimap;
    std::vector<std::uint8_t> dens(3, 180);
    auto mm = minimap.build(3, 0, 3, dens, {}, 120.0, 16);
    if (!mm) return 2;

    CompletionPopupModel popup;
    popup.open({{"std::vector", "std::vector<>", "STL", 1}, {"std::string", "std::string", "STL", 1}});
    popup.setFilterPrefix("vec");
    auto chosen = popup.acceptSelected();
    if (!chosen || chosen->label != "std::vector") return 3;
    std::cout << "EX10_CODE_EDITOR_PASS lines=" << (*doc)->lineCount() << " accepted=" << chosen->label << "\n";
    return 0;
}
